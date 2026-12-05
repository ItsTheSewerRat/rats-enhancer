#define ENDFIELD_SHADER_UTILS_V2 1
#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <iostream>
#include <set>
#include "../graphics/ssr/ssr_resolve.hpp"
#include "./ssr_device_mock.hpp"

extern "C" __declspec(dllexport) const char* const NAME = "Enhancer SSR lifecycle tests";
static std::set<std::pair<reshade::addon_event, void*>> events;
extern "C" __declspec(dllexport) void ReShadeLogMessage(void*, int, const char*) {}
extern "C" __declspec(dllexport) void ReShadeRegisterEvent(reshade::addon_event event, void* callback) {
  events.emplace(event, callback);
}
extern "C" __declspec(dllexport) void ReShadeUnregisterEvent(reshade::addon_event event, void* callback) {
  events.erase({event, callback});
}

int main() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  using namespace endfield;
  // Reproduce a command list created before shader callbacks attach. No init
  // event is replayed when the user enables SSR; the first bind must be safe.
  ssr_test::Device late_device;
  for (auto api : {reshade::api::device_api::d3d11, reshade::api::device_api::d3d12,
                   reshade::api::device_api::vulkan, reshade::api::device_api::opengl}) {
    late_device.api = api;
    ssr_test::CommandList late_command;
    late_command.owner = &late_device;
    assert(!renodx::utils::shader::GetCurrentState(&late_command));
    ssr_resolve::OnPresent(&late_device, true, false, nullptr);
#if defined(ENDFIELD_SHADER_UTILS_V2)
    // The current renderer tracks command state separately. Missing state is a
    // safe miss; command lists created before tracking may need a restart.
    renodx::utils::state::OnBindPipeline(&late_command, reshade::api::pipeline_stage::all_compute,
                                       {17}, renodx::utils::pipeline::PipelineBindPoint::COMPUTE);
    assert(!renodx::utils::shader::GetCurrentState(&late_command));
    renodx::utils::state::OnInitCommandList(&late_command);
    renodx::utils::state::OnBindPipeline(&late_command, reshade::api::pipeline_stage::all_compute,
                                       {17}, renodx::utils::pipeline::PipelineBindPoint::COMPUTE);
    assert(renodx::utils::state::GetBoundShaderPipeline(&late_command, reshade::api::pipeline_stage::compute_shader).handle == 17);
    ssr_resolve::OnPresent(&late_device, false, false, nullptr);
    ssr_resolve::OnPresent(&late_device, true, false, nullptr);
    renodx::utils::state::OnResetCommandList(&late_command);
    assert(renodx::utils::state::GetBoundShaderPipeline(&late_command, reshade::api::pipeline_stage::compute_shader).handle == 0);
    renodx::utils::state::OnDestroyCommandList(&late_command);
    assert(!renodx::utils::shader::GetCurrentState(&late_command));
#else
    renodx::utils::shader::OnBindPipeline(&late_command, reshade::api::pipeline_stage::all_compute, {17});
    auto* state = renodx::utils::shader::GetCurrentState(&late_command);
    assert(state && state->stage_states[renodx::utils::shader::COMPUTE_INDEX].pipeline.handle == 17);
    // A repeated init must preserve a lazily initialized command list.
    renodx::utils::shader::OnInitCommandList(&late_command);
    assert(renodx::utils::shader::GetCurrentState(&late_command) == state);
    ssr_resolve::OnPresent(&late_device, false, false, nullptr);
    ssr_resolve::OnPresent(&late_device, true, false, nullptr);
    renodx::utils::shader::OnBindPipeline(&late_command, reshade::api::pipeline_stage::pixel_shader, {18});
    assert(state->stage_states[renodx::utils::shader::COMPUTE_INDEX].pipeline.handle == 17);
    assert(state->stage_states[renodx::utils::shader::PIXEL_INDEX].pipeline.handle == 18);
    renodx::utils::shader::OnResetCommandList(&late_command);
    assert(state->last_pipeline.handle == 0);
    renodx::utils::shader::OnDestroyCommandList(&late_command);
    assert(!renodx::utils::shader::GetCurrentState(&late_command));
#endif
    ssr_resolve::OnPresent(&late_device, false, false, nullptr);
  }
  // Off does not register observers, even after repeated enable/disable.
  assert(events.empty());
  assert(ssr_resolve::devices.empty() && ssr_resolve::queues.empty());
  assert(ssr_resolve::retirement_fences.empty() && ssr_resolve::recorded_users.empty());
  ssr_resolve::OnPresent(nullptr, false, false, nullptr);
  assert(events.empty());
  // Keep capture alive while the requested native hook waits for the engine.
  ssr_resolve::OnPresent(nullptr, true, true, nullptr, false);
  assert(ssr_resolve::events_registered && !ssr_resolve::enabled && !ssr_resolve::override_requested);
  ssr_resolve::OnPresent(nullptr, true, true, nullptr, true);
  assert(ssr_resolve::enabled && ssr_resolve::override_requested && ssr_resolve::registered_override);
  ssr_resolve::OnPresent(nullptr, true, false, nullptr);
  assert(ssr_resolve::enabled && !ssr_resolve::override_requested && !ssr_resolve::registered_override);
  ssr_resolve::OnPresent(nullptr, false, false, nullptr);
  assert(events.empty());
  // SSR alone must register dispatch callbacks after adding its filters.
  ssr_resolve::OnPresent(nullptr, true, false, nullptr);
  assert(events.contains({reshade::addon_event::dispatch,
                          reinterpret_cast<void*>(renodx::utils::command_action::internal::OnDispatch)}));
  ssr_resolve::OnPresent(nullptr, false, false, nullptr);
  assert(!renodx::utils::shader::internal::shared.IsEventHandler());
#if defined(ENDFIELD_SHADER_UTILS_V2)
  // Match identity without optional bytecode-cache entries. This used to return
  // silently before reaching a prepared Improved SSR replacement.
  ssr_test::Device matched_device;
  ssr_test::CommandList matched_command;
  matched_command.owner = &matched_device;
  matched_command.allow_pipeline_bind = true;
  constexpr auto renderer_callback = []<typename Context>(Context& context)
      -> renodx::utils::command_action::CallbackResult<Context> {
    context.cmd_list->bind_pipeline(reshade::api::pipeline_stage::all_compute, {53});
    return {};
  };
  renodx::utils::command_action::Register(renderer_callback, {.shader_hash = 0x102BAE1F,
      .command_types = renodx::utils::command_action::COMMAND_TYPE_DISPATCH});
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  renodx::utils::state::OnInitCommandList(&matched_command);
  renodx::utils::state::OnBindPipeline(&matched_command, reshade::api::pipeline_stage::all_compute,
                                     {51}, renodx::utils::pipeline::PipelineBindPoint::COMPUTE);
  renodx::utils::pipeline::PipelineInfo info;
  info.pipeline = {51};
  info.device = &matched_device;
  info.layout = {71};
  info.shader_details.push_back({.subobject_index = 0, .shader_hash = 0x102BAE1F, .stage = reshade::api::pipeline_stage::compute_shader});
  assert(info.details.subobject_shaders.empty());
  renodx::utils::pipeline::internal::shared.data->pipeline_infos.emplace(51, std::move(info));
  renodx::utils::pipeline::internal::shared.data->pipeline_infos.modify_if(51, [](auto& entry) {
    renodx::utils::command_action::internal::OnInitPipeline(&entry.second, 0, nullptr);
  });
  ssr_resolve::devices[&matched_device].by_layout[71][1] = {61};
  ssr_resolve::devices[&matched_device].by_layout[71][2] = {62};
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  renodx::utils::command_action::CommandContext<renodx::utils::command_action::DispatchArguments> context;
  context.cmd_list = &matched_command;
  context.matched_shader_hash = 0x102BAE1F;
  context.matched_stage_state = renodx::utils::shader::StageState{
      .stage = reshade::api::pipeline_stage::compute_shader, .pipeline = {51}};
  auto result = ssr_resolve::on_dispatch(context);
  assert(result.replay && result.post_callback && matched_command.last_bound.handle == 62);
  result.post_callback(context, nullptr);
  assert(matched_command.last_bound.handle == 51);
  // Exercise the real dispatcher: direct invocation missed stale registrations.
  assert(renodx::utils::command_action::internal::OnDispatch(&matched_command, 1, 1, 1));
  assert(matched_command.last_dispatched.handle == 62);
  for (int cycle = 0; cycle < 3; ++cycle) {
    ssr_resolve::OnPresent(&matched_device, false, false, nullptr);
    const auto before = matched_command.dispatch_count;
    assert(!renodx::utils::command_action::internal::OnDispatch(&matched_command, 1, 1, 1));
    assert(matched_command.dispatch_count == before);
    ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
    assert(renodx::utils::command_action::internal::OnDispatch(&matched_command, 1, 1, 1));
    assert(matched_command.dispatch_count == before + 1 && matched_command.last_dispatched.handle == 62);
  }
  // Complete retirement, then re-enable without recreating the game's pipeline.
  ssr_resolve::OnResetCommandList(&matched_command);
  ssr_resolve::OnPresent(&matched_device, false, false, nullptr);
  assert(!ssr_resolve::events_registered);
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  ssr_resolve::devices[&matched_device].by_layout[71][1] = {63};
  ssr_resolve::devices[&matched_device].by_layout[71][2] = {64};
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  assert(renodx::utils::command_action::internal::OnDispatch(&matched_command, 1, 1, 1));
  assert(matched_command.last_dispatched.handle == 64);
  renodx::utils::command_action::Unregister(renderer_callback);
  renodx::utils::state::OnDestroyCommandList(&matched_command);
  ssr_resolve::OnResetCommandList(&matched_command);
  ssr_resolve::OnPresent(&matched_device, false, false, nullptr);
  renodx::utils::pipeline::internal::shared.data->pipeline_infos.erase(51);
#endif
  // Recordings may be submitted after disable: keep the pipeline until both
  // recording references and GPU fence completion have been retired.
  ssr_test::Device device;
  ssr_test::Queue queue;
  queue.owner = &device;
  auto* secondary = reinterpret_cast<reshade::api::command_list*>(uintptr_t{1});
  auto* primary = reinterpret_cast<reshade::api::command_list*>(uintptr_t{2});
  ssr_resolve::OnPresent(&device, true, false, &queue);
  ssr_resolve::devices[&device].by_layout[1][0] = {42};
  ssr_resolve::recorded_users[secondary] = &device;
  ssr_resolve::OnExecuteSecondary(primary, secondary);
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(ssr_resolve::cleanup_pending && !ssr_resolve::enabled && !ssr_resolve::registered);
  assert(queue.signals == 0 && device.pipelines_destroyed == 0);
  ssr_resolve::OnResetCommandList(secondary);
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(queue.signals == 0);  // Primary recording still owns a reference.
  ssr_resolve::OnResetCommandList(primary);
  ssr_resolve::active_replays = 1;
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(queue.signals == 0);  // Do not release shader state during a replay.
  ssr_resolve::active_replays = 0;
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(queue.signals == 1 && device.pipelines_destroyed == 0);
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(queue.signals == 1 && ssr_resolve::events_registered);
  // Re-enable cancels retirement without destroying an in-flight pipeline.
  ssr_resolve::OnPresent(&device, true, false, &queue);
  assert(!ssr_resolve::cleanup_pending && device.pipelines_destroyed == 0);
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(queue.signaled == 2 && device.pipelines_destroyed == 0);
  device.completed = 1;
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(device.pipelines_destroyed == 0);  // Old fence completion is insufficient.
  device.completed = queue.signaled;
  ssr_resolve::OnPresent(&device, false, false, &queue);
  assert(device.pipelines_destroyed == 1 && device.fences_destroyed == 1);
  assert(!ssr_resolve::events_registered && ssr_resolve::recorded_users.empty());
  std::cout << "Passed SSR dependency ownership and repeated disable/reactivation\n";
}
