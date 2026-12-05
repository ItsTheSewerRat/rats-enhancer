#pragma once

#include <array>
#include <atomic>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "../../../../utils/command_action.hpp"
#include "../../compatibility/compatibility.hpp"
#include "../shader_dependencies.hpp"
#include "./ssr_resolve_spirv.hpp"
#include "./ssr_resolve_dx11.hpp"

namespace endfield::ssr_resolve {

// The 1.6 renderer uses the refactored shader cache. The candidate build uses
// that checkout's headers; this switch retains native-branch test builds.
#if defined(ENDFIELD_SHADER_UTILS_V2)
namespace shader_storage = renodx::utils::shader::internal;
#else
namespace shader_storage = renodx::utils::shader;
#endif

inline constexpr std::array<uint32_t, 3> kVulkanHashes = {0x09411DC1, 0xF60E2DC5, 0x102BAE1F};

inline float improved_override_setting = 0.f;
inline std::atomic_bool enabled = false;
inline std::atomic_bool failed = false;
inline std::atomic_bool override_requested = false;
inline std::atomic_bool override_failed = false;
inline bool registered = false;
inline bool events_registered = false;
inline void Use(DWORD reason);
inline std::recursive_mutex mutex;
struct DevicePipelines {
  std::unordered_map<uint64_t, std::array<reshade::api::pipeline, 3>> by_layout;
  std::vector<reshade::api::pipeline> retired;
  bool override_active = false;
};
inline std::unordered_map<reshade::api::device*, DevicePipelines> devices;
inline std::unordered_set<reshade::api::command_queue*> queues;

struct RetirementFence {
  reshade::api::device* device = nullptr;
  reshade::api::fence fence{};
  uint64_t value = 0;
};
inline std::unordered_map<reshade::api::command_queue*, RetirementFence> retirement_fences;
inline std::unordered_map<reshade::api::command_list*, reshade::api::device*> recorded_users;
inline bool cleanup_pending = false, cleanup_signaled = false;
inline size_t active_replays = 0;
inline void OnInitQueue(reshade::api::command_queue* queue) {
  const std::lock_guard lock(mutex);
  queues.insert(queue);
}
inline void OnDestroyQueue(reshade::api::command_queue* queue) {
  const std::lock_guard lock(mutex);
  // Fence ownership belongs to the device; retain unfinished fences until
  // device destruction rather than destroying an in-flight signal operation.
  queues.erase(queue);
}
inline void OnResetCommandList(reshade::api::command_list* cmd) {
  const std::lock_guard lock(mutex);
  recorded_users.erase(cmd);
}
inline void OnExecuteCommandList(reshade::api::command_queue* queue, reshade::api::command_list* cmd) {
  const std::lock_guard lock(mutex);
  if (recorded_users.contains(cmd)) queues.insert(queue);
}
inline void OnExecuteSecondary(reshade::api::command_list* cmd, reshade::api::command_list* secondary) {
  const std::lock_guard lock(mutex);
  if (auto found = recorded_users.find(secondary); found != recorded_users.end())
    recorded_users[cmd] = found->second;
}

inline constexpr auto on_dispatch = []<typename Context>(Context& context)
    -> renodx::utils::command_action::CallbackResult<Context> {
  if constexpr (!std::is_same_v<typename Context::ArgumentType,
                                renodx::utils::command_action::DispatchArguments>) {
    return {};
  } else {
    const std::lock_guard lock(mutex);
    if ((!enabled.load(std::memory_order_relaxed) && !override_requested.load(std::memory_order_relaxed))
        || context.cmd_list == nullptr) return {};
    const auto api = context.cmd_list->get_device()->get_api();
    if (api != reshade::api::device_api::vulkan && api != reshade::api::device_api::d3d11) return {};
    const auto& hashes = (api == reshade::api::device_api::d3d11 ? kDx11Hashes : kVulkanHashes);
    reshade::api::pipeline bound_pipeline{};
    reshade::api::pipeline_layout layout{};
    uint32_t hash = 0;
#if defined(ENDFIELD_SHADER_UTILS_V2)
    // Identity is always tracked, while subobject_shaders exists only when
    // bytecode caching was enabled before pipeline creation.
    if (!context.matched_stage_state) return {};
    bound_pipeline = context.matched_stage_state->pipeline;
    hash = context.matched_shader_hash;
    renodx::utils::pipeline::GetPipelineInfo(bound_pipeline, [&](const auto& info) {
      layout = info.details.replacement_layout.handle != 0u ? info.details.replacement_layout
               : info.details.injection_layout.handle != 0u ? info.details.injection_layout
                                                            : info.layout;
    });
#else
    auto* state = renodx::utils::shader::GetCurrentState(context.cmd_list);
    if (state == nullptr) return {};
    bound_pipeline = state->stage_states[renodx::utils::shader::COMPUTE_INDEX].pipeline;
    renodx::utils::shader::GetPipelineShaderDetails(bound_pipeline, [&](const auto& details) {
      hash = details.compatible_shader_infos[renodx::utils::shader::COMPUTE_INDEX].shader_hash;
      layout = details.replacement_layout.handle != 0u ? details.replacement_layout
               : details.injection_layout.handle != 0u ? details.injection_layout
                                                       : details.layout;
    });
#endif
    const auto match = std::find(hashes.begin(), hashes.end(), hash);
    if (match == hashes.end() || (api == reshade::api::device_api::vulkan && layout.handle == 0u)) return {};

    const size_t index = static_cast<size_t>(match - hashes.begin());
    const bool improved = index != 0;
    if (!(improved ? override_requested : enabled).load(std::memory_order_relaxed)) return {};
    auto& device_pipelines = devices[context.cmd_list->get_device()];
    auto& pipeline = device_pipelines.by_layout[layout.handle][index];
    if (pipeline.handle == 0u) {
      if (improved) device_pipelines.override_active = false;
      std::vector<uint32_t> patched;
      size_t source_size = 0;
      if (index == 2) {
        shader_storage::shared.data->runtime_replacements.if_contains(
            {context.cmd_list->get_device(), hash}, [&](const auto& replacement) {
              source_size = replacement.second.size();
              patched = (api == reshade::api::device_api::d3d11
                    ? PrepareDx11Shader(index, replacement.second) : PatchImprovedBlend(replacement.second));
            });
        if (patched.empty()) {
          shader_storage::shared.data->compile_time_replacements.if_contains(
              {context.cmd_list->get_device(), hash}, [&](const auto& replacement) {
                source_size = (std::max)(source_size, replacement.second.size());
                patched = (api == reshade::api::device_api::d3d11
                    ? PrepareDx11Shader(index, replacement.second) : PatchImprovedBlend(replacement.second));
              });
        }
      } else
        renodx::utils::shader::GetPipelineShaderDetails(bound_pipeline, [&](const auto& details) {
          const auto patch = [&](const auto& info) {
            if (auto original = renodx::utils::shader::GetShaderData(details, info)) {
              source_size = original->size();
              patched = (api == reshade::api::device_api::d3d11 ? PrepareDx11Shader(index, *original)
                  : improved ? PatchImprovedBlur(*original) : PatchFullResolutionResolve(*original));
            }
          };
          if constexpr (requires { details.subobject_shaders; }) {
            for (const auto& info : details.subobject_shaders) {
              if (info.stage == reshade::api::pipeline_stage::compute_shader) patch(info);
            }
          } else {
            const auto& info = details.compatible_shader_infos[renodx::utils::shader::COMPUTE_INDEX];
            if (info.index < details.subobjects.size()) patch(info);
          }
        });
      reshade::api::shader_desc shader = {};
      shader.code = patched.data();
      shader.code_size = patched.size() * sizeof(uint32_t);
      shader.entry_point = "main";
      reshade::api::pipeline_subobject subobject = {
          reshade::api::pipeline_subobject_type::compute_shader, 1, &shader};
      if (patched.empty() || !context.cmd_list->get_device()->create_pipeline(layout, 1, &subobject, &pipeline)) {
        (improved ? override_requested : enabled).store(false, std::memory_order_relaxed);
        (improved ? override_failed : failed).store(true, std::memory_order_relaxed);
        device_pipelines.override_active = false;
        std::ostringstream message;
        message << "Endfield SSR: " << (improved ? "Improved SSR override" : "full-resolution alignment")
                << " unavailable for shader 0x" << std::hex << hash << ": "
                << (source_size == 0  ? "shader bytecode missing"
                    : patched.empty() ? "required instruction pattern not found or ambiguous"
                                      : "compute pipeline creation failed")
                << "; keeping base shader(s).";
        reshade::log::message(reshade::log::level::error, message.str().c_str());
        return {};
      }
      std::ostringstream ready;
      ready << "Endfield SSR: prepared " << (api == reshade::api::device_api::d3d11 ? "DX11" : "Vulkan") << " override for 0x" << std::hex << hash;
      reshade::log::message(reshade::log::level::info, ready.str().c_str());
    }

    if (improved && !device_pipelines.override_active) return {};
    if (api == reshade::api::device_api::vulkan)
      recorded_users[context.cmd_list] = context.cmd_list->get_device();
    ++active_replays;
    context.cmd_list->bind_pipeline(reshade::api::pipeline_stage::all_compute, pipeline);
    return {
        .post_callback = [](Context& completed, const void*) {
          const std::lock_guard lock(mutex);
          --active_replays;
          auto* current = renodx::utils::shader::GetCurrentState(completed.cmd_list);
          if (current == nullptr) return;
          auto restore = current->stage_states[renodx::utils::shader::COMPUTE_INDEX].pipeline;
          renodx::utils::shader::GetPipelineShaderDetails(restore, [&](const auto& details) {
            if (details.replacement_pipeline.handle != 0u) restore = details.replacement_pipeline;
          });
          completed.cmd_list->bind_pipeline(reshade::api::pipeline_stage::all_compute, restore);
        },
        .replay = true,
    };
  }
};

inline void OnDestroyLayout(reshade::api::device* device, reshade::api::pipeline_layout layout) {
  const std::lock_guard lock(mutex);
  auto found = devices.find(device);
  if (found == devices.end()) return;
  auto pipeline = found->second.by_layout.find(layout.handle);
  if (pipeline == found->second.by_layout.end()) return;

  for (auto entry : pipeline->second) {
    if (entry.handle != 0u) found->second.retired.push_back(entry);
  }
  found->second.by_layout.erase(pipeline);
  found->second.override_active = false;
}

inline void OnDestroyDevice(reshade::api::device* device) {
  const std::lock_guard lock(mutex);
  std::erase_if(recorded_users, [&](const auto& entry) { return entry.second == device; });
  for (auto it = retirement_fences.begin(); it != retirement_fences.end();) {
    if (it->second.device != device) {
      ++it;
      continue;
    }
    if (it->second.fence.handle) device->destroy_fence(it->second.fence);
    it = retirement_fences.erase(it);
  }
  std::erase_if(queues, [&](auto* queue) { return queue->get_device() == device; });
  auto found = devices.find(device);
  if (found == devices.end()) return;
  for (const auto& [layout, pipelines] : found->second.by_layout) {
    for (auto pipeline : pipelines) {
      if (pipeline.handle != 0u) device->destroy_pipeline(pipeline);
    }
  }
  for (auto pipeline : found->second.retired) device->destroy_pipeline(pipeline);
  devices.erase(found);
}

inline void OnPresent(reshade::api::device* active_device, bool full_resolution, bool improved_override, reshade::api::command_queue* queue, bool native_ready = true) {
  if (!full_resolution) {
    Use(DLL_PROCESS_DETACH);
    return;
  }
  Use(DLL_PROCESS_ATTACH);
  if (queue) OnInitQueue(queue);
  enabled.store(full_resolution && native_ready && !failed.load(std::memory_order_relaxed), std::memory_order_relaxed);
  override_requested.store(improved_override && native_ready && !override_failed.load(std::memory_order_relaxed), std::memory_order_relaxed);
  const std::lock_guard lock(mutex);
  bool improved_ready = false;
  for (auto& [device, cached] : devices) {
    bool ready = false;
    if (override_requested.load(std::memory_order_relaxed)) {
      ready = cached.override_active;
      if (!ready) {
        bool blur_ready = false, blend_ready = false;
        for (const auto& [layout, pipelines] : cached.by_layout) {
          blur_ready |= pipelines[1].handle != 0u;
          blend_ready |= pipelines[2].handle != 0u;
          if (blur_ready && blend_ready) {
            ready = true;
            break;
          }
        }
      }
    }
    if (ready && !cached.override_active) {
      reshade::log::message(reshade::log::level::info, "Endfield SSR: improved blur and blend overrides active.");
    }
    cached.override_active = ready;
    if (device == active_device) improved_ready = cached.override_active;
  }
  if (override_failed.load(std::memory_order_relaxed))
    compatibility::Reject(compatibility::Feature::ImprovedSsr, "SSR shader unavailable", compatibility::Stage::Failed);
  else if (const auto* reason = compatibility::Missing(compatibility::Feature::ImprovedSsr, compatibility::Observe()))
    compatibility::Set(compatibility::Feature::ImprovedSsr, compatibility::Stage::Waiting, reason);
  else if (improved_override_setting < .5f)
    compatibility::Set(compatibility::Feature::ImprovedSsr, compatibility::Stage::Validated, "Off");
  else if (!full_resolution)
    compatibility::Set(compatibility::Feature::ImprovedSsr, compatibility::Stage::Waiting, "Requires full-resolution SSR");
  else if (improved_ready)
    compatibility::Activated(compatibility::Feature::ImprovedSsr, true);
  else
    compatibility::Set(compatibility::Feature::ImprovedSsr, compatibility::Stage::Waiting, "Waiting for SSR shaders");
  if (registered) return;

  for (const auto& hashes : {kVulkanHashes, kDx11Hashes}) {
    for (const auto hash : hashes) {
      renodx::utils::command_action::Register(on_dispatch, {.shader_hash = hash,
                                                            .command_types = renodx::utils::command_action::COMMAND_TYPE_DISPATCH});
    }
  }
#if defined(ENDFIELD_SHADER_UTILS_V2)
  // Register does not rebuild cached actions for pipelines that already exist.
  // Refresh only SSR pipelines, preserving every other addon's registrations.
  renodx::utils::pipeline::internal::shared.data->pipeline_infos.for_each_m([](auto& entry) {
    auto& info = entry.second;
    if (info.details.destroyed) return;
    for (const auto& shader : info.shader_details) {
      if (shader.stage == reshade::api::pipeline_stage::compute_shader
          && (std::find(kVulkanHashes.begin(), kVulkanHashes.end(), shader.shader_hash) != kVulkanHashes.end()
              || std::find(kDx11Hashes.begin(), kDx11Hashes.end(), shader.shader_hash) != kDx11Hashes.end())) {
        renodx::utils::command_action::internal::OnInitPipeline(&info, 0, nullptr);
        break;
      }
    }
  });
#endif
  registered = true;
  renodx::utils::command_action::Use(DLL_PROCESS_ATTACH);
}

inline void Use(DWORD reason) {
  const std::lock_guard lock(mutex);
  if (reason == DLL_PROCESS_ATTACH) {
    cleanup_pending = cleanup_signaled = false;
    if (events_registered) return;
    events_registered = true;
    renodx::utils::shader::use_shader_cache = true;
    shader_dependencies::Use(shader_dependencies::Consumer::Ssr, reason);
    shader_storage::shared.data->use_shader_cache = true;
    reshade::register_event<reshade::addon_event::destroy_pipeline_layout>(OnDestroyLayout);
    reshade::register_event<reshade::addon_event::destroy_device>(OnDestroyDevice);
    reshade::register_event<reshade::addon_event::init_command_queue>(OnInitQueue);
    reshade::register_event<reshade::addon_event::destroy_command_queue>(OnDestroyQueue);
    reshade::register_event<reshade::addon_event::reset_command_list>(OnResetCommandList);
    reshade::register_event<reshade::addon_event::destroy_command_list>(OnResetCommandList);
    reshade::register_event<reshade::addon_event::execute_command_list>(OnExecuteCommandList);
    reshade::register_event<reshade::addon_event::execute_secondary_command_list>(OnExecuteSecondary);
  } else if (reason == DLL_PROCESS_DETACH) {
    if (!events_registered) return;
    enabled.store(false, std::memory_order_relaxed);
    override_requested.store(false, std::memory_order_relaxed);
    if (!cleanup_pending) {
      cleanup_pending = true;
      renodx::utils::command_action::Unregister(on_dispatch);
      registered = false;
    }
    // Queue idle only covers submitted work and can deadlock inside Present.
    // First wait for recordings to release their references, then signal fences
    // and poll completion on subsequent presentations without blocking the CPU.
    if (active_replays || !recorded_users.empty()) return;
    if (!cleanup_signaled) {
      for (auto* queue : queues) {
        auto* device = queue->get_device();
        if (!devices.contains(device) || device->get_api() != reshade::api::device_api::vulkan) continue;
        auto& retirement = retirement_fences[queue];
        retirement.device = device;
        if (!retirement.fence.handle && !device->create_fence(0, reshade::api::fence_flags::none, &retirement.fence)) return;
        if (!queue->signal(retirement.fence, retirement.value + 1)) return;
        ++retirement.value;
      }
      cleanup_signaled = true;
    }
    for (const auto& [queue, retirement] : retirement_fences) {
      if (!retirement.fence.handle || retirement.device->get_completed_fence_value(retirement.fence) < retirement.value) return;
    }
    while (!devices.empty()) OnDestroyDevice(devices.begin()->first);
    queues.clear();
    reshade::unregister_event<reshade::addon_event::destroy_pipeline_layout>(OnDestroyLayout);
    reshade::unregister_event<reshade::addon_event::destroy_device>(OnDestroyDevice);
    reshade::unregister_event<reshade::addon_event::init_command_queue>(OnInitQueue);
    reshade::unregister_event<reshade::addon_event::destroy_command_queue>(OnDestroyQueue);
    reshade::unregister_event<reshade::addon_event::reset_command_list>(OnResetCommandList);
    reshade::unregister_event<reshade::addon_event::destroy_command_list>(OnResetCommandList);
    reshade::unregister_event<reshade::addon_event::execute_command_list>(OnExecuteCommandList);
    reshade::unregister_event<reshade::addon_event::execute_secondary_command_list>(OnExecuteSecondary);
    shader_dependencies::Use(shader_dependencies::Consumer::Ssr, reason);
    events_registered = cleanup_pending = cleanup_signaled = false;
  }
}

}  // namespace endfield::ssr_resolve
