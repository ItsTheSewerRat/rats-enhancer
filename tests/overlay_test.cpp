#include <imgui.h>
#include <rats/overlay.hpp>
#include <rats/ui_visibility.hpp>
#include <rats/widget_menu.hpp>
#include <cassert>
#include <cstring>

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1024, 600};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    const rats::ui::Page pages[] = {{"System & About", 0xa6b1c2}, {"UI", 0x27b5ae, true}, {"CVars", 0xf5a524, true}};
    int page = 1;
    char search[64] = {};
    for (int pass = 0; pass < 3; ++pass) {
        if (pass == 2) ImGui::StyleColorsLight();
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({pass == 1 ? 155.f : 640.f, 400.f});
        ImGui::Begin("Overlay test");
        const auto before = ImGui::GetStyle();
        {
            rats::ui::Frame frame(pass ? "1.10.0" : nullptr);
            if (pass == 2) std::strcpy(search, "hotkey");
            assert(!rats::ui::Navigation(page, search, pages));
            const auto& tab = pages[pass == 1 ? 2 : 1];
            const auto button = rats::ui::TintColor(ImGuiCol_Button, tab.tint, tab.balance_fills);
            assert((pass == 1) ? button.x > button.y && button.y > button.z : button.y > button.x && button.z > button.x);
            const int colors = rats::ui::PushPageTint(tab);
            assert(ImGui::GetColorU32(ImGuiCol_Button) == ImGui::GetColorU32(button));
            for (auto color : {ImGuiCol_Text, ImGuiCol_TextDisabled, ImGuiCol_Separator, ImGuiCol_TableHeaderBg})
                assert(ImGui::GetColorU32(color) == ImGui::GetColorU32(before.Colors[color]));
            ImGui::SeparatorText("UI Visibility");
            rats::ui::VisibilityMenu controls;
            controls.draw_hotkey = [] { ImGui::Button("Bind", ImVec2(-1, 0)); };
            controls.reset = [] {};
            controls.draw_widgets = [] {
                namespace widgets = rats::ui::widgets;
                static widgets::MenuState state;
                widgets::Rule rule; rule.mode = 2;
                std::vector<widgets::MenuRow> rows{{"button", "A button with a notification", 0, rule,
                    widgets::Hover | widgets::Focus | widgets::Notification | widgets::Quest | widgets::AutoHide | widgets::Transparency, true, true, true}};
                widgets::DrawMenu(&state, {"Buttons"}, &rows, [](int, bool) {}, [](int) {});
            };
            rats::ui::DrawVisibilityMenu(controls);
            ImGui::PopStyleColor(colors);
            assert(std::memcmp(before.Colors, ImGui::GetStyle().Colors, sizeof(before.Colors)) == 0);
            rats::ui::About();
        }
        assert(page == 1 && ImGui::GetStyle().FramePadding.x == before.FramePadding.x &&
               ImGui::GetStyle().FramePadding.y == before.FramePadding.y);
        ImGui::End();
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount > 0);
    }
    ImGui::DestroyContext();
}
