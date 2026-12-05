#pragma once
#include "lens_trigger_result.hpp"

// GPU coverage queries use the original material's alpha test. Query resets
// are submitted on an immediate command list outside all game render passes;
// a fence must complete before a slot can be recorded again. No GPU waits.
namespace gpu_trigger {
constexpr uint32_t kSlots = 8192;
using Key = std::array<uint64_t, 12>;
struct Hash {
  size_t operator()(const Key& key) const {
    size_t hash = 1469598103934665603ull;
    for (auto value : key) { hash ^= value; hash *= 1099511628211ull; }
    return hash;
  }
};
using Hit = LensTriggerResult;
struct Slot {
  Key key{};
  Hit result{};
  command_list* owner = nullptr;
  uint64_t reset_ticket = 0;
  fence reset_done{};
  bool recorded = false, submitted = false, completed = false, retired = false, available = false;
};
struct Buffers {
  std::array<uint64_t, 6> vertices{};
  uint64_t index = 0, offset = 0;
  uint32_t index_size = 0;
  std::array<uint64_t, 8> tables{};
  std::array<uint32_t, 3> dynamic_values{};
  uint32_t dynamic_mask = 0;
  bool game_query = false;
  float selected = 0;
};
struct State {
  struct SubmissionFence { fence handle{}; uint64_t ticket = 0; };
  query_heap heap{};
  fence reset_fence{};
  uint64_t ticket = 0, frame = 0;
  uint64_t probes = 0, hits_read = 0, masks = 0;
  bool failed = false;
  std::vector<Slot> slots;
  std::vector<uint32_t> available;
  std::unordered_map<Key, Hit, Hash> hits;
  std::unordered_map<command_list*, Buffers> buffers;
  std::unordered_map<command_queue*, SubmissionFence> submission_fences;
  std::unordered_set<command_list*> primary;
  PFN_vkCmdResetQueryPool reset = nullptr;
  PFN_vkCmdBeginQuery begin = nullptr;
  PFN_vkCmdEndQuery end = nullptr;
};
inline std::unordered_map<device*, State> states;
inline thread_local bool internal = false;
inline constexpr std::array<dynamic_state, 3> query_dynamic_states{
    dynamic_state::depth_enable, dynamic_state::depth_write_mask, dynamic_state::stencil_enable};

inline pipeline Clone(device* dev, pipeline_layout layout, uint32_t count, const pipeline_subobject* objects, uint32_t* dynamic_mask) {
  std::vector<pipeline_subobject> copy(objects, objects + count);
  blend_desc blend{};
  depth_stencil_desc depth{};
  std::vector<dynamic_state> dynamic;
  for (auto& object : copy) {
    if (!object.count || !object.data) continue;
    if (object.type == pipeline_subobject_type::blend_state) blend = *static_cast<const blend_desc*>(object.data);
    if (object.type == pipeline_subobject_type::depth_stencil_state) depth = *static_cast<const depth_stencil_desc*>(object.data);
    if (object.type == pipeline_subobject_type::dynamic_pipeline_states) {
      for (uint32_t i = 0; i < object.count; ++i) {
        const auto value = static_cast<const dynamic_state*>(object.data)[i];
        // ReShade cannot restore Vulkan per-attachment dynamic write masks.
        if (value == dynamic_state::render_target_write_mask) return {};
        for (size_t j = 0; j < query_dynamic_states.size(); ++j)
          if (value == query_dynamic_states[j]) *dynamic_mask |= 1u << j;
        if (value != dynamic_state::render_target_write_mask && value != dynamic_state::depth_enable
            && value != dynamic_state::depth_write_mask && value != dynamic_state::stencil_enable)
          dynamic.push_back(value);
      }
    }
  }
  std::fill(std::begin(blend.render_target_write_mask), std::end(blend.render_target_write_mask), uint8_t{0});
  depth.depth_enable = false;
  depth.depth_write_mask = false;
  depth.stencil_enable = false;
  copy.erase(std::remove_if(copy.begin(), copy.end(), [](const auto& object) {
    return object.type == pipeline_subobject_type::blend_state || object.type == pipeline_subobject_type::depth_stencil_state
        || object.type == pipeline_subobject_type::dynamic_pipeline_states;
  }), copy.end());
  copy.push_back({pipeline_subobject_type::blend_state, 1, &blend});
  copy.push_back({pipeline_subobject_type::depth_stencil_state, 1, &depth});
  if (!dynamic.empty()) copy.push_back({pipeline_subobject_type::dynamic_pipeline_states, static_cast<uint32_t>(dynamic.size()), dynamic.data()});
  pipeline result{};
  if (!dev->create_pipeline(layout, static_cast<uint32_t>(copy.size()), copy.data(), &result)) return {};
  return result;
}

inline void Present(command_queue* queue, bool requested) {
  auto* dev = queue->get_device();
  if (dev->get_api() != device_api::vulkan) return;
  std::unique_lock lock(mutex);
  auto& state = states[dev];
  ++state.frame;
  if (state.failed) return;
  if (!requested) {
    state.hits.clear();
    if (!state.heap.handle) return;
  }
  if (!state.heap.handle) {
    auto module = GetModuleHandleW(L"vulkan-1.dll");
    auto get = module ? reinterpret_cast<PFN_vkGetDeviceProcAddr>(GetProcAddress(module, "vkGetDeviceProcAddr")) : nullptr;
    if (get) {
      const auto native = reinterpret_cast<VkDevice>(dev->get_native());
      state.reset = reinterpret_cast<PFN_vkCmdResetQueryPool>(get(native, "vkCmdResetQueryPool"));
      state.begin = reinterpret_cast<PFN_vkCmdBeginQuery>(get(native, "vkCmdBeginQuery"));
      state.end = reinterpret_cast<PFN_vkCmdEndQuery>(get(native, "vkCmdEndQuery"));
    }
    if (!state.reset || !state.begin || !state.end
        || !dev->create_query_heap(query_type::occlusion, kSlots, &state.heap)
        || !dev->create_fence(0, fence_flags::none, &state.reset_fence)) {
      state.failed = true;
      reshade::log::message(reshade::log::level::error, "[Lens] GPU trigger query/fence unavailable; clearance disabled");
      return;
    }
    state.slots.resize(kSlots);
  }
  const uint64_t complete = dev->get_completed_fence_value(state.reset_fence);
  std::unordered_map<uint64_t, uint64_t> reset_completion;
  std::vector<uint32_t> reset;
  for (uint32_t i = 0; i < state.slots.size(); ++i) {
    auto& slot = state.slots[i];
    if (slot.recorded && slot.submitted && !slot.completed) {
      auto [ready, inserted] = reset_completion.try_emplace(slot.reset_done.handle, 0);
      if (inserted && slot.reset_done.handle) ready->second = dev->get_completed_fence_value(slot.reset_done);
      uint64_t samples = 0;
      if (slot.reset_done.handle && ready->second >= slot.reset_ticket
          && dev->get_query_heap_results(state.heap, i, 1, &samples, sizeof(samples))) {
        slot.completed = true;
        slot.result.hit = samples != 0;
        if (samples) ++state.hits_read;
        // Retain the recording age, not the readback age. A late result must
        // not revive an old camera/object configuration.
        auto& hit = state.hits[slot.key];
        if (slot.result.frame >= hit.frame) hit = slot.result;
      }
    }
    if ((!slot.recorded && !slot.reset_ticket) || (slot.retired && (!slot.submitted || slot.completed))) reset.push_back(i);
    else if (!slot.recorded && !slot.available && slot.reset_ticket <= complete) {
      slot.available = true;
      state.available.push_back(i);
    }
  }
  for (auto it = state.hits.begin(); it != state.hits.end();) {
    if (state.frame > it->second.frame + 8) it = state.hits.erase(it); else ++it;
  }
  if (requested && state.frame % 120 == 0) {
    char message[192];
    std::snprintf(message, sizeof(message), "[Lens GPU trigger] probes=%llu positive=%llu masked=%llu available=%zu cached=%zu",
        state.probes, state.hits_read, state.masks, state.available.size(), state.hits.size());
    reshade::log::message(reshade::log::level::info, message);
  }
  if (reset.empty()) return;
  auto* cmd = queue->get_immediate_command_list();
  if (!cmd) return;
  // Raw Vulkan commands do not set ReShade's _has_commands flag. Record an
  // execution barrier through its API so flush actually submits this batch,
  // and order resets after prior query use without changing resource state.
  cmd->barrier(resource{0}, resource_usage::undefined, resource_usage::undefined);
  const uint64_t ticket = ++state.ticket;
  for (auto index : reset) {
    state.reset(reinterpret_cast<VkCommandBuffer>(cmd->get_native()), reinterpret_cast<VkQueryPool>(state.heap.handle), index, 1);
    state.slots[index] = {};
    state.slots[index].reset_ticket = ticket;
  }
  const auto fence = state.reset_fence;
  lock.unlock();
  queue->flush_immediate_command_list();
  if (!queue->signal(fence, ticket)) {
    std::lock_guard failed_lock(mutex);
    states[dev].failed = true;
  }
}

inline void Reset(command_list* cmd) {
  auto& state = states[cmd->get_device()];
  state.buffers.erase(cmd);
  for (auto& slot : state.slots) if (slot.owner == cmd) { slot.retired = true; slot.owner = nullptr; }
}
inline void Submit(command_queue* queue, command_list* cmd) {
  std::unique_lock lock(mutex);
  auto& state = states[cmd->get_device()];
  // Direct queue submission proves this is a primary command buffer. Do not
  // insert queries into an unclassified/inherited secondary render pass.
  state.primary.insert(cmd);
  const auto owns = [&](const auto& slot) { return slot.owner == cmd; };
  if (std::none_of(state.slots.begin(), state.slots.end(), owns)) return;
  auto& clock = state.submission_fences[queue];
  if (!clock.handle.handle && !cmd->get_device()->create_fence(0, fence_flags::none, &clock.handle)) state.failed = true;
  const uint64_t ticket = ++clock.ticket;
  const auto fence = clock.handle;
  auto* immediate = queue->get_immediate_command_list();
  if (!immediate) { state.failed = true; return; }
  // As above, native resets alone are invisible to the immediate-list flush.
  immediate->barrier(resource{0}, resource_usage::undefined, resource_usage::undefined);
  for (uint32_t i = 0; i < state.slots.size(); ++i) {
    auto& slot = state.slots[i];
    if (!owns(slot)) continue;
    // Reset before every execution, including a cached command-buffer replay.
    // Fence completion prevents reading the previous execution's availability.
    state.reset(reinterpret_cast<VkCommandBuffer>(immediate->get_native()), reinterpret_cast<VkQueryPool>(state.heap.handle), i, 1);
    slot.submitted = true; slot.completed = false;
    slot.reset_done = fence; slot.reset_ticket = ticket;
  }
  lock.unlock();
  queue->flush_immediate_command_list();
  if (fence.handle && !queue->signal(fence, ticket)) {
    std::lock_guard failed_lock(mutex);
    states[cmd->get_device()].failed = true;
  }
}
inline void VertexBuffers(command_list* cmd, uint32_t first, uint32_t count, const resource* buffers,
                          const uint64_t* offsets, const uint32_t*) {
  if (internal) return;
  std::lock_guard lock(mutex);
  auto& values = states[cmd->get_device()].buffers[cmd].vertices;
  for (uint32_t i = 0; i < count && first + i < 3; ++i) {
    values[(first + i) * 2] = buffers[i].handle;
    values[(first + i) * 2 + 1] = offsets ? offsets[i] : 0;
  }
}
inline void IndexBuffer(command_list* cmd, resource buffer, uint64_t offset, uint32_t size) {
  if (internal) return;
  std::lock_guard lock(mutex);
  auto& value = states[cmd->get_device()].buffers[cmd];
  value.index = buffer.handle; value.offset = offset; value.index_size = size;
}
inline void Tables(command_list* cmd, shader_stage stages, pipeline_layout, uint32_t first, uint32_t count, const descriptor_table* tables) {
  if (internal || (stages & shader_stage::all_graphics) == shader_stage{}) return;
  std::lock_guard lock(mutex);
  auto& values = states[cmd->get_device()].buffers[cmd].tables;
  for (uint32_t i = 0; i < count && first + i < values.size(); ++i) values[first + i] = tables[i].handle;
}
inline void DynamicStates(command_list* cmd, uint32_t count, const dynamic_state* values, const uint32_t* data) {
  if (internal) return;
  std::lock_guard lock(mutex);
  auto& state = states[cmd->get_device()].buffers[cmd];
  for (uint32_t i = 0; i < count; ++i)
    for (size_t j = 0; j < query_dynamic_states.size(); ++j)
      if (values[i] == query_dynamic_states[j]) { state.dynamic_mask |= 1u << j; state.dynamic_values[j] = data[i]; }
}
inline bool BeginGameQuery(command_list* cmd, query_heap, query_type type, uint32_t) {
  if (!internal && (type == query_type::occlusion || type == query_type::binary_occlusion)) {
    std::lock_guard lock(mutex);
    states[cmd->get_device()].buffers[cmd].game_query = true;
  }
  return false;
}
inline bool EndGameQuery(command_list* cmd, query_heap, query_type type, uint32_t) {
  if (!internal && (type == query_type::occlusion || type == query_type::binary_occlusion)) {
    std::lock_guard lock(mutex);
    states[cmd->get_device()].buffers[cmd].game_query = false;
  }
  return false;
}

template<class Draw>
bool Render(command_list* cmd, uint32_t count, uint32_t instances, uint32_t first, int32_t base,
            uint32_t first_instance, bool indexed, Draw draw, bool replay_tail = false) {
  if (internal) return false;
  Layout layout;
  {
    std::lock_guard lock(mutex);
    layout = commands[cmd].layout;
  }
  if (!layout.handle.handle) return false;
  std::array<float, 48> pose{};
  Apply(cmd, 0.f, &pose);
  // Avoid broad batch activation. Each instance gets its own coverage result;
  // unsupported giant/indirect batches remain visible instead of hiding peers.
  if (pose[0] < .5f || !layout.query.handle || instances == 0 || instances > 64) return false;
  std::array<uint32_t, 3> restore_dynamic{};
  {
    std::lock_guard lock(mutex);
    const auto& state = states[cmd->get_device()].buffers[cmd];
    if (state.game_query) return false;
    if (!states[cmd->get_device()].primary.contains(cmd)) return false;
    if ((state.dynamic_mask & layout.query_dynamic) != layout.query_dynamic) return false;
    restore_dynamic = state.dynamic_values;
  }
  internal = true;
  for (uint32_t instance = 0; instance < instances; ++instance) {
    int slot_index = -1;
    bool selected = false;
    query_heap heap{};
    PFN_vkCmdBeginQuery begin = nullptr;
    PFN_vkCmdEndQuery end = nullptr;
    {
      std::lock_guard lock(mutex);
      auto& state = states[cmd->get_device()];
      const auto& buffers = state.buffers[cmd];
      Key key{};
      std::copy(buffers.vertices.begin(), buffers.vertices.end(), key.begin());
      key[6] = indexed ? buffers.index : 0;
      key[7] = indexed ? buffers.offset : 0;
      key[8] = (uint64_t(count) << 32) | first;
      key[9] = (uint64_t(static_cast<uint32_t>(base)) << 32) | (first_instance + instance);
      key[10] = indexed ? buffers.index_size : 0;
      // Captured HGRP vertices index the object-matrix array in set 2 with
      // gl_InstanceIndex. Set 1 is material data; set 0 is frame/view data.
      // Share depth/color results only for the same object table and instance.
      key[11] = buffers.tables[2];
      // Camera-depth and color variants share a geometry key, avoiding a
      // depth/color mismatch while preserving distinct index ranges.
      if (!state.failed && state.heap.handle && buffers.vertices[0] && key[11]) {
        auto hit = state.hits.find(key);
        if (hit != state.hits.end()) selected = hit->second.AppliesTo(pose, state.frame);
        if (!state.available.empty()) {
          const uint32_t i = state.available.back();
          state.available.pop_back();
          auto& slot = state.slots[i];
          slot.available = false;
          slot_index = static_cast<int>(i);
          slot.key = key; slot.owner = cmd; slot.recorded = true;
          ++state.probes;
          slot.result = {false, state.frame, pose};
          heap = state.heap; begin = state.begin; end = state.end;
        }
        if (selected) ++state.masks;
      }
    }
    if (slot_index >= 0) {
      cmd->bind_pipeline(pipeline_stage::all_graphics, layout.query);
      Apply(cmd, -1.f);
      begin(reinterpret_cast<VkCommandBuffer>(cmd->get_native()), reinterpret_cast<VkQueryPool>(heap.handle), slot_index, 0);
      draw(first_instance + instance);
      end(reinterpret_cast<VkCommandBuffer>(cmd->get_native()), reinterpret_cast<VkQueryPool>(heap.handle), slot_index);
      cmd->bind_pipeline(pipeline_stage::all_graphics, layout.original);
      for (size_t j = 0; j < query_dynamic_states.size(); ++j)
        if (layout.query_dynamic & (1u << j)) cmd->bind_pipeline_states(1, &query_dynamic_states[j], &restore_dynamic[j]);
    }
    Apply(cmd, selected ? 1.f : 0.f);
    if (!replay_tail || instance + 1 != instances) draw(first_instance + instance);
  }
  internal = false;
  return true;
}
}
