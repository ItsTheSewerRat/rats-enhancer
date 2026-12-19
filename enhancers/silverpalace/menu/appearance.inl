// SPDX-License-Identifier: MIT
namespace appearance {
namespace skin = rats::ui::skin;
namespace api = reshade::api;
skin::Uploads uploads;
std::shared_ptr<artwork::Poster> poster;
bool enabled = true;
int header = artwork::default_header;
struct PageHeader {
    std::string name, key;
    int choice = -1;
};
std::vector<PageHeader> page_headers;

int PageArtwork(std::string_view name) {
    for (const auto& page : page_headers)
        if (page.name == name) return page.choice < 0 ? header : page.choice;
    // Keep third-party tab titles out of INI syntax, including '=' and newlines.
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : name) hash = (hash ^ c) * 1099511628211ull;
    auto& page = page_headers.emplace_back(PageHeader{std::string(name),"Appearance.Header." + std::to_string(hash)});
    rats::config::Get(kConfigSection,page.key.c_str(),page.choice);
    if (page.choice < 0 || page.choice >= int(std::size(artwork::headers))) page.choice = -1;
    return page.choice < 0 ? header : page.choice;
}

void Configure() {
    poster = enabled ? artwork::Poster::Start() : nullptr;
    uploads.Configure({}, false, true, enabled ? artwork::Identify : nullptr);
}

void Load() {
    rats::config::Get(kConfigSection, "Appearance.Enabled", enabled);
    rats::config::Get(kConfigSection, "Appearance.Header", header);
    if (header < 0 || header >= int(std::size(artwork::headers))) header = artwork::default_header;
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

inline constexpr skin::Skin palette{
    .rim = {.79f,.75f,.61f,.66f}, .accent = {1.f,.94f,.77f,1.f}, .panel = {.036f,.036f,.052f,1.f},
    .panel_opacity = .90f};

skin::Skin Prepare(api::effect_runtime* runtime, const char* page = rats::addon::name) {
    auto theme = palette;
    auto* views = runtime->get_private_data<skin::Views>();
    if (!enabled) return theme;
    if (!views) views = runtime->create_private_data<skin::Views>();
    views->Refresh(runtime);
    auto* dev = runtime->get_device();
    if (poster && poster->ready.load(std::memory_order_acquire)) {
        if (!poster->image.pixels.empty()) artwork::Illustrate(theme, views->Get(dev, &poster->image), PageArtwork(page));
        if (!poster->type.atlas.pixels.empty()) {
            theme.letters = views->Get(dev, &poster->type.atlas);
            theme.faces = poster->type.faces;
        }
    }
    theme.sprites[skin::Emblem] = {views->Get(dev), {0,0}, {1,1}, 1.f};
    const auto matched = uploads.Selected();
    for (size_t i = 0; i < matched.size(); ++i) {
        if (!matched[i]) continue;
        const auto& image = *matched[i];
        const auto view = views->Get(dev, &image);
        const skin::Sprite sprite{view, {0,0}, {1,1}, float(image.width) / image.height};
        if (sprite) theme.sprites[i] = sprite;
    }
    if (!theme.sprites[skin::SelectedTab]) theme.sprites[skin::SelectedTab] = theme.sprites[skin::Tab];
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
    const bool active = runtime && overlay_open.load() && name;
    if (active && panels.IsTooltip(name) && enabled)
        return panels.BeginTooltip(skin::current ? *skin::current : palette,begin_window,name,open,flags);
    const bool dock = active && skin::HostPanels::IsDock(name);
    const bool page = active && !dock && panels.IsPage(name,open,flags) && enabled;
    if (page) {
        auto fill = palette.panel;
        fill.w = palette.panel_opacity;
        ImGui::PushStyleColor(ImGuiCol_WindowBg,fill);
    }
    const bool visible = begin_window(name,open,flags);
    if (page) ImGui::PopStyleColor();
    if (dock && enabled) panels.Start(palette,name);
    else if (page && visible && std::strcmp(name,rats::addon::name) != 0) {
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
    if (installed) panels.Finish(enabled);
    if (!enabled) {
        // The last themed frame still references the artwork at this point.
        // Wait until the next overlay callback before releasing its views.
        if (attempted) Disconnect();
        else ReleaseViews(runtime);
    }
}

void AssetBrowser(const skin::Skin& theme) {
    using namespace rats::overlay::detail;
    static const char* copied = nullptr;
    if (skin::Button("Asset browser")) {
        copied = nullptr;
        ImGui::OpenPopup("##theme_assets");
    }
    ImGui::PushStyleColor(ImGuiCol_PopupBg,theme.panel);
    const bool open = ImGui::BeginPopup("##theme_assets");
    ImGui::PopStyleColor();
    if (!open) return;
    const auto assets = skin::ThemeAssets(theme);
    const float em = ImGui::GetFontSize();
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::TextColored(theme.accent,"Asset browser");
    if (copied) ImGui::Text("Copied %s", copied);
    else ImGui::TextDisabled("Click a name to copy its identifier");
    if (ImGui::BeginChild("##sprites", {std::min(36.f*em,display.x*.85f),std::min(29.f*em,display.y*.65f)})) {
        const float col = ImGui::GetContentRegionAvail().x*.48f;
        const auto identifier = [&](const char* name, float height) {
            if (ImGui::Selectable(name,copied == name,ImGuiSelectableFlags_NoAutoClosePopups,{col,height})) {
                ImGui::SetClipboardText(name);
                copied = name;
            }
            ImGui::SameLine();
        };
        skin::SeparatorText("Controls and icons");
        static int selected = 2;
        static constexpr const char* options[]{"Low","Medium","High"};
        identifier("dropdown",ImGui::GetFrameHeight());
        Combo("##preview_combo",-1.f,&selected,options,int(std::size(options)));
        static float level = .65f, off = 0.f, on = 1.f, toggle = 1.f, number = 4096.f;
        for (const auto& entry : drawings) {
            ImGui::PushID(entry.name);
            identifier(entry.name,ImGui::GetFrameHeight());
            auto* value = entry.field == Field::Number ? &number : entry.slot == skin::Track ? &level : entry.slot == skin::Checked ? &on :
                          entry.slot == skin::Count ? &toggle : &off;
            entry.Draw(entry.example,std::max(1.f,ImGui::GetContentRegionAvail().x),value,0.f,1.f);
            ImGui::PopID();
        }
        skin::SeparatorText("Artwork");
        const auto preview = [&](const char* name, const rats::overlay::SpriteV1& sprite) {
            if (!sprite || sprite.aspect <= 0) return;
            ImGui::PushID(name);
            identifier(name,3.4f*em);
            const float width = std::max(1.f,ImGui::GetContentRegionAvail().x);
            const float h = std::min(3.f*em, width/sprite.aspect);
            const float w = h*sprite.aspect;
            const auto p = ImGui::GetCursorScreenPos();
            const float x = p.x+width*.5f, y = p.y+1.7f*em;
            ImGui::Dummy({width,3.4f*em});
            if (ImGui::IsItemVisible())
                ImGui::GetWindowDrawList()->AddImage(ImTextureRef(sprite.texture), {x-w*.5f,y-h*.5f}, {x+w*.5f,y+h*.5f},
                    {sprite.u0,sprite.v0}, {sprite.u1,sprite.v1});
            ImGui::PopID();
        };
        if (theme.atlas_region)
            for (const auto& item : artwork::headers)
                preview(item.id,skin::ExportSprite(theme.atlas_region(theme.panorama.texture,item.id)));
        for (const auto& entry : textures) {
            if (entry.sprite != &rats::overlay::AssetsV1::panorama)
                preview(entry.name,assets.*entry.sprite);
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

void Draw() {
    if (!skin::CollapsingHeader("Overlay appearance")) return;
    if (skin::SettingCheckbox("Use Silver Palace Theme", &enabled)) {
        rats::config::Set(kConfigSection, "Appearance.Enabled", enabled);
        Configure();
    }
    if (!enabled) return;
    static int target = 0;
    ImGui::TextUnformatted("Apply header to");
    ImGui::SetNextItemWidth(-1.f);
    if (skin::BeginCombo("##header_target",target ? page_headers[target-1].name.c_str() : "Default for all tabs")) {
        if (skin::ComboOption("Default for all tabs",target == 0)) target = 0;
        for (int i = 0; i < int(page_headers.size()); ++i) {
            ImGui::PushID(i);
            if (skin::ComboOption(page_headers[i].name.c_str(),target == i+1)) target = i+1;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open an addon's tab once to add it to this list.");
    ImGui::TextUnformatted("Header artwork");
    auto& choice = target ? page_headers[target-1].choice : header;
    ImGui::SetNextItemWidth(-1.f);
    if (skin::BeginCombo("##header_art", choice < 0 ? "Use default" : artwork::headers[choice].name)) {
        for (int i = target ? -1 : 0; i < int(std::size(artwork::headers)); ++i) {
            if (skin::ComboOption(i < 0 ? "Use default" : artwork::headers[i].name, i == choice)) {
                choice = i;
                rats::config::Set(kConfigSection, target ? page_headers[target-1].key.c_str() : "Appearance.Header", choice);
            }
        }
        ImGui::EndCombo();
    }
    if (skin::current) AssetBrowser(*skin::current);
}
} // namespace appearance
