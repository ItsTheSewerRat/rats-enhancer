#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <iostream>
#include <set>
#include "../../graphics/ssr/ssr_resolve.hpp"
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
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  using namespace endfield;
  assert(!ssr_resolve::PrepareDx11Shader(2, __0x4ED659BE).empty());
  assert(ssr_resolve::PrepareDx11Shader(2, __0xDA42CB07).empty());
  assert(ssr_resolve::PrepareDx11Shader(3, __0x4ED659BE).empty());
  assert(ssr_resolve::PrepareDx11Shader(2, __0x4ED659BE.first(16)).empty());
  ssr_test::Device matched_device;
  matched_device.api = reshade::api::device_api::d3d11;
  ssr_test::CommandList matched_command;
  matched_command.owner = &matched_device;
  matched_command.allow_pipeline_bind = true;
  constexpr auto renderer_callback = []<typename Context>(Context& context)
      -> renodx::utils::command_action::CallbackResult<Context> {
    context.cmd_list->bind_pipeline(reshade::api::pipeline_stage::all_compute, {53});
    return {};
  };
  renodx::utils::command_action::Register(renderer_callback, {.shader_hash = 0x4ED659BE,
      .command_types = renodx::utils::command_action::COMMAND_TYPE_DISPATCH});
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  renodx::utils::state::OnInitCommandList(&matched_command);
  renodx::utils::state::OnBindPipeline(&matched_command, reshade::api::pipeline_stage::all_compute,
                                     {51}, renodx::utils::pipeline::PipelineBindPoint::COMPUTE);
  renodx::utils::pipeline::PipelineInfo info;
  info.pipeline = {51};
  info.device = &matched_device;
  info.layout = {0};
  info.shader_details.push_back({.subobject_index = 0, .shader_hash = 0x4ED659BE, .stage = reshade::api::pipeline_stage::compute_shader});
  assert(info.details.subobject_shaders.empty());
  renodx::utils::pipeline::internal::shared.data->pipeline_infos.emplace(51, std::move(info));
  renodx::utils::pipeline::internal::shared.data->pipeline_infos.modify_if(51, [](auto& entry) {
    renodx::utils::command_action::internal::OnInitPipeline(&entry.second, 0, nullptr);
  });
  ssr_resolve::devices[&matched_device].by_layout[0][1] = {61};
  ssr_resolve::devices[&matched_device].by_layout[0][2] = {62};
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  renodx::utils::command_action::CommandContext<renodx::utils::command_action::DispatchArguments> context;
  context.cmd_list = &matched_command;
  context.matched_shader_hash = 0x4ED659BE;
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
    ssr_resolve::devices[&matched_device].by_layout[0][1] = {61};
    ssr_resolve::devices[&matched_device].by_layout[0][2] = {62};
    ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
    assert(renodx::utils::command_action::internal::OnDispatch(&matched_command, 1, 1, 1));
    assert(matched_command.dispatch_count == before + 1 && matched_command.last_dispatched.handle == 62);
  }
  // Complete retirement, then re-enable without recreating the game's pipeline.
  ssr_resolve::OnResetCommandList(&matched_command);
  ssr_resolve::OnPresent(&matched_device, false, false, nullptr);
  assert(!ssr_resolve::events_registered);
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  ssr_resolve::devices[&matched_device].by_layout[0][1] = {63};
  ssr_resolve::devices[&matched_device].by_layout[0][2] = {64};
  ssr_resolve::OnPresent(&matched_device, true, true, nullptr);
  assert(renodx::utils::command_action::internal::OnDispatch(&matched_command, 1, 1, 1));
  assert(matched_command.last_dispatched.handle == 64);
  renodx::utils::command_action::Unregister(renderer_callback);
  renodx::utils::state::OnDestroyCommandList(&matched_command);
  ssr_resolve::OnResetCommandList(&matched_command);
  ssr_resolve::OnPresent(&matched_device, false, false, nullptr);
  renodx::utils::pipeline::internal::shared.data->pipeline_infos.erase(51);
  assert(events.empty());
  std::cout << "DX11 SSR dispatch, zero layout, paired activation and toggles passed\n";
}
