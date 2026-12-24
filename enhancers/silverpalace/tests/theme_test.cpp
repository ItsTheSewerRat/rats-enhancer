// SPDX-License-Identifier: MIT
#include <imgui.h>
#include "../menu/navigation.hpp"
#include "../menu/overlay_sync.hpp"
#include "../menu/photos.hpp"
#include <rats/skin_dock.hpp>
#include <rats/overlay_exports.inl>
#include <cassert>
#include <thread>
#include <rats/ini.hpp>
namespace rats::config {
Ini settings;
auto EnhancerKeys(const char* section, std::string_view prefix) { return settings.Keys(section,prefix); }
template<class... Args> void Set(Args&&... args) { settings.Set(std::forward<Args>(args)...); }
template<class... Args> bool Get(Args&&... args) { return settings.Get(std::forward<Args>(args)...); }
}
namespace silverpalace::appearance {
namespace skin = rats::ui::skin;
constexpr const char* kConfigSection = "test";
#include "../menu/assignments.inl"
#include "../menu/assets.inl"
}


namespace skin = rats::ui::skin;
namespace theme = silverpalace::theme_ui;
using theme::Panel;

int main() {
    {
        using namespace reshade::api;
        struct Runtime {
            unsigned buffers = 6, signals = 0, waits = 0, releases = 0;
            uint64_t completed = 0, waited = 0;
            bool timeout = false, fail_signal = false;
            Runtime* get_device() { return this; }
            Runtime* get_command_queue() { return this; }
            unsigned get_back_buffer_count() { return buffers; }
            device_api get_api() { return device_api::d3d12; }
            bool create_fence(uint64_t, fence_flags, fence* out) { out->handle = 1; return true; }
            void destroy_fence(fence f) { assert(f.handle == 1); ++releases; }
            uint64_t get_completed_fence_value(fence) { return completed; }
            bool wait(fence, uint64_t value, uint64_t ns) {
                assert(value > completed && ns > 0 && ns <= 50'000'000);
                ++waits;
                waited = value;
                if (!timeout) completed = value;
                return !timeout;
            }
            bool signal(fence f, uint64_t) { assert(f.handle == 1); ++signals; return !fail_signal; }
        } rt;
        silverpalace::OverlaySync sync;
        const auto draw = [&](bool open) {
            sync.BeforeUpload(&rt,open);
            sync.AfterDraw(&rt);
        };
        for (int i = 0; i < 10; ++i) draw(false);
        assert(!rt.signals && !rt.waits);
        for (int i = 0; i < 4; ++i) draw(true);
        assert(rt.signals == 4 && !rt.waits);
        std::thread([&] { draw(true); }).join();
        assert(rt.waits == 1 && rt.waited == 11);
        rt.completed = 13;
        draw(false);
        draw(false);
        assert(rt.waits == 1);
        draw(false);
        draw(false);
        assert(rt.waits == 3 && rt.waited == 15 && rt.signals == 5);
        for (int i = 0; i < 10; ++i) draw(false);
        assert(rt.waits == 3 && rt.signals == 5);
        sync.Reset(&rt);
        assert(rt.releases == 1);
        rt = {};
        rt.timeout = true;
        for (int i = 0; i < 10; ++i) draw(true);
        assert(rt.waits == 1 && rt.waited == 1);
        rt.completed = 4;
        rt.timeout = false;
        draw(true);
        assert(rt.waits == 2 && rt.waited == 7);
        rt.fail_signal = true;
        draw(true);
        draw(true);
        assert(rt.signals == 12);
        sync.Reset(&rt);
        rt = {};
        rt.buffers = 3;
        for (int i = 0; i < 10; ++i) draw(true);
        sync.Reset(&rt);
        assert(!rt.signals && !rt.waits && !rt.releases);
    }
    namespace panel = silverpalace::appearance;
    constexpr auto name = rats::addon::name;
    rats::config::Set("test",("Appearance.Header"+panel::TabSuffix(name)).c_str(),3);
    panel::LoadArtwork();
    assert(panel::PageArtwork(name,0).header == 3);
    const auto initial = panel::PageArtwork("Home",-1);
    assert(initial.header == 0 && initial.background == 0);
    assert(std::string_view(silverpalace::artwork::headers[initial.header].id) == "munin_hugin");
    for (int saved : {8,9,10,11}) {
        panel::Assignment test;
        rats::config::Set("test","Appearance.Header.Legacy",saved);
        test.Load(".Legacy");
        assert(test.value.header == (saved == 8 ? 0 : saved-1));
        if (saved == 8) continue;
        test.Set(true,0);
        test.Set(true,saved-1);
        int stored = -1;
        assert(rats::config::Get("test","Appearance.Header.Legacy",stored) && stored == saved);
    }
    panel::tabs.front().art.Set(true,2);
    panel::menus[0].Set(false,5);
    panel::menus[1].Set(true,0);
    panel::defaults.Set(false,6);
    panel::LoadArtwork();
    assert(panel::PageArtwork(name,0).background == 5 && panel::PageArtwork(name,0).header == 3);
    assert(panel::PageArtwork(name,1).background == 6 && panel::PageArtwork(name,1).header == 0);
    assert(panel::PageArtwork("Home",-1).header == 2 && panel::PageArtwork("Home",-1).background == 6);
    panel::menus[0].Set(false,-1);
    panel::enhancer.Set(false,0);
    panel::LoadArtwork();
    assert(panel::PageArtwork(name,0).background == 0);

    // Both kinds of Home can have their own override. Unopened ReShade
    // tabs only exist as hashed settings when an entire group is reset.
    using Reset = panel::ResetScope;
    const auto unopened = panel::TabSuffix("Statistics");
    const auto configure = [&] {
        panel::defaults.Set(true,4);
        panel::defaults.Set(false,6);
        panel::enhancer.Set(true,3);
        panel::enhancer.Set(false,0);
        for (auto& menu : panel::menus) {
            menu.Set(true,0);
            menu.Set(false,5);
        }
        panel::tabs.front().art.Set(true,2);
        panel::tabs.front().art.Set(false,7);
        rats::config::Set("test",("Appearance.Header"+unopened).c_str(),8);
        rats::config::Set("test",("Appearance.Background"+unopened).c_str(),8);
    };
    const auto check = [](panel::Artwork art, int header, int background) {
        assert(art.header == header && art.background == background);
    };
    rats::config::Set("test","Appearance.Enabled",1);
    rats::config::Set("test","Appearance.Header.Other",9);
    configure();
    panel::ResetArtwork(Reset::Selected,panel::menus[0]);
    check(panel::PageArtwork(name,0),3,0);
    check(panel::PageArtwork(name,1),0,5);
    check(panel::PageArtwork("Home",-1),2,7);
    panel::ResetArtwork(Reset::Selected,panel::enhancer);
    check(panel::PageArtwork(name,0),4,6);
    check(panel::PageArtwork(name,1),0,5);
    configure();
    panel::ResetArtwork(Reset::Enhancer,panel::menus[1]);
    for (int i = 0; i < int(panel::menus.size()); ++i) check(panel::PageArtwork(name,i),4,6);
    check(panel::PageArtwork("Home",-1),2,7);
    int saved = 0;
    assert(rats::config::Get("test",("Appearance.Header"+unopened).c_str(),saved) && saved == 8);
    configure();
    panel::ResetArtwork(Reset::ReShade,panel::tabs.front().art);
    check(panel::PageArtwork(name,-1),3,0);
    check(panel::PageArtwork(name,0),0,5);
    check(panel::PageArtwork("Home",-1),4,6);
    check(panel::PageArtwork("Statistics",-1),4,6);
    configure();
    panel::ResetArtwork(Reset::All,panel::defaults);
    panel::LoadArtwork();
    check(panel::defaults.value,silverpalace::artwork::default_header,0);
    check(panel::enhancer.value,-1,-1);
    for (const auto& menu : panel::menus) check(menu.value,-1,-1);
    for (const auto& tab : panel::tabs) check(tab.art.value,-1,-1);
    assert(rats::config::Get("test","Appearance.Enabled",saved) && saved == 1);
    assert(rats::config::Get("test","Appearance.Header.Other",saved) && saved == 9);

    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1440,1080};
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    io.Fonts->SetTexID(1);
    using G = skin::Glyph;
    constexpr rats::ui::Page pages[] = {
        {"System & About",0,false,G::Compass}, {"UI",0,false,G::Eye}, {"Camera",0,false,G::Camera},
        {"Dialogue",0,false,G::Dialogue}, {"Sound",0,false,G::Sound}, {"CVars",0,false,G::Sliders}
    };
    auto style = theme::palette;
    silverpalace::artwork::Illustrate(style,2);
    style.letters = 3;
    for (auto& face : style.faces) face.advance.fill(18);
    // Only the texture coordinates may change. The plate, image bounds,
    // fade, title, and borders must be identical across all choices.
    for (float width : {220.f,400.f,900.f,1300.f}) {
        std::vector<ImDrawVert> reference;
        for (bool composite : {false,true}) for (int i = 0; i < int(std::size(silverpalace::artwork::headers)); ++i) {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos({0,0});
            ImGui::SetNextWindowSize({width,320});
            ImGui::Begin("Headers",nullptr,ImGuiWindowFlags_NoDecoration);
            silverpalace::artwork::Illustrate(style,2,i,composite);
            {
                skin::Scope scope(&style);
                auto* list = ImGui::GetWindowDrawList();
                const int start = list->VtxBuffer.Size;
                assert(theme::Header(rats::addon::version,nullptr));
                const auto* vertices = list->VtxBuffer.Data+start;
                const size_t count = list->VtxBuffer.Size-start;
                if (std::string_view(silverpalace::artwork::headers[i].id) == "tinsley") {
                    // The last texel is inset by half a pixel. Even a narrow
                    // header must include that edge so her face stays visible.
                    assert(std::any_of(vertices,vertices+count,[&](const ImDrawVert& vertex) {
                        return vertex.uv.x == style.panorama.end.x;
                    }));
                }
                if (reference.empty()) reference.assign(vertices,vertices+count);
                assert(count && count==reference.size());
                for (size_t j=0;j<count;++j) {
                    const auto& expected = reference[j];
                    assert(vertices[j].pos.x == expected.pos.x);
                    assert(vertices[j].pos.y == expected.pos.y);
                    assert(vertices[j].col == expected.col);
                }
            }
            ImGui::End();
            ImGui::Render();
        }
    }
    silverpalace::artwork::Illustrate(style,2);
    // Exercise the same Home and photo controls used by the game. Keep the
    // clipboard local to the test and never write settings or screenshots.
    namespace photos = silverpalace::photos;
    static std::string copied;
    auto& clipboard = ImGui::GetPlatformIO().Platform_SetClipboardTextFn;
    const auto previous_clipboard = clipboard;
    clipboard = [](ImGuiContext*, const char* text) { copied = text; };
    int outputs = photos::SDR;
    ImVec2 sdr{}, hdr{}, resolution{};
    const auto details = [&](float width) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({width,1050});
        ImGui::Begin("Details",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        {
            skin::Scope scope(&style);
            const float em = ImGui::GetFontSize();
            const auto start = ImGui::GetCursorScreenPos();
            const float span = ImGui::GetContentRegionAvail().x;
            resolution = {start.x+em,start.y+em};
            const auto* draw = ImGui::GetWindowDrawList();
            const int before = draw->CmdBuffer.Size-1;
            theme::Overview({"Direct3D 12","NVIDIA GeForce RTX 5080","NVIDIA 621.47","32.0.16.2147",
                             "2560 x 1440","R10G10B10A2_UNORM","6","HDR10 (PQ / BT.2020)","6.9"},"Ready");
            // Runtime information keeps the icon ornaments but no painted landscape.
            for (int i = before; i < draw->CmdBuffer.Size; ++i) {
                const auto texture = draw->CmdBuffer[i].GetTexID();
                for (size_t j = silverpalace::scenery::City; j < style.layers.size(); ++j)
                    assert(!style.layers[j] || texture != style.layers[j].texture);
            }
            theme::Credits("Silver Palace Enhancer by ItsTheSewerRat");
            theme::Notice("Account risk",rats::ui::risk_text);
            assert(ImGui::GetItemRectMax().x <= start.x+span+1);
            theme::FeatureBand(theme::illustrations::Replies,"Dialogue choices","Auto waits for you to choose a reply.");
            const auto p = ImGui::GetCursorScreenPos();
            outputs = theme::PhotoFormats(outputs);
            if (width >= 900 && style.letters) {
                assert(ImGui::GetItemRectMin().y == p.y);
                sdr = {p.x+span/6,p.y+em};
                hdr = {p.x+span/2,p.y+em};
            } else assert(ImGui::GetItemRectMin().y > p.y);
            assert(ImGui::GetItemRectMax().x <= p.x+span+1);
            theme::PhotoExposure({{203,1000},1,true});
            bool setting = true;
            skin::SettingCheckbox("Preserve the original portrait and device settings when changing the display mode",&setting);
            if (width < 300) assert(ImGui::GetItemRectSize().y > ImGui::GetFrameHeight());
            rats::ui::StatusText("Waiting for characters and camera materials to finish loading.");
            assert(ImGui::GetItemRectMax().x <= p.x+span+1);
            if (width < 300) assert(ImGui::GetItemRectSize().y > 2*em);
        }
        ImGui::End();
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount < 25000);
    };
    details(940);
    const auto select = [&](ImVec2 pos) {
        io.AddMousePosEvent(pos.x,pos.y);
        io.AddMouseButtonEvent(0,true);
        details(940);
        io.AddMouseButtonEvent(0,false);
        details(940);
    };
    select(resolution);
    assert(copied == "2560 x 1440");
    select(sdr);
    assert(outputs == photos::SDR);
    select(hdr);
    assert(outputs == (photos::SDR|photos::HDR));
    select(sdr);
    assert(outputs == photos::HDR);
    select(hdr);
    assert(outputs == photos::HDR);
    details(230);
    const auto lettering = style.letters;
    style.letters = 0;
    details(940);
    details(230);
    style.letters = lettering;
    clipboard = previous_clipboard;
    io.AddMousePosEvent(-1,-1);

    int page = 0, selected = 5, angle = 80, background = 0;
    char search[128]{};
    bool toggle = false, filters = false;
    ImVec2 close{};
    namespace widgets = rats::ui::widgets;
    widgets::MenuState hud;
    std::vector<widgets::MenuRow> rows{
        {"group","Group defaults",0,{},widgets::AutoHide,true},
        {"button","Quest button",0,{},widgets::AutoHide,false,false},
        {"markers","Quest and objective markers",0,{.mode=2}},
        {"log","Quest log",0,{.mode=1}}
    };
    ImVec2 ui{}, appearance{}, option{}, thumbnail{}, dynamic{}, presets{};
    ImVec2 backgrounds[5]{}, activities[4]{}, alf{}, tinsley{};
    int activity = 0;
    const auto frame = [&](float width = 900, float height = 900) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({width,height});
        ImGui::Begin("Theme",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        const auto padding = ImGui::GetStyle().FramePadding;
        {
            skin::Scope scope(&style);
            rats::ui::Frame window(nullptr);
            const auto nav = ImGui::GetColorU32(ImGuiCol_NavCursor);
            const auto bar = ImGui::GetCursorScreenPos();
            ui = {bar.x+ImGui::GetContentRegionAvail().x*.25f,bar.y+18};
            const auto body = theme::Navigate(page,search,sizeof(search),pages,std::size(pages));
            assert(nav == ImGui::GetColorU32(ImGuiCol_NavCursor));
            if (!page && width >= 900) {
                // Home ends at the full-width search field.
                assert(ImGui::GetItemRectSize().x > width*.9f);
                assert(ImGui::GetItemRectSize().y <= ImGui::GetFrameHeight()+1);
            }
            if (page == 1 && !*search) {
                const auto p = ImGui::GetItemRectMin();
                appearance = {p.x+16,p.y+10};
            }
            if (page == 2 && !*search)
                dynamic = {bar.x+ImGui::GetContentRegionAvail().x*.5f,ImGui::GetItemRectMin().y+10};
            if (page == 5 && !*search)
                presets = {bar.x+ImGui::GetContentRegionAvail().x*.625f,ImGui::GetItemRectMin().y+10};
            if (!body || ImGui::BeginChild(body,{},0,ImGuiWindowFlags_NoBackground)) {
                skin::SeparatorText("Settings");
                skin::SettingCheckbox("Use Silver Palace Theme",&toggle);
                const auto p = ImGui::GetItemRectMin();
                option = {p.x+16,p.y+8};
                if (theme::visible == Panel::Hud) {
                    const auto begin = ImGui::GetCursorScreenPos();
                    widgets::DrawMenu(&hud,{"Quest Log"},&rows,[](int,bool){},[](int){},nullptr,nullptr,theme::HudElement);
                    const auto step = ImGui::GetFrameHeightWithSpacing();
                    option = {begin.x+24,begin.y+step*4.5f};
                }
                if (theme::visible == Panel::Appearance) {
                    const auto start = ImGui::GetCursorScreenPos();
                    const float span = ImGui::GetContentRegionAvail().x;
                    for (int i = 0; i < 5; ++i) backgrounds[i] = {start.x+span*(i+.5f)/5,start.y+12};
                    background = theme::BackgroundGallery(background);
                    assert(ImGui::GetItemRectMin().y == start.y);
                    assert(ImGui::GetItemRectMax().x <= start.x+span+1);
                    assert(ImGui::GetItemRectMax().x > start.x+span-6);
                    const auto origin = ImGui::GetCursorScreenPos();
                    thumbnail = {origin.x+16,origin.y+16};
                    selected = theme::HeaderGallery(selected);
                    const auto last = ImGui::GetItemRectMin();
                    alf = {last.x-20,last.y+16};
                    tinsley = {last.x+16,last.y+16};
                }
                if (page == 3) theme::FeatureBand(theme::illustrations::Lines,"Spoken lines","Auto advances.");
                if (theme::visible == Panel::Dynamic) {
                    constexpr const char* labels[]{"Walking","Jogging","Running","Combat"};
                    for (int i = 0; i < 4; ++i) {
                        if (i) ImGui::SameLine();
                        if (theme::Activity(labels[i],"Third person",140,activity == i)) activity = i;
                        const auto start = ImGui::GetItemRectMin();
                        activities[i] = {start.x+30,start.y+12};
                        assert(ImGui::GetItemRectSize().y < 4*ImGui::GetFontSize());
                    }
                }
                // A long CVar or widget list must not submit offscreen decoration.
                ImGui::Dummy({1,2200});
                const int before = ImGui::GetWindowDrawList()->VtxBuffer.Size;
                for (int i = 0; i < 128; ++i) {
                    ImGui::PushID(i);
                    theme::HudElement(rows[1],false,"Game default");
                    skin::SeparatorText("Closed");
                    skin::SettingCheckbox("Show",&toggle);
                    skin::SliderInt("##value",&angle,60,120);
                    if (skin::BeginCombo("##mode","Default")) ImGui::EndCombo();
                    ImGui::PopID();
                }
                assert(ImGui::GetWindowDrawList()->VtxBuffer.Size == before);
            }
            if (body) ImGui::EndChild();
            if (filters) {
                if (!ImGui::IsPopupOpen("Audio filters")) ImGui::OpenPopup("Audio filters");
                ImGui::SetNextWindowSize({410,220});
                const auto border = ImGui::GetStyle().WindowBorderSize;
                const auto title = ImGui::GetColorU32(ImGuiCol_TitleBgActive);
                if (skin::BeginPopupModal("Audio filters",&filters,ImGuiWindowFlags_NoSavedSettings)) {
                    const auto p = ImGui::GetWindowPos();
                    const auto h = ImGui::GetFrameHeight();
                    close = {p.x+ImGui::GetWindowWidth()-h*.5f,p.y+h*.5f};
                    ImGui::TextUnformatted("Character combat");
                    ImGui::EndPopup();
                }
                assert(ImGui::GetStyle().WindowBorderSize == border);
                assert(ImGui::GetColorU32(ImGuiCol_TitleBgActive) == title);
            }
        }
        assert(!skin::current && ImGui::GetStyle().FramePadding.y == padding.y);
        ImGui::End();
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount < 25000);
        for (const auto* list : ImGui::GetDrawData()->CmdLists) {
            for (const auto& cmd : list->CmdBuffer) {
                assert(cmd.IdxOffset+cmd.ElemCount <= unsigned(list->IdxBuffer.Size));
                for (unsigned i = 0; i < cmd.ElemCount; ++i) {
                    const auto vertex = cmd.VtxOffset+list->IdxBuffer[cmd.IdxOffset+i];
                    assert(vertex < unsigned(list->VtxBuffer.Size));
                    const auto p = list->VtxBuffer[vertex].pos;
                    assert(std::isfinite(p.x) && std::isfinite(p.y));
                }
            }
        }
    };
    const auto click = [&](ImVec2 pos) {
        io.AddMousePosEvent(pos.x,pos.y);
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame();
        frame();
    };
    frame();
    click(ui);
    assert(page == 1 && theme::visible == Panel::Hud);
    assert(hud.selection == "group");
    click(option);
    assert(hud.selection == "markers");
    frame(280,900);
    assert(hud.selection == "markers");
    frame();
    click(appearance);
    assert(page == 1 && theme::visible == Panel::Appearance);
    // The same ReShade window can be presented by different threads. Run
    // complete frames serially, never entering ImGui from two threads at once.
    std::thread([&] {
        frame();
        assert(page == 1 && theme::visible == Panel::Appearance);
    }).join();
    frame();
    assert(theme::visible == Panel::Appearance);
    click(option);
    assert(toggle);
    // Even an empty cache has five stable slots. Choosing one in advance
    // must not change the header or require a second click once it loads.
    click(backgrounds[1]);
    assert(background == 5 && selected == 5);
    io.AddMousePosEvent(0,0);
    frame();
    const int before_preview = ImGui::GetDrawData()->CmdListsCount;
    io.AddMousePosEvent(tinsley.x,tinsley.y);
    for (int i = 0; i < 45; ++i) frame();
    assert(ImGui::GetDrawData()->CmdListsCount > before_preview);
    assert(selected == 5 && background == 5);
    click(tinsley);
    assert(selected == 10 && background == 5);
    click({tinsley.x,thumbnail.y});
    assert(selected == 9 && background == 5);
    click(alf);
    assert(selected == 8 && background == 5);
    click(thumbnail);
    assert(selected == 0 && background == 5);
    click(backgrounds[0]);
    assert(background == 0 && selected == 0);
    namespace scene = silverpalace::scenery;
    std::array<skin::Sprite,scene::Count> layers{};
    for (unsigned i = 0; i < scene::Count; ++i) {
        const auto& source = scene::sources[i];
        layers[i] = {100+i,{0,0},{1,1},float(source.width)/source.height};
    }
    // Only the active wallpaper and requested categories create views.
    // A named export must work without ever opening the gallery.
    static std::array<skin::Sprite,scene::Count> lazy{};
    static unsigned uploads = 0;
    style.layers = lazy;
    style.named_sprite = theme::NamedSprite;
    style.load_layer = [](reshade::api::effect_runtime*,size_t i) {
        ++uploads;
        return lazy[i] = {200+i,{0,0},{1,1},16.f/9};
    };
    assert(theme::Backdrop(style,0).texture == 200+scene::Sky && uploads == 1);
    assert(theme::Backdrop(style,0) && uploads == 1);
    assert(theme::Backdrop(style,6).texture == 200+scene::Tower && uploads == 2);
    assert(theme::NamedSprite(style,"category_effects").texture == 200+scene::Tower && uploads == 2);
    assert(theme::NamedSprite(style,"category_hud").texture == 200+scene::City && uploads == 3);
    assert(!lazy[scene::Alley] && !lazy[scene::Rooftops]);
    style.load_layer = nullptr;
    // The first loading screen to arrive need not be the first in the catalog.
    layers[scene::City] = {};
    style.layers = layers;
    assert(theme::Backdrop(style,5).texture == layers[scene::Sky].texture);
    frame();
    bool sky = false, tower = false;
    ImVec2 tower_card{};
    const auto* data = ImGui::GetDrawData();
    for (auto* list : data->CmdLists) {
        for (const auto& cmd : list->CmdBuffer) {
            if (!cmd.ElemCount) continue;
            sky |= cmd.GetTexID() == 100+scene::Sky;
            if (cmd.GetTexID() == 100+scene::Tower) {
                tower = true;
                const auto p = list->VtxBuffer[cmd.VtxOffset+list->IdxBuffer[cmd.IdxOffset]].pos;
                tower_card = {p.x+10,p.y+10};
            }
        }
    }
    assert(sky && tower);
    click(tower_card);
    assert(background == 6);
    layers[scene::City] = {100+scene::City,{0,0},{1,1},16.f/9};
    for (size_t i = 0; i < layers.size(); ++i)
        assert(theme::NamedSprite(style,scene::sources[i].name).texture == layers[i].texture);
    for (const auto& header : silverpalace::artwork::headers)
        if (header.portrait.x) assert(theme::NamedSprite(style,std::string("portrait_")+header.id));
    for (const auto* key : {"ornament_dial","ornament_star","tab_glow","font_atlas"})
        assert(theme::NamedSprite(style,key));
    assert(!theme::NamedSprite(style,"missing"));
    // Exercise browser clicks against the same dispatcher as the exported API.
    namespace api = rats::overlay::detail;
    static std::string selected_asset;
    clipboard = [](ImGuiContext*, const char* text) { copied = text; };
    float icon_step = 0;
    const auto assets_frame = [&](int group) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({700,800});
        ImGui::Begin("Browser",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        {
            skin::Scope scope(&style);
            const auto assets = skin::ThemeAssets(style);
            for (const auto& h : silverpalace::artwork::headers) {
                assert(api::ResolveTexture(assets,&style,h.id));
                if (h.portrait.x) assert(api::ResolveTexture(assets,&style,std::string("portrait_")+h.id));
            }
            for (const auto& category : theme::illustrations::categories)
                assert(api::ResolveTexture(assets,&style,category.id));
            for (const auto& source : scene::sources) assert(api::ResolveTexture(assets,&style,source.name));
            for (const auto* key : {"ornament_dial","ornament_star","tab_glow","font_atlas","wordmark","trim","panorama"})
                assert(api::ResolveTexture(assets,&style,key));
            assert(!api::ResolveTexture(assets,&style,"missing"));
            assert(!api::Paint("missing",{8,8},{32,32}));
            icon_step = 6.f*ImGui::GetFontSize()+ImGui::GetStyle().ItemSpacing.y;
            panel::AssetGroup(style,group,&selected_asset);
        }
        ImGui::End();
        ImGui::Render();
    };
    for (int group = 0; group < 5; ++group) assets_frame(group);
    const auto copy_asset = [&](int group, float x, float y, const char* id) {
        io.AddMousePosEvent(x,y);
        assets_frame(group);
        io.AddMouseButtonEvent(0,true);
        assets_frame(group);
        io.AddMouseButtonEvent(0,false);
        assets_frame(group);
        assert(copied == id && selected_asset == id);
    };
    copy_asset(0,100,80,theme::sky_id);
    for (size_t i = 0; i < std::size(theme::icons); ++i)
        copy_asset(4,110.f+230.f*(i%3),60.f+(i/3)*icon_step,theme::icons[i].id);
    copy_asset(4,110.f,50.f+3*icon_step,theme::rail_id);
    clipboard = previous_clipboard;
    details(940);
    // Category art uses one layout even before the scenery is cached. Each
    // crop must stay inside its own texture and keep its aspect ratio.
    namespace art = theme::illustrations;
    for (float width : {260.f,510.f,1100.f}) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({width,940});
        ImGui::Begin("Categories",nullptr,ImGuiWindowFlags_NoDecoration);
        {
            skin::Scope scope(&style);
            float height = 0;
            auto* list = ImGui::GetWindowDrawList();
            for (const auto& category : art::categories) {
                const auto& item = category.art;
                if (item.scene != scene::Sky)
                    assert(theme::NamedSprite(style,category.id).texture == layers[item.scene].texture);
                ImGui::SetCursorPos({8,8});
                const int start = list->CmdBuffer.Size-1;
                const float room = ImGui::GetContentRegionAvail().x;
                theme::FeatureBand(item,"Title","Description");
                if (!height) height = ImGui::GetItemRectSize().y;
                assert(height == ImGui::GetItemRectSize().y && ImGui::GetItemRectSize().x <= room+1);
                bool illustrated = false;
                for (int i = start; i < list->CmdBuffer.Size; ++i) {
                    const auto& cmd = list->CmdBuffer[i];
                    if (cmd.ElemCount < 6 || cmd.GetTexID() != 100+item.scene) continue;
                    illustrated = true;
                    if (item.scene == scene::Sky) continue; // Layered sky has its own layout.
                    const auto& a = list->VtxBuffer[cmd.VtxOffset+list->IdxBuffer[cmd.IdxOffset]];
                    const auto& b = list->VtxBuffer[cmd.VtxOffset+list->IdxBuffer[cmd.IdxOffset+2]];
                    assert(a.uv.x >= 0 && a.uv.y >= 0 && b.uv.x <= 1 && b.uv.y <= 1);
                    const float aspect = (b.uv.x-a.uv.x)*layers[item.scene].aspect/(b.uv.y-a.uv.y);
                    assert(std::abs(aspect-(b.pos.x-a.pos.x)/(b.pos.y-a.pos.y)) < .001f);
                }
                assert(illustrated);
            }
            const auto city = layers[scene::City];
            layers[scene::City] = {};
            theme::FeatureBand(art::Lines,"Title","Description");
            assert(std::abs(height-ImGui::GetItemRectSize().y) < .001f);
            layers[scene::City] = city;
        }
        ImGui::End();
        ImGui::Render();
    }
    frame(280,900);
    frame();
    for (int i = 4; i >= 0; --i) {
        click(backgrounds[i]);
        assert(background == (i ? i+4 : 0));
    }
    page = 2;
    frame();
    assert(theme::visible == Panel::View);
    click(dynamic);
    assert(theme::visible == Panel::Dynamic);
    std::thread([&] {
        frame();
        assert(theme::visible == Panel::Dynamic);
        page = 1;
        frame();
        assert(theme::visible == Panel::Appearance);
        page = 2;
    }).join();
    frame();
    assert(theme::visible == Panel::Dynamic);
    for (int i = 3; i >= 0; --i) {
        click(activities[i]);
        assert(activity == i && background == 0 && selected == 0);
    }
    const auto panorama = style.panorama;
    style.panorama = {};
    frame();
    click(activities[2]);
    assert(activity == 2);
    style.panorama = panorama;
    search[0] = 'a';
    frame();
    assert(theme::Showing(Panel::Dynamic) && theme::Showing(Panel::Fonts));
    search[0] = 0;
    page = 1;
    frame();
    assert(theme::visible == Panel::Appearance);
    page = 5;
    frame();
    assert(theme::visible == Panel::Saved);
    click(presets);
    for (int i = 0; i < 8; ++i) {
        std::thread([&] {
            frame();
            assert(theme::visible == Panel::Presets);
        }).join();
        frame();
        assert(theme::visible == Panel::Presets);
    }
    for (auto& sprite : style.sprites) sprite = {4,{0,0},{1,1},2.f};
    for (float width : {260.f,425.f,820.f,1280.f}) {
        for (page = 0; page < int(std::size(pages)); ++page) frame(width,530);
    }
    page = 4;
    filters = true;
    frame();
    frame();
    click(close);
    assert(!filters);

    // ReShade pages use the same display lettering as the Enhancer, and
    // must not persist any of the overlay colors in the host's settings.
    skin::HostPanels host;
    for (const char* name : {"Settings###settings","RenoDX","Statistics###statistics"}) {
        ImGui::NewFrame();
        host.Finish(true);
        const auto flags = ImGuiWindowFlags_NoFocusOnAppearing;
        assert(host.IsPage(name,nullptr,flags));
        ImGui::SetNextWindowSize({820,525});
        const auto before = ImGui::GetStyle();
        assert(theme::BeginFramed(ImGui::Begin,name,nullptr,flags,style.panel_opacity));
        const auto* info = host.Start(style,name);
        assert(info && info->reserved_header);
        bool lettering = false;
        for (const auto& command : ImGui::GetWindowDrawList()->CmdBuffer)
            lettering |= command.ElemCount > 0 && command.GetTexID() == style.letters;
        assert(lettering);
        host.BeforeEnd();
        ImGui::End();
        host.Finish(false);
        assert(!host.IsPage(name,nullptr,flags));
        assert(std::memcmp(before.Colors,ImGui::GetStyle().Colors,sizeof(before.Colors)) == 0);
        ImGui::Render();
    }
    style.layers = {};
    style.sprites = {};
    style.panorama = {};
    style.wordmark = {};
    style.letters = 0;
    for (page = 0; page < int(std::size(pages)); ++page) frame(320,270);
    ImGui::DestroyContext();
}
