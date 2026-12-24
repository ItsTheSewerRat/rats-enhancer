// SPDX-License-Identifier: MIT
namespace appearance {
namespace skin = rats::ui::skin;
namespace api = reshade::api;
skin::Uploads uploads;
// Negative until the enabled theme has finished reading its disk cache.
std::atomic_int pending_layers{-1};
std::shared_ptr<artwork::Poster> poster;
bool enabled = true;
bool release_pending = false;
#include "assignments.inl"

// The game thread requests paths individually using the same one-based
// indices as the upload cache. Never expose a game object to the renderer.
int ArtworkList(void* state) {
    const auto& player = dialogue::player;
    const int missing = dialogue::active.load() ? pending_layers.load() : -1;
    const int args = player.top(state);
    if (!args) {
        player.push_integer(state,missing);
        return 1;
    }
    if (missing <= 0) return 0;
    int valid = 0;
    if (args == 2) {
        const auto count = player.to_integer(state,1,&valid);
        const auto error = player.to_integer(state,2,&valid);
        char message[144];
        std::snprintf(message,sizeof(message),
                      "Theme: %d of %u textures missing after preload (%lld resolved, result %lld)",
                      std::popcount(unsigned(missing)),unsigned(scenery::Count),
                      static_cast<long long>(count),static_cast<long long>(error));
        reshade::log::message(reshade::log::level::warning,message);
        return 0;
    }
    if (args != 1) return 0;
    const auto index = player.to_integer(state,1,&valid);
    if (!valid || index < 1 || index > scenery::Count || !(unsigned(missing) & (1u << (index-1)))) return 0;
    try {
        player.push_string(state,scenery::ObjectPath(unsigned(index-1)).c_str());
        return 1;
    } catch (const std::bad_alloc&) { return 0; }
}

void Configure() {
    pending_layers = -1;
    poster = enabled ? artwork::Poster::Start() : nullptr;
    // Retain the bounded upload cache across toggles. Some native sprites
    // are uploaded only once during startup. GPU views are released by Overlay.
    uploads.Configure({},false,false,enabled ? +[](std::string_view label,const skin::Image& image) {
        const int missing = pending_layers.load(std::memory_order_relaxed);
        if (!missing) return artwork::Identify(label,image);
        if (const auto layer = scenery::Identify(image,missing < 0 ? 0u : scenery::all ^ unsigned(missing))) return layer;
        return artwork::Identify(label,image);
    } : nullptr);
}

void Load() {
    dialogue::player.artwork_list = ArtworkList;
    rats::config::Get(kConfigSection, "Appearance.Enabled", enabled);
    LoadArtwork();
    if (enabled) Configure();
}
bool Copy(api::command_list* cmd, api::resource src, uint64_t offset, uint32_t w, uint32_t h,
          api::resource dst, uint32_t sub, const api::subresource_box* box) {
    return uploads.Copy(cmd, src, offset, w, h, dst, sub, box);
}

void ReleaseViews(api::effect_runtime* runtime) {
    if (auto* views = runtime->get_private_data<skin::Views>()) {
        views->Clear(runtime);
        runtime->destroy_private_data<skin::Views>();
    }
}

using theme_ui::palette;

// A layer is shared by the wallpaper, category bands and addon consumers.
// Create its GPU view only when one of them actually asks for it.
skin::Sprite LoadLayer(api::effect_runtime* runtime, size_t index) {
    if (!poster || !poster->ready.load(std::memory_order_acquire) || index >= scenery::Count) return {};
    const auto& image = poster->scenery.images[index];
    if (!image) return {};
    auto* views = runtime->get_private_data<skin::Views>();
    if (!views || index >= views->layers.size()) return {};
    auto& sprite = views->layers[index];
    if (!sprite) {
        const auto view = views->Get(runtime->get_device(),image.get());
        sprite = {view,{0,0},{1,1},float(image->width)/image->height};
    }
    return sprite;
}

skin::Skin Prepare(api::effect_runtime* runtime, const char* page = rats::addon::name, int menu = -1) {
    auto theme = palette;
    theme.named_sprite = theme_ui::NamedSprite;
    if (!enabled) return theme;
    auto* views = runtime->get_private_data<skin::Views>();
    if (!views) views = runtime->create_private_data<skin::Views>();
    release_pending = true;
    const auto selected = PageArtwork(page,menu);
    views->Refresh(runtime);
    auto* dev = runtime->get_device();
    if (poster && poster->ready.load(std::memory_order_acquire)) {
        if (!poster->image.pixels.empty()) artwork::Illustrate(theme, views->Get(dev, &poster->image), selected.header,poster->composite);
        if (views->layers.empty()) views->layers.resize(scenery::Count);
        theme.layers = views->layers;
        theme.runtime = runtime;
        theme.load_layer = LoadLayer;
        // The V1 backdrop slot exposes the active base image. A missing
        // landscape falls back to the composed sky until it arrives.
        theme.backdrop = theme_ui::Backdrop(theme,selected.background);
        if (!poster->type.atlas.pixels.empty()) {
            theme.letters = views->Get(dev, &poster->type.atlas);
            theme.faces = poster->type.faces;
        }
    }
    const auto revision = uploads.Revision();
    if (views->sprite_revision != revision) {
        const auto matched = uploads.Selected();
        views->sprites = {};
        views->sprites[skin::Emblem] = {views->Get(dev), {0,0}, {1,1}, 1.f};
        for (size_t i = 0; i < matched.size(); ++i) {
            if (!matched[i] || i == skin::Wallpaper) continue;
            const auto& image = *matched[i];
            const auto view = views->Get(dev, &image);
            if (view) views->sprites[i] = {view, {0,0}, {1,1}, float(image.width) / image.height};
        }
        if (!views->sprites[skin::SelectedTab]) views->sprites[skin::SelectedTab] = views->sprites[skin::Tab];
        views->sprite_revision = revision;
    }
    theme.sprites = views->sprites;
    return theme;
}

// Registered overlays run before the reshade_overlay event. Reserve the
// banner in ImGui layout before ReShade or an addon submits its first item.
thread_local skin::HostPanels panels;
using BeginWindow = decltype(&ImGui::Begin);
using EndWindow = decltype(&ImGui::End);
BeginWindow begin_window = nullptr;
EndWindow end_window = nullptr;

bool Begin(const char* name, bool* open, ImGuiWindowFlags flags) {
    auto* runtime = shortcut_runtime.load();
    // ReShade can recreate its runtime with the overlay still visible. The
    // open event only reports transitions, so use the host windows themselves.
    if (!runtime || !enabled || !name) return begin_window(name,open,flags);
    if (panels.IsTooltip(name))
        return panels.BeginTooltip(skin::current ? *skin::current : palette,begin_window,name,open,flags);
    if (skin::HostPanels::IsDock(name)) {
        const bool visible = begin_window(name,open,flags);
        panels.Start(palette,name);
        return visible;
    }
    if (!panels.IsPage(name,open,flags)) return begin_window(name,open,flags);
    if (!overlay_open.load()) overlay_open.store(true);
    const bool visible = theme_ui::BeginFramed(begin_window,name,open,flags,palette.panel_opacity);
    if (visible && std::strcmp(name,rats::addon::name) != 0) {
        try { panels.Start(Prepare(runtime,name),name,runtime); }
        catch (const std::bad_alloc&) { /* Keep the native page usable. */ }
    }
    return visible;
}

void End() {
    panels.BeforeEnd();
    end_window();
}

// Use only the named ImGui SDK entries owned by this ReShade instance.
// Undo a partial attachment and retain the Enhancer's own scoped theme.
bool installed = false, attempted = false;
void Disconnect() {
    attempted = false;
    if (!installed) return;
    const auto* table = imgui_function_table_instance();
    rats::inline_hook::Change(reinterpret_cast<uintptr_t>(table->Begin), &begin_window, Begin, false);
    rats::inline_hook::Change(reinterpret_cast<uintptr_t>(table->End), &end_window, End, false);
    installed = false;
}

void Connect() {
    if (attempted) return;
    attempted = true;
    const auto* table = imgui_function_table_instance();
    const auto owned = [](auto target) {
        HMODULE module = nullptr;
        return target && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(target), &module) &&
            module == reshade::internal::get_reshade_module_handle();
    };
    if (table && owned(table->Begin) && owned(table->End) &&
        rats::inline_hook::Change(reinterpret_cast<uintptr_t>(table->End), &end_window, End, true)) {
        if (rats::inline_hook::Change(reinterpret_cast<uintptr_t>(table->Begin), &begin_window, Begin, true)) {
            installed = true;
            return;
        }
        rats::inline_hook::Change(reinterpret_cast<uintptr_t>(table->End), &end_window, End, false);
    }
    reshade::log::message(reshade::log::level::warning, "Theme: ReShade page styling unavailable");
}

void Overlay(api::effect_runtime* runtime) {
    if (runtime != shortcut_runtime.load()) return;
    if (enabled && !attempted) Connect();
    // Collect even with the overlay closed. Only the overlay thread touches
    // the poster once ready. The D3D12 observer sees a bit mask, never an SRV.
    const int missing = pending_layers.load(std::memory_order_relaxed);
    if (poster && missing && poster->ready.load(std::memory_order_acquire)) {
        auto& cache = poster->scenery;
        try { cache.Collect(uploads); }
        catch (const std::bad_alloc&) { /* Continue with memory-only artwork. */ }
        const int remaining = int(scenery::all ^ cache.loaded);
        if (remaining != missing) pending_layers.store(remaining,std::memory_order_relaxed);
    }
    if (installed) panels.Finish(enabled);
    if (!enabled) {
        // The last themed frame still references the artwork at this point.
        // Wait until the next overlay callback before releasing its views.
        if (attempted) Disconnect();
        else if (release_pending) {
            ReleaseViews(runtime);
            release_pending = false;
        }
    }
}

#include "assets.inl"

void Draw() {
    if (skin::current || !enabled)
        theme_ui::ChapterHeading(theme_ui::Panel::Appearance,theme_ui::illustrations::Appearance,"Overlay appearance",
                                 "Choose the background and header artwork.");
    else if (!skin::CollapsingHeader("Overlay appearance")) return;
    if (skin::SettingCheckbox("Use Silver Palace Theme", &enabled)) {
        rats::config::Set(kConfigSection, "Appearance.Enabled", enabled);
        Configure();
    }
    if (!enabled || !skin::current) return;
    DrawAssignments();
    AssetBrowser(*skin::current);
}
} // namespace appearance
