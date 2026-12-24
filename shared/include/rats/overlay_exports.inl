// SPDX-License-Identifier: MIT
// Include once in the addon that provides the theme.
#include <rats/overlay_assets.hpp>
#include <rats/skin_dock.hpp>
#include <string_view>

namespace rats::overlay {
namespace detail {
// The browser and the public export resolve exactly the same identifiers.
inline SpriteV1 ResolveTexture(const AssetsV1& assets, const ui::skin::Skin* theme, std::string_view key) {
    for (const auto& entry : textures)
        if (entry.name == key && assets.*entry.sprite) return assets.*entry.sprite;
    if (theme && theme->atlas_region)
        if (const auto art = theme->atlas_region(theme->panorama.texture,key)) return ui::skin::ExportSprite(art);
    if (theme && theme->named_sprite) return ui::skin::ExportSprite(theme->named_sprite(*theme,key));
    return {};
}
}

extern "C" __declspec(dllexport) uint64_t RatsTextureV1(
    reshade::api::effect_runtime* runtime, const char* name, float* region) {
    const auto* assets = UseAssets(runtime, None);
    if (!assets || !name) return 0;
    const auto sprite = detail::ResolveTexture(*assets,ui::skin::HostPanels::PublishedTheme(runtime),name);
    if (sprite && region) {
        region[0] = sprite.u0;
        region[1] = sprite.v0;
        region[2] = sprite.u1;
        region[3] = sprite.v1;
        region[4] = sprite.aspect;
    }
    return sprite.texture;
}

extern "C" __declspec(dllexport) uint32_t RatsColorV1(
    reshade::api::effect_runtime* runtime, const char* name) {
    const auto* assets = UseAssets(runtime, None);
    if (!assets || !name) return 0;
    const std::string_view key(name);
    if (key == "accent") return assets->accent;
    if (key == "rim") return assets->rim;
    if (key == "panel") return assets->panel;
    return 0;
}

extern "C" __declspec(dllexport) bool RatsOverrideV1(
    reshade::api::effect_runtime* runtime, uint32_t parts) {
    return !(parts & ~All) && UseAssets(runtime, parts) != nullptr;
}

namespace detail {
namespace skin = rats::ui::skin;
enum class Field { Standard, Number, Label };
struct Drawing {
    const char* name;
    const char* example;
    skin::Slot slot;
    skin::Glyph glyph = skin::Glyph::None;
    Field field = Field::Standard;

    bool Paint(ImVec2 p, ImVec2 size) const {
        using namespace skin;
        if (glyph == Glyph::None && (slot == Count || slot == Check || slot == Checked)) return false;
        if (!ImGui::IsRectVisible(p,{p.x+size.x,p.y+size.y})) return true;
        const float side = std::min(size.x,size.y);
        const float x = p.x+size.x*.5f, y = p.y+size.y*.5f;
        if (glyph == Glyph::Reset || glyph == Glyph::Configure || glyph == Glyph::Delete)
            ActionIcon(glyph,{x-side*.5f,y-side*.5f},side,ImGui::GetColorU32(current->accent));
        else if (glyph != Glyph::None) TabIcon(glyph,x,y,side*.36f);
        else if (slot == Halo) SelectionHalo(x,y,side*.48f);
        else if (slot == Arrow) DropdownArrow(x,y,side*.22f);
        else BackgroundAt(slot,p,size);
        return true;
    }

    int Draw(const char* label, float width, float* value, float low, float high) const {
        using namespace skin;
        const float h = ImGui::GetFrameHeight();
        if (field == Field::Number) {
            if (!value) return -1;
            ImGui::SetNextItemWidth(width);
            return ImGui::InputFloat(label,value,0,0,"%.7g");
        }
        if (field == Field::Label) {
            RowLabel(label,Label(label,false,ImGui::GetFontSize()),false);
            return 0;
        }
        if (glyph == Glyph::Reset || glyph == Glyph::Configure || glyph == Glyph::Delete)
            return ActionButton(glyph,label);
        if (glyph != Glyph::None || slot == Halo || slot == Arrow) {
            Paint(ImGui::GetCursorScreenPos(),{h,h});
            ImGui::Dummy({h,h});
            return 0;
        }
        switch (slot) {
        case Tab: case SelectedTab: case Action: case HoverTab: case HoverAction:
            return Button(label, {width,slot == Action || slot == HoverAction ? h : h*1.35f}, slot);
        case Check: case Checked: case Count: {
            bool on = value ? *value != 0 : slot == Checked;
            const bool changed = slot == Count
                ? SettingCheckbox(label,&on,ImGui::GetContentRegionAvail().x-width) : Checkbox(label,&on);
            if (changed && value) *value = on ? 1.f : 0.f;
            return changed;
        }
        case Track:
            if (!value || !(low < high)) return -1;
            ImGui::SetNextItemWidth(width);
            return SliderFloat(label,value,low,high,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        case Section:
            SeparatorText(label,width);
            return 0;
        case Row: case HoverRow: case Banner:
            skin::Background(slot,{width,h});
            ImGui::Dummy({width,h});
            return 0;
        default: return -1;
        }
    }
};
inline constexpr Drawing drawings[] = {
    {"button","Apply",skin::Action}, {"hover_button","Apply",skin::HoverAction},
    {"tab","Camera",skin::Tab}, {"selected_tab","Camera",skin::SelectedTab},
    {"hover_tab","Camera",skin::HoverTab}, {"checkbox","Option",skin::Check},
    {"checked","Option",skin::Checked}, {"slider_track","##level",skin::Track},
    {"toggle","Option",skin::Count},
    {"label","Reflection Quality",skin::Count,skin::Glyph::None,Field::Label},
    {"number","##value",skin::Count,skin::Glyph::None,Field::Number},
    {"reset","Reset",skin::Count,skin::Glyph::Reset},
    {"configure","Configure",skin::Count,skin::Glyph::Configure},
    {"delete","Delete",skin::Count,skin::Glyph::Delete},
    {"section","Graphics",skin::Section}, {"row","",skin::Row}, {"hover_row","",skin::HoverRow},
    {"banner","",skin::Banner}, {"halo","",skin::Halo}, {"arrow","",skin::Arrow},
    {"compass","",skin::Count,skin::Glyph::Compass}, {"eye","",skin::Count,skin::Glyph::Eye},
    {"camera","",skin::Count,skin::Glyph::Camera}, {"dialogue","",skin::Count,skin::Glyph::Dialogue},
    {"sound","",skin::Count,skin::Glyph::Sound}, {"sliders","",skin::Count,skin::Glyph::Sliders},
    {"input","",skin::Count,skin::Glyph::Input}
};

inline bool Paint(std::string_view key, ImVec2 p, ImVec2 size) {
    for (const auto& entry : drawings)
        if (key == entry.name) return entry.Paint(p,size);
    const auto* decoration = skin::current->decoration;
    return decoration && decoration->paint && decoration->paint(key,p,size);
}

inline int Combo(const char* id, float width, int* selected, const char* const* items, int count) {
    if (!id || !selected || !items || count <= 0 || *selected < -1 || *selected >= count) return -1;
    for (int i = 0; i < count; ++i) if (!items[i]) return -1;
    ImGui::SetNextItemWidth(width);
    return skin::Combo(id, selected, items, count);
}
}

// Consumers can mix ordinary ImGui inputs with our widgets. Pop the returned
// number of colors in the same callback, after drawing the styled region.
extern "C" __declspec(dllexport) int RatsPushColorsV1(reshade::api::effect_runtime* runtime) {
    const auto* theme = detail::skin::HostPanels::PublishedTheme(runtime);
    if (!theme) return 0;
    UseAssets(runtime,Controls);
    return detail::skin::PushPanelColors(*theme);
}

extern "C" __declspec(dllexport) bool RatsPaintV1(reshade::api::effect_runtime* runtime,
    const char* name, float x, float y, float width, float height) {
    const auto* theme = detail::skin::HostPanels::PublishedTheme(runtime);
    if (!theme || !name || !(width > 0 && height > 0)) return false;
    detail::skin::Scope scope(theme);
    if (!detail::Paint(name,{x,y},{width,height})) return false;
    UseAssets(runtime,Controls);
    return true;
}

extern "C" __declspec(dllexport) int RatsComboV1(reshade::api::effect_runtime* runtime,
    const char* id, float width, int* selected, const char* const* items, int count) {
    const auto* theme = detail::skin::HostPanels::PublishedTheme(runtime);
    if (!theme) return -1;
    detail::skin::Scope scope(theme);
    const int result = detail::Combo(id,width > 0 ? width : -1.f,selected,items,count);
    if (result >= 0) UseAssets(runtime,Controls);
    return result;
}

// -1 lets the caller fall back to its own widget. Values stay with the caller.
extern "C" __declspec(dllexport) int RatsDrawV1(reshade::api::effect_runtime* runtime,
    const char* name, const char* label, float width, float* value, float low, float high) {
    const auto* theme = detail::skin::HostPanels::PublishedTheme(runtime);
    if (!theme || !name) return -1;
    const std::string_view key(name);
    for (const auto& entry : detail::drawings) {
        if (key != entry.name) continue;
        detail::skin::Scope scope(theme);
        const int result = entry.Draw(label ? label : entry.name,
            width > 0 ? width : std::max(1.f,ImGui::GetContentRegionAvail().x),value,low,high);
        if (result >= 0) UseAssets(runtime, Controls);
        return result;
    }
    return -1;
}
}
