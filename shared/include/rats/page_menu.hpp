// SPDX-License-Identifier: MIT
#pragma once
#include <rats/overlay.hpp>
#include <rats/system_page.hpp>

namespace rats::ui {
struct GamePage {
    Page tab;
    // Render matching content and report whether any was displayed.
    bool (*draw)(reshade::api::effect_runtime*, const char* search);
};

class PageMenu {
public:
    template<std::size_t N>
    void Draw(reshade::api::effect_runtime* runtime, const std::array<GamePage, N>& additional,
              const SystemExtensions& extra = {}) {
        const auto tr = [&](const char* text) { return extra.translate ? extra.translate(text) : text; };
        Page tabs[N + 1] = {{tr("System & About"), 0xA6B1C2, false, skin::Glyph::Compass}};
        for (std::size_t i = 0; i < N; ++i) tabs[i + 1] = additional[i].tab;

        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase);
        Frame frame;
        Navigation(active_, search_, tabs, tr(N ? "Search all settings..." : "Search this page..."), tr("Clear search"));
        bool found = (active_ == 0 || search_[0]) && SystemPage(runtime, search_, extra);
        for (std::size_t i = 0; i < N; ++i) {
            if (active_ != static_cast<int>(i + 1) && !search_[0]) continue;
            ImGui::PushID(static_cast<int>(i + 1));
            const int colors = PushPageTint(tabs[i + 1]);
            found |= additional[i].draw(runtime, search_);
            ImGui::PopStyleColor(colors);
            ImGui::PopID();
        }
        if (!found) ImGui::TextDisabled("%s", tr("No matching information"));
        ImGui::PopFont();
    }

private:
    int active_ = 0;
    char search_[128] = {};
};
} // namespace rats::ui
