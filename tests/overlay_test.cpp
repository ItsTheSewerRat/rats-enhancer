#include <imgui.h>
#include <rats/overlay.hpp>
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
