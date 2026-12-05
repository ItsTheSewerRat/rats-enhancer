#include <cassert>
#include "../addon.cpp"
#include "ssr_device_mock.hpp"
static size_t config_reads = 0, event_changes = 0;
extern "C" __declspec(dllexport) void ReShadeLogMessage(void*, int, const char*) {}
extern "C" __declspec(dllexport) void ReShadeRegisterEvent(reshade::addon_event, void*) { ++event_changes; }
extern "C" __declspec(dllexport) void ReShadeUnregisterEvent(reshade::addon_event, void*) { ++event_changes; }
extern "C" __declspec(dllexport) bool ReShadeGetConfigValue(void*, reshade::api::effect_runtime*, const char*, const char*, char*, size_t*) {
  ++config_reads;
  return false;
}
int main() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  renodx::utils::settings::settings = &settings;
  endfield::ui_visibility::InitializeShortcuts();
  ssr_test::Device device;
  ssr_test::Queue queue;
  queue.owner = &device;
  OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  // Background helper devices must not disable native SSR or unregister its callbacks.
  endfield::enhancer::ssr_resolution = 1.f;
  endfield::enhancer::ssr_full_depth = 1.f;
  endfield::ssr_resolve::enabled.store(true);
  endfield::ssr_resolve::events_registered = true;
  const auto before_auxiliary = event_changes;
  device.api = reshade::api::device_api::d3d12;
  OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(endfield::enhancer::ssr_resolution == 1.f && endfield::enhancer::ssr_full_depth == 1.f);
  assert(endfield::ssr_resolve::enabled && endfield::ssr_resolve::events_registered);
  assert(event_changes == before_auxiliary);
  device.api = reshade::api::device_api::vulkan;
  endfield::enhancer::ssr_resolution = endfield::enhancer::ssr_full_depth = 0.f;
  endfield::ssr_resolve::enabled.store(false);
  endfield::ssr_resolve::events_registered = false;
  const auto initial_reads = config_reads;
  assert(initial_reads > 0);
  for (int i = 0; i < 10000; ++i) OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(config_reads == initial_reads && event_changes == 0);
  assert(endfield::native_hooks::entries.empty() && !endfield::native_hooks::initialized);
  assert(!endfield::ui_visibility::detail::installed && !endfield::ui_visibility::detail::api_ready);
  assert(!endfield::ssr_resolve::events_registered && !endfield::ssr_resolve::registered);
  assert(endfield::ssr_resolve::devices.empty() && endfield::ssr_resolve::queues.empty());
  assert(!endfield::uncensor::installed && !endfield::shared_facilities::combat::installed);
  assert(!endfield::enhancer::detail::render_path_hook_installed && !endfield::enhancer::detail::ssr_resolution_hook_installed);
  {
    using namespace endfield;
    {
      static unsigned resolve_calls = 0;
      enhancer::detail::api_ready = true;
      enhancer::detail::thread_attached = true;
      enhancer::detail::domain_get = []() -> void* { ++resolve_calls; return nullptr; };
      lod::requested.store(true);
      ui_visibility::OnPresent();
      assert(resolve_calls > 0 && !ui_visibility::unavailable.load());
      const auto first_attempt = resolve_calls;
      ui_visibility::OnPresent();
      assert(resolve_calls == first_attempt);
      lod::requested.store(false);
      lod::detail::force_lod_dirty.store(true);
      ui_visibility::OnPresent();
      assert(resolve_calls == first_attempt && !lod::detail::force_lod_dirty.load());
      enhancer::detail::api_ready = false;
      enhancer::detail::thread_attached = false;
      enhancer::detail::domain_get = nullptr;
    }
  }
  // Reset writes bindings directly. It must invalidate inherited HUD rules.
  endfield::ui_visibility::hide_quest = 1.f;
  OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(endfield::ui_visibility::auto_hide_elements[0].settings.hidden);
  endfield::ui_visibility::hide_quest = 0.f;
  OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(!endfield::ui_visibility::auto_hide_elements[0].settings.hidden);
  assert(endfield::ui_visibility::detail::requested.load() == 0);
  const auto reset_reads = config_reads;
  for (int i = 0; i < 10000; ++i) OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(config_reads == reset_reads && event_changes == 0);
  assert(endfield::native_hooks::entries.empty());
  auto& group = endfield::ui_visibility::auto_hide_elements[0];
  auto& item = endfield::ui_visibility::hud_elements[0];
  assert(group.settings.transparency == 0 && item.settings.transparency == 0);
  group.settings.transparency = 50;
  assert(endfield::ui_visibility::EffectiveRule(item, group).transparency == 50);
  item.settings.override_group = true;
  assert(endfield::ui_visibility::EffectiveRule(item, group).transparency == 0);
  item.settings.transparency = 75;
  assert(endfield::ui_visibility::EffectiveRule(item, group).transparency == 75);
  assert(endfield::ui_visibility::RuleSpec(item.settings, group.bit).find("transparency=75") != std::string::npos);
  endfield::ui_visibility::rules_dirty.store(true);
  OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  // No game module is loaded in this test; dependency checks reject installation.
  assert(endfield::ui_visibility::auto_hide_spec.find("transparency=50") != std::string::npos);
  group.settings.transparency = 0;
  item.settings.transparency = 0;
  item.settings.override_group = false;
  endfield::ui_visibility::rules_dirty.store(true);
  OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(endfield::ui_visibility::detail::requested.load() == 0);
  const auto transparency_reset_reads = config_reads;
  for (int i = 0; i < 10000; ++i) OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(config_reads == transparency_reset_reads && endfield::native_hooks::entries.empty());
  // Exercise the real render callback: resolution changes must not force DoF on
  // or alter focus/blur, and all four GTAO/DoF writes must restore after the call.
  struct DoF {
    float scale = .5f;
    float focus = 17.f;
    float near_blur = 3.f;
    float far_blur = 5.f;
    bool enabled = false;
  } dof;
  struct Gtao {
    int32_t width = 960, height = 540;
  } gtao;
  struct Parameters {
    Gtao* gtao;
    DoF* dof;
  } parameters{&gtao, &dof};
  struct Quality {
    uint8_t scale_adjust = 1;
  } quality;
  struct Before {
    Quality* quality;
  } before{&quality};
  using namespace endfield::enhancer::detail;
  render_params_gtao_offset = offsetof(Parameters, gtao);
  render_params_dof_offset = offsetof(Parameters, dof);
  gtao_width_offset = offsetof(Gtao, width);
  gtao_height_offset = offsetof(Gtao, height);
  before_culling_settings_offset = offsetof(Before, quality);
  dof_scale_adjust_offset = offsetof(Quality, scale_adjust);
  dof_scale_offset = offsetof(DoF, scale);
  dof_resolution_ready = true;
  gtao_resolution_multiplier.store(2);
  render_path = [](int64_t, void* params, void* culling, void*, void*, void*) {
    auto* values = static_cast<Parameters*>(params);
    const float expected = dof_resolution_override.load();
    assert(values->dof->scale == (expected == 0.f ? .5f : expected));
    assert(static_cast<Before*>(culling)->quality->scale_adjust == (expected == 0.f ? 1 : 0));
    assert(values->gtao->width == 1920 && values->gtao->height == 1080);
    assert(!values->dof->enabled && values->dof->focus == 17.f);
    assert(values->dof->near_blur == 3.f && values->dof->far_blur == 5.f);
  };
  for (float scale : {1.f, 0.f, 1.f, 0.f, 1.f}) {
    dof_resolution_override.store(scale);
    HookedRenderPath(0, &parameters, &before, nullptr, nullptr, nullptr);
    assert(dof.scale == .5f && quality.scale_adjust == 1);
    assert(gtao.width == 960 && gtao.height == 540);
  }
  render_path = nullptr;
  dof_resolution_override.store(0.f);
  gtao_resolution_multiplier.store(1);
  std::puts("PASS DoF resolution live switching, native focus/enable preservation and GTAO restoration");
  std::puts("PASS 10000 all-off presentations: no hooks, game API, config polling or graphics callbacks");
}
