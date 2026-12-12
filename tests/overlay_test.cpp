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
    const rats::ui::Page pages[] = {{"System & About", 0xa6b1c2}, {"Graphics", 0x77b99a}};
    int page = 1;
    char search[64] = {};
    for (int pass = 0; pass < 3; ++pass) {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({pass == 1 ? 155.f : 640.f, 400.f});
        ImGui::Begin("Overlay test");
        const auto before = ImGui::GetStyle().FramePadding;
        {
            rats::ui::Frame frame;
            if (pass == 2) std::strcpy(search, "graphics");
            assert(!rats::ui::Navigation(page, search, pages));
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
            rats::ui::About();
        }
        assert(page == 1 && ImGui::GetStyle().FramePadding.x == before.x &&
               ImGui::GetStyle().FramePadding.y == before.y);
        ImGui::End();
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount > 0);
    }
    ImGui::DestroyContext();
}
