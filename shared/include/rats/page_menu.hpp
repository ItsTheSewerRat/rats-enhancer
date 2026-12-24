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
    int ActivePage() const { return active_; }

    template<std::size_t N>
    void Draw(reshade::api::effect_runtime* runtime, const std::array<GamePage, N>& additional,
              const SystemExtensions& extra = {},
              ImGuiID (*navigate)(int&,char*,size_t,const Page*,size_t) = nullptr) {
        const auto tr = [&](const char* text) { return extra.translate ? extra.translate(text) : text; };
        Page tabs[N + 1] = {{tr("System & About"), 0xA6B1C2, false, skin::Glyph::Compass}};
        for (std::size_t i = 0; i < N; ++i) tabs[i + 1] = additional[i].tab;

        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase);
        Frame frame;
        // The themed page can supply an independent scrolling region below its navigation.
        ImGuiID body = 0;
        if (navigate && skin::current) body = navigate(active_,search_,sizeof(search_),tabs,N+1);
        else Navigation(active_, search_, tabs, tr(N ? "Search all settings..." : "Search this page..."), tr("Clear search"));
        if (body && !ImGui::BeginChild(body,{},0,ImGuiWindowFlags_NoBackground)) {
            ImGui::EndChild();
            ImGui::PopFont();
            return;
        }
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
        if (body) ImGui::EndChild();
        ImGui::PopFont();
    }

private:
    int active_ = 0;
    char search_[128] = {};
};
} // namespace rats::ui
