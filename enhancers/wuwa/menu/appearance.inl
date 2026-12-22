// SPDX-License-Identifier: MIT
#include "settings_skin.inl"

namespace appearance {
namespace skin = rats::ui::skin;
namespace api = reshade::api;
skin::Uploads uploads;
std::shared_ptr<artwork::Poster> poster;
std::atomic<api::effect_runtime*> owner{};
bool enabled = true;
bool active = false;
std::once_flag initialized;
std::array<skin::Sprite, std::size(artwork::headers)> previews{};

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
    rats::config::Get(kPresetLibrarySection,page.key.c_str(),page.choice);
    if (!artwork::ValidHeader(page.choice)) page.choice = -1;
    return page.choice < 0 ? header : page.choice;
}

void Configure() {
    active = enabled && enhancer_profile != 0;
    previews = {};
    poster = active ? artwork::Poster::Start() : nullptr;
    uploads.Configure({}, false, true, active ? artwork::Identify : nullptr);
}

void Load(api::device*) {
    std::call_once(initialized, [] {
        rats::config::Get(kPresetLibrarySection, "Appearance.Enabled", enabled);
        rats::config::Get(kPresetLibrarySection, "Appearance.Header", header);
        if (!artwork::ValidHeader(header)) header = artwork::default_header;
        int slot = 1;
        rats::config::Get(kPresetLibrarySection, "Enhancer.Preset", slot);
        if (enabled && slot) Configure();
    });
}
bool Copy(api::command_list* cmd, api::resource src, uint64_t offset, uint32_t w, uint32_t h,
          api::resource dst, uint32_t sub, const api::subresource_box* box) {
    if (w!=h || w<32 || w>512) return false;
    return uploads.Copy(cmd, src, offset, w, h, dst, sub, box);
}

void ReleaseViews(api::effect_runtime* runtime) {
    if (auto* views = runtime->get_private_data<skin::Views>()) {
        views->Clear(runtime);
        runtime->destroy_private_data<skin::Views>();
    }
}

inline constexpr auto palette = [] {
    auto theme = settings::palette;
    theme.decoration = &settings::decoration<artwork::cast_header>;
    return theme;
}();

skin::Skin Prepare(api::effect_runtime* runtime, const char* page = rats::addon::name) {
    auto theme = palette;
    auto* views = runtime->get_private_data<skin::Views>();
    if (!active || runtime != owner.load()) return theme;
    const auto selected = PageArtwork(page);
    if (!views) views = runtime->create_private_data<skin::Views>();
    views->Refresh(runtime);
    auto* dev = runtime->get_device();
    theme.sprites[skin::Emblem] = {views->Get(dev), {0,0}, {1,1}, 1.f};
    const auto matched = uploads.Selected();
    auto sprite = [&](skin::Slot slot) -> skin::Sprite {
        const auto& image = matched[slot];
        if (!image) return {};
        return {views->Get(dev, image.get()), {0,0}, {1,1}, float(image->width) / image->height};
    };
    for (const auto& icon : artwork::icons) theme.tab_icons[size_t(icon.glyph)] = sprite(icon.slot);
    if (poster && poster->ready.load(std::memory_order_acquire)) {
        if (!poster->image.pixels.empty()) {
            const auto view = views->Get(dev, &poster->image);
            for (int i = 1; i < artwork::header_count; ++i) previews[i] = poster->Artwork(view,i);
            poster->Illustrate(theme,view,selected);
            if (previews[artwork::news_header] && (selected==artwork::news_header ||
                !artwork::ValidHeader(selected) || !previews[selected]))
                theme.decoration=&settings::decoration<artwork::news_header>;
            else if (selected==artwork::default_header || selected==artwork::split_header)
                theme.decoration=&settings::decoration<artwork::split_header>;
            else if (selected==artwork::rovers_header)
                theme.decoration=&settings::decoration<artwork::rovers_header>;
            theme.atlas_region = [](ImTextureID, std::string_view id) -> skin::Sprite {
                for (size_t i = 1; i < previews.size(); ++i)
                    if (id == artwork::headers[i].id) return previews[i];
                return {};
            };
        }
        if (!poster->type.atlas.pixels.empty()) {
            theme.letters = views->Get(dev, &poster->type.atlas);
            theme.faces = poster->type.faces;
        }
    }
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
    auto* runtime = owner.load();
    const bool visible_overlay = active && runtime && hover_overlay_open.load() && name;
    if (visible_overlay && panels.IsTooltip(name))
        return panels.BeginTooltip(skin::current ? *skin::current : palette,begin_window,name,open,flags);
    const bool dock = visible_overlay && skin::HostPanels::IsDock(name);
    const bool page = visible_overlay && !dock && panels.IsPage(name,open,flags);
    // The themed surface supplies the tint. A second fill underneath makes it opaque.
    if (page) ImGui::PushStyleColor(ImGuiCol_WindowBg,ImVec4(0,0,0,0));
    const bool visible = begin_window(name,open,flags);
    if (page) ImGui::PopStyleColor();
    if (dock) panels.Start(palette,name);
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

void Init(api::effect_runtime* runtime) {
    Load(runtime->get_device());
    api::effect_runtime* empty = nullptr;
    if (runtime->get_hwnd()) owner.compare_exchange_strong(empty,runtime);
}

void Destroy(api::effect_runtime* runtime) {
    if (runtime == owner.load()) {
        Disconnect();
        owner.store(nullptr);
        previews = {};
        hover_overlay_open.store(false);
    }
    ReleaseViews(runtime);
}

void Overlay(api::effect_runtime* runtime) {
    if (!owner.load() && runtime->get_hwnd()) Init(runtime);
    if (runtime != owner.load()) return;
    if (active && !attempted) Connect();
    if (installed) panels.Finish(active);
    if (!active) {
        // The last themed frame still references the artwork at this point.
        // Wait until the next overlay callback before releasing its views.
        if (attempted) Disconnect();
        else ReleaseViews(runtime);
    }

    static rats::ui::StartupUpdate notice;
    if (notice.Finished()) return;
    const auto* update=rats::updates::Available(rats::addon::slug,rats::addon::version);
    if (!update || GetForegroundWindow()!=runtime->get_hwnd()) return;
    const auto theme=active ? Prepare(runtime) : skin::Skin{};
    const skin::Scope scope(active ? &theme : nullptr);
    if (notice.Draw(update) && !hover_overlay_open.load()) runtime->block_input_next_frame();
}

void AssetBrowser(const skin::Skin& theme) {
    using namespace rats::overlay::detail;
    static const char* copied = nullptr;
    if (skin::Button(i18n::Label("Asset browser"))) {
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
    ImGui::TextColored(theme.accent,"%s",i18n::Tr("Asset browser"));
    if (copied) ImGui::Text(i18n::Tr("Copied %s"), copied);
    else ImGui::TextDisabled("%s",i18n::Tr("Click a name to copy its identifier"));
    if (ImGui::BeginChild("##sprites", {std::min(36.f*em,display.x*.85f),std::min(29.f*em,display.y*.65f)})) {
        const float col = ImGui::GetContentRegionAvail().x*.48f;
        const auto identifier = [&](const char* name, float height) {
            if (ImGui::Selectable(name,copied == name,ImGuiSelectableFlags_NoAutoClosePopups,{col,height})) {
                ImGui::SetClipboardText(name);
                copied = name;
            }
            ImGui::SameLine();
        };
        skin::SeparatorText(i18n::Tr("Controls and icons"));
        static int selected = 2;
        const char* options[]{i18n::Tr("Low"),i18n::Tr("Medium"),i18n::Tr("High")};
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
        skin::SeparatorText(i18n::Tr("Artwork"));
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
        for (const auto& entry : artwork::icons)
            preview(entry.name,skin::ExportSprite(theme.tab_icons[size_t(entry.glyph)]));
        for (const auto& entry : textures) {
            preview(entry.name,assets.*entry.sprite);
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

void Draw() {
    if (!skin::CollapsingHeader(i18n::Label("Overlay appearance"))) return;
    if (skin::SettingCheckbox(i18n::Label("Use WuWa theme"), &enabled)) {
        rats::config::Set(kPresetLibrarySection, "Appearance.Enabled", enabled);
        Configure();
    }
    if (!enabled) return;
    static int target = 0;
    ImGui::TextUnformatted(i18n::Tr("Apply header to"));
    ImGui::SetNextItemWidth(-1.f);
    if (skin::BeginCombo("##header_target",target ? page_headers[target-1].name.c_str() : i18n::Tr("Default for all tabs"))) {
        if (skin::ComboOption(i18n::Tr("Default for all tabs"),target == 0)) target = 0;
        for (int i = 0; i < int(page_headers.size()); ++i) {
            ImGui::PushID(i);
            if (skin::ComboOption(page_headers[i].name.c_str(),target == i+1)) target = i+1;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",i18n::Tr("Open an addon's tab once to add it to this list."));
    ImGui::TextUnformatted(i18n::Tr("Header artwork"));
    auto& choice = target ? page_headers[target-1].choice : header;
    ImGui::SetNextItemWidth(-1.f);
    const auto name = [&](int i) -> const char* {
        if (i == 2 && previews[i] && poster && poster->anna) return i18n::Tr("Anna");
        return i18n::Tr(i < 0 ? "Use default" : artwork::headers[i].name);
    };
    if (skin::BeginCombo("##header_art", name(choice))) {
        for (int i=target ? -1 : 0; i<artwork::header_count; ++i) {
            if (i>0 && !previews[i]) continue;
            if (skin::ComboOption(name(i), i == choice)) {
                choice = i;
                rats::config::Set(kPresetLibrarySection, target ? page_headers[target-1].key.c_str() : "Appearance.Header", choice);
            }
            if (i > 0 && ImGui::BeginItemTooltip()) {
                const auto& image=previews[i];
                if (image && image.aspect>0) {
                    const float width=std::min(ImGui::GetFontSize()*24,ImGui::GetIO().DisplaySize.x*.7f);
                    if (artwork::CastHeader(i)) {
                        const auto pos=ImGui::GetCursorScreenPos();
                        const float height=width/settings::CastAspect(image,i);
                        ImGui::Dummy({width,height});
                        settings::DrawCast(image,pos,{pos.x+width,pos.y+height},i);
                    } else ImGui::Image(ImTextureRef(image.texture),{width,width/image.aspect},image.begin,image.end);
                }
                ImGui::EndTooltip();
            }
        }
        ImGui::EndCombo();
    }
    if (choice>0 && !previews[choice])
        ImGui::TextDisabled("%s",i18n::Tr("Artwork unavailable. Using Automatic."));
    ImGui::SetItemTooltip("%s", i18n::Tr("Automatic prefers 4.0 artwork. Other choices depend on installed assets."));
    if (skin::current) AssetBrowser(*skin::current);
}
} // namespace appearance
