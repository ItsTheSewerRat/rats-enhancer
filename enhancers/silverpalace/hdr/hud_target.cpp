// SPDX-License-Identifier: MIT
#include "hud_target.hpp"
#include <renodx/src/utils/resource.hpp>

namespace silverpalace::hdr {

// Observe the registry opened by RenoDX at addon load. Do not join the event
// election or install a second resource tracker when running standalone.
Registry* FindRegistry() {
    using Control = renodx::utils::cross_addon::internal::ControlBlock<Registry>;
    Registry* registry = nullptr;
    auto slot = renodx::utils::platform::OpenProcessSharedSlot<Control>(
        __uuidof(Registry), [&](Control* control) {
            if (control && control->event_handler) registry = control->data;
        });
    if (slot.view) UnmapViewOfFile(slot.view);
    if (slot.handle) CloseHandle(slot.handle);
    return registry;
}

// RenoDX can replace the contents of the game's D3D12 RTV descriptor in
// place. ReShade still reports the logical BGRA8 resource for that handle.
Surface HudTarget(Registry* registry, reshade::api::device* dev, reshade::api::resource_view rtv,
                  const Surface& ui) {
    using namespace reshade::api;
    if (!registry) return ui;
    Surface target{};
    registry->resource_view_infos.if_contains(rtv.handle, [&](const auto& pair) {
        const auto& info = pair.second;
        if (info.destroyed || info.is_clone || info.device != dev || info.view != rtv ||
            info.original_resource.handle != ui.handle || info.usage != resource_usage::render_target ||
            info.desc.format != format::b8g8r8a8_unorm) return;
        if (!info.clone.handle && !info.clone_resource.handle && !info.clone_target && !info.clone_enabled) {
            target = ui;
        } else if (info.clone_enabled && !info.clone_can_deactivate && info.clone.handle &&
                   info.clone_resource.handle && info.clone_resource.handle != ui.handle &&
                   info.clone_desc.format == format::r16g16b16a16_float) {
            target = {info.clone_resource.handle, ui.serial, ui.w, ui.h, static_cast<uint32_t>(info.clone_desc.format)};
        }
    });
    if (!target.handle || target.handle == ui.handle) return target;

    // Validate the reverse association before touching a native resource.
    // Release the view lock first to avoid nesting RenoDX's two map locks.
    bool live = false;
    registry->resource_infos.if_contains(target.handle, [&](const auto& pair) {
        const auto& info = pair.second;
        live = !info.destroyed && info.is_clone && info.device == dev &&
               info.resource.handle == target.handle && info.fallback.handle == ui.handle;
    });
    return live ? target : Surface{};
}
}
