// SPDX-License-Identifier: MIT
#pragma once
#include <rats/skin_textures.hpp>
#include <string>

namespace silverpalace::artwork {
namespace skin = rats::ui::skin;

// Exact object names shared by StartUpDev/UI/Atlas and UI/Common/Atlas/Sprites.
// Prefer complete frames over their individual glow, focus, fill and mask layers.
struct Asset { const char* name; skin::Slot slot; unsigned priority; };
inline constexpr Asset assets[] = {
    {"T_Common_Title_1_Bg", skin::Banner, 100},
    {"T_SidePopup_TitleBg", skin::Banner, 90},
    {"T_Common_TabStyle1_Bg", skin::Tab, 100},
    {"T_Common_TabStyle1_Select", skin::SelectedTab, 100},
    {"T_Common_TabStyle1_Hover", skin::HoverTab, 100},
    {"T_Setting_Slot_Title_Line", skin::Section, 100},
    {"T_Setting_Slot_Bg_Normal", skin::Row, 100},
    {"T_Setting_Slot_Bg_Hover", skin::HoverRow, 100},
    {"T_Setting_Slot_Combox_Icon_Arrow", skin::Arrow, 100},
    {"T_Common_Tab_Bg_PC", skin::Rail, 100},
    {"T_Common_Tab_Img_Selected_PC", skin::Halo, 100},
    {"bg_common_popup_titleline", skin::Section, 90},
    {"T_Common_BtnBg_Secondary_Dark", skin::Action, 100},
    {"T_Common_BtnBg_Primary_Dark", skin::Action, 90},
    {"T_Common_BtnBg_Secondary_LightHover", skin::HoverAction, 100},
    {"T_Common_Checkbox_UnChecked", skin::Check, 100},
    {"T_Common_CheckBoxBg_Multi", skin::Check, 90},
    {"T_Common_Checkbox_Checked", skin::Checked, 100},
    {"T_Common_Horizontal_Slider_Bg", skin::Track, 100},
    {"T_Common_Slider_Bg", skin::Track, 90},
};

// Payload estimates from the cooked UI package sizes after removing the
// padded package/object names and the shared texture header. Several sprites
// have identical footprints, so size is only a prefilter for unlabeled UI.
inline skin::Slot Candidate(uint32_t w, uint32_t h, uint32_t bytes) {
    if (w == h && (bytes == 2704 || bytes == 4624)) return skin::Check;
    if (w < h * 2 || w > h * 32) return skin::Count;
    switch (bytes) {
        case 30720: return skin::Banner;
        case 57408: return skin::Tab;
        case 38144: case 18512: return skin::Section;
        case 11520: return skin::Action;
        case 480: return skin::Track;
        default: return skin::Count;
    }
}

// Sample rows across the frame. UI plates have quiet centers for text and
// edges or end caps. Reject photographic content, flat fills and unrelated
// icons. For block compression, compare blocks without decoding arbitrary art.
inline bool FrameShape(const skin::Image& image, skin::Slot slot) {
    using F = reshade::api::format;
    const bool packed = reshade::api::format_is_block_compressed(image.format);
    const auto step = packed ? 4u : 1u;
    const auto w = image.width / step, h = image.height / step;
    if (w < 6 || !h || image.pixels.size() != size_t(image.pitch) * h) return false;
    const auto unit = image.pitch / w;
    if (unit < 4 || unit > 16) return false;
    const auto at = [&](uint32_t x, uint32_t y) { return image.pixels.data() + image.pitch * y + x * unit; };
    const auto similar = [&](const uint8_t* a, const uint8_t* b) {
        if (packed) return std::memcmp(a, b, unit) == 0;
        if (a[3] < 12 && b[3] < 12) return true;
        for (int c = 0; c < 4; ++c) if (std::abs(int(a[c]) - b[c]) > 18) return false;
        return true;
    };
    unsigned samples = 0, quiet = 0, edges = 0, visible = 0, bright = 0;
    for (uint32_t y = 0; y < h; y += std::max(1u, h / 20)) {
        const auto* middle = at(w / 2, y);
        for (uint32_t x = w / 3; x < w - w / 3; x += std::max(1u, w / 24)) {
            ++samples;
            const auto* pixel = at(x, y);
            quiet += similar(middle, pixel);
            edges += !similar(at(0, y), pixel) || !similar(at(x, 0), pixel);
            if (!packed && pixel[3] >= 32) {
                ++visible;
                bright += pixel[0] + pixel[1] + pixel[2] > 3 * 145;
            }
        }
    }
    if (!samples || quiet * 4 < samples * 3 || edges * 16 < samples) return false;
    if (slot == skin::Check) {
        // A hollow box needs a transparent center and a frame on all four sides.
        if (packed || at(w/2,h/2)[3] > 24) return false;
        for (unsigned side = 0; side < 4; ++side) {
            bool found = false;
            for (uint32_t j = 0; j < w/3; ++j) {
                const auto k = side % 2 ? w - j - 1 : j;
                found |= (side < 2 ? at(w/2, k) : at(k, h/2))[3] > 80;
            }
            if (!found) return false;
        }
        return true;
    }
    if (packed) return image.format != F::bc1_unorm && slot != skin::Track;
    if (!visible || bright * 2 > visible) return false;
    return slot == skin::Section || visible * 4 > samples;
}

inline skin::Match Identify(std::string_view label, const skin::Image& image) {
    // D3D12 labels may contain the Unreal package path or just the leaf name.
    if (!label.empty()) {
        const auto slash = label.find_last_of("/\\");
        if (slash != label.npos) label.remove_prefix(slash + 1);
        if (const auto end = label.find_first_of(".' ("); end != label.npos) label = label.substr(0, end);
        for (const auto& a : assets)
            if (label.size() == std::char_traits<char>::length(a.name) &&
                _strnicmp(label.data(), a.name, label.size()) == 0) return {a.slot, a.priority};
        if (label != "Texture2D" && label != "Texture" && label != "Unnamed") return {};
    }
    const auto bytes = reshade::api::format_slice_pitch(image.format, image.pitch, image.height);
    const auto slot = Candidate(image.width, image.height, bytes);
    if (slot == skin::Count || (!image.pixels.empty() && !FrameShape(image, slot))) return {};
    return {slot, 1};
}
} // namespace silverpalace::artwork
