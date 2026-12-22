#include <imgui.h>
#include <imgui_internal.h>
#include <rats/overlay.hpp>
#include <rats/skin_dock.hpp>
#include <rats/overlay_exports.inl>
#include <rats/ui_visibility.hpp>
#include <rats/widget_menu.hpp>
#include <rats/windowed.hpp>
#include <cassert>
#include <cstring>

int main() {
    {
        using namespace rats::windowed;
        const Size desktop{3440,1440};
        const auto modes = Options(desktop, {desktop, {3840,1080}, {2560,1600}, {-1,1080}, {1920,1080}, desktop});
        assert(modes.front() == desktop);
        for (Size size : {desktop, Size{2560,1440}, Size{2560,1080}, Size{1920,1440}, Size{1920,1080}})
            assert(std::count(modes.begin(), modes.end(), size) == 1);
        for (size_t i = 1; i < modes.size(); ++i) {
            const auto a = modes[i - 1], b = modes[i];
            assert(b.Fits(desktop));
            assert(a.width > b.width || (a.width == b.width && a.height > b.height));
        }
        assert(Options({}, {desktop}).empty());
        const auto wide = Options({7680,4320}, {});
        for (Size size : {Size{5120,2160}, Size{5120,1440}, Size{7680,2160}, Size{7680,4320}})
            assert(std::count(wide.begin(), wide.end(), size) == 1);
    }
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.DisplaySize = {1024, 600};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.Fonts->SetTexID(1);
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
    namespace skin = rats::ui::skin;
    for (bool enabled : {true, false}) {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({540, 440});
        ImGui::Begin("Overlay skin");
        const auto before = ImGui::GetStyle();
        {
            skin::Skin theme{{}, {.7f,.5f,.2f,1}, {1,.9f,.6f,1}, {.1f,.1f,.1f,1}};
            for (int i = 0; i < skin::Count; ++i) theme.sprites[i].texture = 100 + i;
            const skin::Scope scoped(enabled ? &theme : nullptr);
            rats::ui::Frame frame("1.0.7");
            search[0] = 0;
            assert(!rats::ui::Navigation(page, search, pages));
            skin::SeparatorText("Section");
            bool checked = true;
            int amount = 25;
            assert(!skin::Checkbox("Toggle", &checked));
            bool off = false;
            assert(!skin::Checkbox("Disabled toggle", &off));
            for (auto slot : {skin::HoverTab, skin::HoverAction})
                skin::Button(slot == skin::HoverTab ? "Tab" : "Action", {100, 25}, slot);
            ImGui::SetNextItemWidth(213);
            assert(!skin::SliderInt("##amount", &amount, 0, 100));
            assert(ImGui::GetItemRectSize().x == 213 && checked && amount == 25);
            assert(!skin::Button("Reset", {100, 25}));
            assert(ImGui::GetItemRectSize().x == 100);
            {
                const skin::Scope nested(nullptr);
                assert(!skin::current);
            }
            assert(skin::current == (enabled ? &theme : nullptr));
        }
        assert(!skin::current);
        assert(std::memcmp(before.Colors, ImGui::GetStyle().Colors, sizeof(before.Colors)) == 0);
        ImGui::End();
        ImGui::Render();
        bool seen[skin::Count]{};
        for (auto* list : ImGui::GetDrawData()->CmdLists)
            for (const auto& cmd : list->CmdBuffer) {
                const auto id = cmd.GetTexID();
                if (id >= 100 && id < 100 + skin::Count) seen[id - 100] = true;
            }
        for (int i = 0; i <= skin::Checked; ++i) assert(seen[i] == enabled);
        assert(seen[skin::Wallpaper] == enabled);
    }
    // Both sprites belong to the same runtime view. Keep the application
    // icon and the regular title when the illustration cannot be shown.
    for (const int width : {140, 510, 990}) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({float(width),500});
        ImGui::Begin("Illustrated overlay");
        const auto before = ImGui::GetStyle();
        {
            skin::Skin theme{{}, {.7f,.5f,.2f,1}, {1,.9f,.6f,1}, {.1f,.1f,.1f,1}};
            theme.sprites[skin::Emblem].texture = 200;
            theme.panorama = {201, {.15f,0}, {1,.7f}, 5.7f};
            theme.trim = {202, {0,.7f}, {.32f,1}, 5.2f};
            theme.backdrop = {203, {0,0}, {1,1}, 1.8f};
            theme.caption = "E N H A N C E R";
            theme.sprites[skin::Rail].texture = 204;
            theme.sprites[skin::Halo].texture = 205;
            theme.sprites[skin::Row].texture = 206;
            theme.sprites[skin::Arrow].texture = 207;
            skin::Scope scoped(&theme);
            assert(!skin::IllustratedHeader("v1.0.0"));
            theme.wordmark = {201, {.02f,.10f}, {.14f,.22f}, 4.9f};
            rats::ui::Frame frame(nullptr);
            const rats::ui::Page illustrated[] = {
                {"System",0,false,skin::Glyph::Compass}, {"UI",0,false,skin::Glyph::Eye},
                {"Camera",0,false,skin::Glyph::Camera}, {"Dialogue",0,false,skin::Glyph::Dialogue},
                {"Sound",0,false,skin::Glyph::Sound}, {"CVars",0,false,skin::Glyph::Sliders}};
            assert(!rats::ui::Navigation(page,search,illustrated));
            skin::SeparatorText("Section");
            bool checked = true;
            assert(!skin::SettingCheckbox("Example", &checked) && checked);
            const char* choices[]{"Default", "Walking", "Combat"};
            int choice = 1;
            const auto start = ImGui::GetCursorScreenPos();
            const float available = ImGui::GetContentRegionAvail().x;
            skin::SettingLabel("HUD group");
            const auto label_end = ImGui::GetItemRectMax();
            if (width != 140) assert(ImGui::GetItemRectMin().x >= start.x + .5f * ImGui::GetFontSize());
            assert(!skin::Combo("##example", &choice, choices, IM_ARRAYSIZE(choices)) && choice == 1);
            assert(ImGui::GetItemRectMax().x <= start.x + available);
            if (width == 140) assert(ImGui::GetItemRectMin().y > start.y);
            else assert(ImGui::GetItemRectMin().x >= label_end.x + ImGui::GetStyle().ItemSpacing.x - 1.f
                && ImGui::GetItemRectMin().y == start.y);
            // The custom lettering path uses a dummy for layout. Its origin
            // needs the same inset as the native-font HUD group above.
            theme.letters = 208;
            theme.faces[0].advance.fill(20);
            const auto left = ImGui::GetCursorScreenPos().x;
            skin::SettingLabel("Preset");
            if (width != 140) assert(ImGui::GetItemRectMin().x >= left + .5f * ImGui::GetFontSize());
            assert(!skin::SliderInt("##preset", &choice, 0, 3));
            assert(ImGui::GetItemRectMax().x <= left + available);
            theme.letters = 0;
            assert(!skin::CollapsingHeader("Artwork settings"));
            float value = .5f;
            assert(!skin::SliderFloat("##level",&value,0,1));
            assert(!skin::SliderFloat("##fixed",&value,.5f,.5f));
            const float rowWidth = ImGui::GetContentRegionAvail().x * .5f;
            for (auto name : {"r.ViewDistanceScale", "r.Lumen.ScreenProbeGather.Temporal.MaxFramesAccumulated",
                              "Resolution \xe2\x80\x94 \xe6\x8e\xa2\xe9\x92\x88 Resolution"}) {
                ImGui::AlignTextToFramePadding();
                skin::FittedRowLabel(name, rowWidth);
                assert(ImGui::GetItemRectSize().x <= rowWidth);
                assert(ImGui::GetItemRectSize().y <= ImGui::GetFrameHeight());
            }
            // Clipped CVars still occupy layout space without submitting themed graphics.
            ImGui::Dummy({1, 600});
            const float top = ImGui::GetCursorScreenPos().y;
            const int vertices = ImGui::GetWindowDrawList()->VtxBuffer.Size;
            ImGui::SetNextItemWidth(120);
            assert(!skin::BeginCombo("##offscreen", "High"));
            assert(ImGui::GetCursorScreenPos().y > top);
            float preview = .5f;
            for (const auto& entry : rats::overlay::detail::drawings) {
                ImGui::PushID(entry.name);
                entry.Paint(ImGui::GetCursorScreenPos(),{120,24});
                entry.Draw(entry.example,120,&preview,0,1);
                ImGui::PopID();
            }
            assert(ImGui::GetWindowDrawList()->VtxBuffer.Size == vertices);
        }
        assert(!skin::current && ImGui::GetStyle().FrameBorderSize == before.FrameBorderSize);
        assert(std::memcmp(before.Colors, ImGui::GetStyle().Colors, sizeof(before.Colors)) == 0);
        ImGui::End();
        ImGui::Render();
        bool icon = false, art = false, backdrop = false, rail = false, ring = false, row = false, arrow = false;
        for (auto* list : ImGui::GetDrawData()->CmdLists)
            for (const auto& cmd : list->CmdBuffer) {
                icon |= cmd.GetTexID() == 200;
                art |= cmd.GetTexID() == 201;
                backdrop |= cmd.GetTexID() == 203;
                rail |= cmd.GetTexID() == 204;
                ring |= cmd.GetTexID() == 205;
                row |= cmd.GetTexID() == 206;
                arrow |= cmd.GetTexID() == 207;
            }
        assert(art == (width > 140) && icon != art && backdrop);
        assert(rail && ring);
        assert(row && arrow);
    }

    // Reproduce ReShade's dock before and after the add-on overlay callback.
    ImGui::StyleColorsDark();
    skin::Skin palette{{}, {.7f,.5f,.2f,1}, {1,.9f,.6f,1}, {.04f,.05f,.12f,1}};
    skin::HostPanels panels;
    assert(skin::HostPanels::IsDock("##DockNode_01"));
    assert(!skin::HostPanels::IsDock("Viewport"));
    for (int pass = 0; pass < 4; ++pass) {
        ImGui::NewFrame();
        const auto root = ImGui::GetID("ViewportDockspace");
        if (!pass) {
            ImGui::DockBuilderAddNode(root, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(root, io.DisplaySize);
            ImGui::DockBuilderDockWindow("Home###home", root);
            ImGui::DockBuilderDockWindow("Enhancer", root);
            ImGui::DockBuilderFinish(root);
        }
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("Viewport", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking);
        ImGui::DockSpace(root, {0,0}, ImGuiDockNodeFlags_PassthruCentralNode);
        ImGui::End();
        for (auto label : {"Home###home", "Enhancer"}) {
            ImGui::Begin(label);
            ImGui::TextUnformatted("Window contents");
            ImGui::End();
        }
        const auto before = ImGui::GetStyle();
        auto* window = ImGui::DockBuilderGetNode(root)->HostWindow;
        auto* host = window->DrawList;
        assert(skin::HostPanels::IsDock(window->Name));
        const auto has = [&](ImVec4 color) {
            const auto ink = ImGui::GetColorU32(color);
            for (const auto& v : host->VtxBuffer) if (v.col == ink) return true;
            return false;
        };
        assert(!has(palette.panel) && !has(palette.accent));
        if (pass == 2) {
            ImGui::Begin(window->Name);
            panels.Start(palette,window->Name);
            panels.BeforeEnd();
            ImGui::End();
            assert(has(palette.panel) && has(palette.accent));
            assert(has(before.Colors[ImGuiCol_WindowBg]));
            assert(std::memcmp(before.Colors, ImGui::GetStyle().Colors, sizeof(before.Colors)) == 0);
        }
        ImGui::Render();
    }
    palette.panorama = {201, {0,0}, {1,1}, 5.7f};
    palette.wordmark = {202, {0,0}, {1,1}, 4.9f};
    // ReShade's standard checkmark is distinct from its hovered button.
    ImGui::GetStyle().Colors[ImGuiCol_CheckMark] = {.392157f,.588235f,.941176f,.80f};
    for (bool enabled : {false,true,true,false}) {
        ImGui::NewFrame();
        const auto before = ImGui::GetStyle();
        const auto flags = ImGuiWindowFlags_NoFocusOnAppearing;
        panels.Finish(enabled);
        assert(panels.IsPage("RenoDX",nullptr,flags) == enabled);
        assert(panels.IsPage("Settings###settings",nullptr,flags) == enabled);
        assert(!panels.IsPage("OSD",nullptr,flags));
        assert(panels.IsPage("Enhancer",nullptr,flags) == enabled);
        assert(!panels.IsPage("Popup",nullptr,flags | ImGuiWindowFlags_NoInputs));
        ImGui::SetNextWindowSize({540,410});
        ImGui::Begin("RenoDX",nullptr,flags);
        const auto top = ImGui::GetCursorPosY();
        if (enabled) panels.Start(palette,"RenoDX");
        const auto below = ImGui::GetCursorPosY();
        assert((below > top) == enabled);
        assert(!panels.IsPage("Nested",nullptr,flags));
        assert(panels.IsTooltip("##Tooltip_00") == enabled);
        assert(!panels.IsTooltip("##Tooltip_DragDrop_00"));
        if (enabled) {
            const auto tip_flags = ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoDecoration |
                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
            panels.BeginTooltip(palette,ImGui::Begin,"##Tooltip_00",nullptr,tip_flags);
            ImGui::TextUnformatted("A tooltip that should wrap over multiple lines rather than filling the available screen width with one long line of text.");
            assert(ImGui::GetItemRectSize().y > ImGui::GetTextLineHeight());
            panels.BeforeEnd();
            ImGui::End();
        }
        auto* list = ImGui::GetWindowDrawList();
        const int offset = list->VtxBuffer.Size;
        list->AddRectFilled({10,10},{20,20},ImGui::GetColorU32(ImGuiCol_CheckMark));
        list->AddRectFilled({25,25},{30,30},IM_COL32(34,12,56,255));
        ImGui::BeginChild("Settings");
        ImGui::TextUnformatted("Nested controls");
        panels.BeforeEnd();
        ImGui::EndChild();
        panels.BeforeEnd();
        assert(list->VtxBuffer[offset].col == (enabled ? ImGui::GetColorU32(palette.accent) : ImGui::GetColorU32(ImGuiCol_CheckMark)));
        assert(list->VtxBuffer[offset+4].col == IM_COL32(34,12,56,255));
        ImGui::End();
        ImGui::Begin("RenoDX",nullptr,flags);
        const float previous = ImGui::GetCursorPosY();
        if (enabled) panels.Start(palette,"RenoDX");
        assert(ImGui::GetCursorPosY() == previous);
        panels.BeforeEnd();
        ImGui::End();
        assert(std::memcmp(before.Colors, ImGui::GetStyle().Colors, sizeof(before.Colors)) == 0);
        ImGui::Render();
    }
    // A consumer owns only the parts it requests, for one callback.
    assert(!rats::overlay::UseAssets(nullptr));
    assert(!rats::overlay::RatsTextureV1(nullptr, "wordmark", nullptr));
    assert(!rats::overlay::RatsColorV1(nullptr, "accent"));
    assert(!rats::overlay::RatsOverrideV1(nullptr, rats::overlay::All));
    assert(rats::overlay::RatsDrawV1(nullptr,"button","Apply",120,nullptr,0,1) == -1);
    assert(!rats::overlay::RatsPushColorsV1(nullptr));
    assert(!rats::overlay::RatsPaintV1(nullptr,"row",0,0,100,20));
    assert(rats::overlay::RatsComboV1(nullptr,"##combo",100,nullptr,nullptr,0) == -1);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0,0});
    ImGui::SetNextWindowSize({540,410});
    ImGui::Begin("Widget previews");
    {
        skin::Scope scope(&palette);
        const auto style = ImGui::GetStyle();
        const auto colors = skin::PushPanelColors(palette);
        assert(colors > 0);
        int selected = 1;
        const char* choices[]{"Low","High"};
        assert(rats::overlay::detail::Combo("##example",100,&selected,choices,1) == -1);
        assert(rats::overlay::detail::Combo("##example",100,&selected,choices,2) == 0 && selected == 1);
        ImGui::PopStyleColor(colors);
        float level = .65f;
        bool input_drawn = false;
        // Paint icons in a visible preview area even when their controls scroll out of view.
        const auto preview = ImGui::GetCursorScreenPos();
        ImGui::Dummy({150,24});
        for (const auto& entry : rats::overlay::detail::drawings) {
            ImGui::PushID(entry.name);
            const auto p = ImGui::GetCursorScreenPos();
            const auto last = ImGui::GetItemID();
            const auto first = ImGui::GetWindowDrawList()->VtxBuffer.Size;
            entry.Paint(preview,{150,24});
            if (std::strcmp(entry.name,"input") == 0) {
                const auto& vertices = ImGui::GetWindowDrawList()->VtxBuffer;
                input_drawn = vertices.Size > first;
                for (int i = first; i < vertices.Size; ++i) {
                    const auto pos = vertices[i].pos;
                    assert(pos.x >= preview.x+63 && pos.x <= preview.x+87 && pos.y >= preview.y && pos.y <= preview.y+24);
                }
            }
            assert(ImGui::GetCursorScreenPos().x == p.x && ImGui::GetCursorScreenPos().y == p.y);
            assert(ImGui::GetItemID() == last);
            assert(entry.Draw(entry.example,150,&level,0,1) == 0);
            ImGui::PopID();
            assert(std::memcmp(style.Colors,ImGui::GetStyle().Colors,sizeof(style.Colors)) == 0);
        }
        assert(input_drawn && level == .65f);
    }
    ImGui::End();
    ImGui::Render();
    for (auto mode : {rats::overlay::All, rats::overlay::Controls, rats::overlay::None}) {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({540,410});
        ImGui::Begin("Asset client");
        auto* list = ImGui::GetWindowDrawList();
        const int base = list->VtxBuffer.Size;
        const auto top = ImGui::GetCursorScreenPos().y;
        auto* page = panels.Start(palette,"Asset client");
        const auto* assets = page->Take(mode);
        const auto browser = rats::ui::skin::ThemeAssets(palette);
        for (const auto& entry : rats::overlay::detail::textures) {
            assert((browser.*entry.sprite).texture == (assets->*entry.sprite).texture);
            for (const auto& other : rats::overlay::detail::textures)
                if (&entry != &other) assert(entry.sprite != other.sprite && std::strcmp(entry.name,other.name));
        }
        assert(assets->wordmark.texture == 202 && assets->panorama.texture == 201);
        assert(assets->panorama.aspect == 5.7f && !assets->arrow);
        assert((ImGui::GetCursorScreenPos().y == top) == (mode == rats::overlay::All));
        assert(panels.IsTooltip("##Tooltip_00") == (mode != rats::overlay::All));
        const int offset = list->VtxBuffer.Size;
        const auto color = ImGui::GetColorU32(ImGuiCol_CheckMark);
        list->AddRectFilled({10,10},{20,20},color);
        ImGui::Dummy({20,20});
        panels.BeforeEnd();
        assert(list->VtxBuffer[offset].col == (mode == rats::overlay::None ? ImGui::GetColorU32(palette.accent) : color));
        if (mode == rats::overlay::All)
            for (int i=base; i<offset; ++i) assert(!list->VtxBuffer[i].col);
        ImGui::End();
        ImGui::Render();
    }
    // Verify that adding a scrollbar changes only the clip edge and usable
    // width. Artwork positions and crop coordinates must be identical.
    palette.backdrop = {203, {0,0}, {1,1}, 1.8f};
    palette.panel_opacity = .90f;
    palette.framed = true;
    std::array<ImDrawVert,12> baseline{};
    float original_width = 0;
    for (int pass = 0; pass < 3; ++pass) {
        const bool scrolling = pass != 0;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({40,20});
        ImGui::SetNextWindowSize({688,480});
        ImGui::Begin("Panel geometry",nullptr,scrolling ? ImGuiWindowFlags_AlwaysVerticalScrollbar : 0);
        const auto available = ImGui::GetContentRegionAvail().x;
        if (scrolling) assert(available < original_width);
        else original_width = available;
        {
            skin::Scope scope(&palette);
            skin::DrawPanel();
            assert(skin::IllustratedHeader("v1.0"));
        }
        auto* list = ImGui::GetWindowDrawList();
        int images = 0;
        for (const auto& cmd : list->CmdBuffer) {
            if (cmd.GetTexID() < 201 || cmd.GetTexID() > 203) continue;
            const unsigned id = unsigned(cmd.GetTexID())-201;
            if (id == 0) assert(cmd.ClipRect.z <= ImGui::GetCursorScreenPos().x + available);
            ++images;
            for (int j=0;j<4;++j) {
                const auto& v = list->VtxBuffer[list->IdxBuffer[cmd.IdxOffset]+j];
                auto& b = baseline[id*4+j];
                if (!scrolling) b = v;
                else assert(v.pos.x==b.pos.x && v.pos.y==b.pos.y && v.uv.x==b.uv.x && v.uv.y==b.uv.y);
            }
        }
        assert(images == 3 && !ImGui::GetCurrentWindow()->ScrollbarX);
        // The faded skyline sits on the bottom edge at its native aspect.
        const auto top = baseline[8].pos, bottom = baseline[10].pos;
        assert(baseline[0].uv.x == palette.panorama.begin.x && baseline[2].uv.x == palette.panorama.end.x);
        assert(baseline[0].uv.y == palette.panorama.begin.y && baseline[2].uv.y == palette.panorama.end.y);
        const auto a = baseline[0].pos, b = baseline[2].pos;
        assert(b.x == ImGui::GetCursorScreenPos().x + original_width);
        assert(std::abs((b.x-a.x)/(b.y-a.y)-palette.panorama.aspect) < .001f);
        assert(bottom.y == 500 && top.y > 20);
        assert(std::abs((bottom.x-top.x)/(bottom.y-top.y) - palette.backdrop.aspect) < .001f);
        // ImGui calculates scroll bounds from the previous frame's content.
        if (pass == 2) assert(ImGui::GetScrollMaxX()==0);
        ImGui::End();
        ImGui::Render();
    }
    rats::ui::StartupUpdate notice;
    const auto draw_notice = [&](const char* version) {
        ImGui::NewFrame();
        const bool hovered = notice.Draw(version);
        ImGui::Render();
        return hovered;
    };
    io.DeltaTime = .25f;
    io.MousePos = {-1,-1};
    assert(!draw_notice(nullptr) && !ImGui::FindWindowByName("##RatsUpdate"));
    for (int i = 0; i < 3; ++i) draw_notice("1.10.0");
    auto* popup = ImGui::FindWindowByName("##RatsUpdate");
    assert(popup && popup->Active && popup->Pos.x > 0 && popup->Pos.x + popup->Size.x <= io.DisplaySize.x);
    io.MousePos = {popup->Pos.x + popup->Size.x*.5f, popup->Pos.y + popup->Size.y*.5f};
    for (int i = 0; i < 90; ++i) assert(draw_notice("1.10.0"));
    assert(!notice.Finished());
    io.MousePos = {-1,-1};
    for (int i = 0; i < 90; ++i) draw_notice("1.10.0");
    assert(notice.Finished() && !popup->Active);
    {
        skin::Scope scope(&palette);
        notice = {};
        for (int i = 0; i < 3; ++i) draw_notice("1.10.0");
        assert(popup->Active && !popup->ScrollbarX && !popup->ScrollbarY);
        io.MousePos = {popup->Pos.x + popup->Size.x*.5f,
            popup->Pos.y + popup->Size.y - ImGui::GetStyle().WindowPadding.y - 14.f};
        assert(draw_notice("1.10.0"));
        io.MouseDown[0] = true;
        draw_notice("1.10.0");
        io.MouseDown[0] = false;
        draw_notice("1.10.0");
        assert(notice.Finished());
        draw_notice("1.10.0");
        assert(!popup->Active);
    }
    ImGui::DestroyContext();
}
