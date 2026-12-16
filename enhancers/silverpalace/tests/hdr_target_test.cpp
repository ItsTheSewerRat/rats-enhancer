// SPDX-License-Identifier: MIT
#include "../hdr/hud_target.hpp"
#include <renodx/src/utils/resource.hpp>
#include <cassert>

int main() {
    using namespace silverpalace::hdr;
    using namespace reshade::api;
    auto& owner = renodx::utils::resource::shared;
    auto* dev = reinterpret_cast<device*>(&owner); // Identity only.
    const Surface ui{17, 7, 1920, 1080, 87};
    const resource_view rtv{42};
    assert(!FindRegistry());
    assert(HudTarget(nullptr, dev, rtv, ui).SameResource(ui));
    assert(owner.RegisterModule());
    auto* registry = FindRegistry();
    assert(registry && registry == owner.data && owner.IsEventHandler());
    const auto resolve = [&] { return HudTarget(registry, dev, rtv, ui); };
    assert(!resolve().handle);
    auto& view = registry->resource_view_infos[rtv.handle];
    view.device = dev;
    view.view = rtv;
    view.original_resource = {ui.handle};
    view.usage = resource_usage::render_target;
    view.desc.format = format::b8g8r8a8_unorm;
    assert(resolve().SameResource(ui));

    // Same RTV, newly upgraded backing. Never copy to the old BGRA8 texture.
    view.clone_enabled = true;
    assert(!resolve().handle);
    view.clone = {43};
    view.clone_resource = {18};
    view.clone_desc.format = format::r16g16b16a16_float;
    assert(!resolve().handle);
    auto& clone = registry->resource_infos[view.clone_resource.handle];
    clone.device = dev;
    clone.resource = view.clone_resource;
    clone.fallback = view.original_resource;
    clone.is_clone = true;
    const auto target = resolve();
    assert(target.handle == 18 && target.serial == ui.serial && target.SameSize(ui));
    assert(target.fmt == static_cast<uint32_t>(format::r16g16b16a16_float));
    assert(!HudTarget(registry, nullptr, rtv, ui).handle);
    view.clone_can_deactivate = true;
    assert(!resolve().handle);
    view.clone_can_deactivate = false;
    clone.destroyed = true;
    assert(!resolve().handle);
    clone.destroyed = false;
    clone.fallback = {19};
    assert(!resolve().handle);
    clone.fallback = view.original_resource;
    view.clone_desc.format = format::r8g8b8a8_unorm;
    assert(!resolve().handle);
    view.clone_desc.format = format::r16g16b16a16_float;
    view.destroyed = true;
    assert(!resolve().handle);
    assert(owner.UnregisterModule());
    assert(!FindRegistry());
}
