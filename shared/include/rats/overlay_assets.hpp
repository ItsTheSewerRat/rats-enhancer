// SPDX-License-Identifier: MIT
#pragma once
#include <imgui.h>
#include <reshade_api.hpp>
#include <cstdint>

// Standalone consumer header. Include after your ImGui and ReShade SDK headers.
// The provider owns the textures. Never cache or release them.
namespace rats::overlay {
struct SpriteV1 {
    uint64_t texture;
    float u0, v0, u1, v1, aspect;
    explicit operator bool() const { return texture != 0; }
};

struct AssetsV1 {
    SpriteV1 emblem, wordmark, panorama, trim, backdrop;
    SpriteV1 tab, selected_tab, hover_tab, button, hover_button;
    SpriteV1 section, row, hover_row, checkbox, checked, slider_track;
    SpriteV1 rail, halo, arrow, banner;
    uint32_t accent, rim, panel; // ImGui packed colors
};

enum Override : uint32_t {
    None = 0, Controls = 1, Tooltips = 2, Header = 4, Background = 8,
    All = Controls | Tooltips | Header | Background
};

namespace detail {
inline constexpr struct TextureEntry {
    const char* name;
    SpriteV1 AssetsV1::*sprite;
} textures[] = {
    {"emblem",&AssetsV1::emblem}, {"wordmark",&AssetsV1::wordmark},
    {"panorama",&AssetsV1::panorama}, {"trim",&AssetsV1::trim},
    {"backdrop",&AssetsV1::backdrop}, {"tab",&AssetsV1::tab},
    {"selected_tab",&AssetsV1::selected_tab}, {"hover_tab",&AssetsV1::hover_tab},
    {"button",&AssetsV1::button}, {"hover_button",&AssetsV1::hover_button},
    {"section",&AssetsV1::section}, {"row",&AssetsV1::row},
    {"hover_row",&AssetsV1::hover_row}, {"checkbox",&AssetsV1::checkbox},
    {"checked",&AssetsV1::checked}, {"slider_track",&AssetsV1::slider_track},
    {"rail",&AssetsV1::rail}, {"halo",&AssetsV1::halo},
    {"arrow",&AssetsV1::arrow}, {"banner",&AssetsV1::banner}
};
// POD shared only while the host is drawing the current registered page.
// Incompatible revisions must use a new GUID.
struct __declspec(uuid("10d93026-398b-48ce-94af-e36512d4ad2a")) PageV1 {
    AssetsV1 assets;
    uint32_t overrides;
    float x, y;
    uint32_t reserved_header;

    const AssetsV1* Take(uint32_t parts) {
        if ((parts & Header) && !(overrides & Header) && reserved_header)
            ImGui::SetCursorScreenPos({x,y});
        overrides |= parts;
        return &assets;
    }
};
static_assert(sizeof(SpriteV1) == 32 && sizeof(PageV1) == 672);
} // namespace detail

// Call at the start of register_overlay's callback, before submitting items.
// Returns null without a provider. Requested parts belong to this page only.
inline const AssetsV1* UseAssets(reshade::api::effect_runtime* runtime,
                                 uint32_t parts = Controls | Tooltips) {
    auto* page = runtime ? runtime->get_private_data<detail::PageV1>() : nullptr;
    return page ? page->Take(parts) : nullptr;
}
} // namespace rats::overlay
