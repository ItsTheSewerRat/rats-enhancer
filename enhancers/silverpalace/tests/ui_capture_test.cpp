// SPDX-License-Identifier: MIT
#include "../hdr/label_order.hpp"
#include "../hdr/photo_receiver.hpp"
#include "../engine.hpp"
#include "../cvars/console.hpp"
#include "../camera/third_person.hpp"
#include "../camera/fade.hpp"
#include "../ui/target.hpp"
#include "../ui/font_names.hpp"
#include "../ui/widgets/focus.hpp"
#include "../ui/widgets/events.hpp"
#include <cassert>
#include <iostream>

namespace capture = silverpalace::ui_capture;
struct Fixture {
    static constexpr uintptr_t base = 0x10000000;
    std::vector<unsigned char> data = std::vector<unsigned char>(0x100000);
    std::map<std::string, uint32_t> names;
    uintptr_t fields = base + 0x80000, kinds = base + 0x90000;
    uint32_t cursor = 0;
    bool case_names, compact;
    explicit Fixture(bool preserved = false, bool compact_fields = false) : case_names(preserved), compact(compact_fields) {
        Name("None"); Name("ByteProperty");
        Put(base + 0x100, capture::ObjectArray{base + 0x300, 0, 65536, 160, 1, 1});
        Put(base + 0x300, base + 0x20000);
        Put(base + 0x190, base + 0x2000);
        for (int32_t i = 0; i < 160; ++i) Object(i, "Unused" + std::to_string(i), 1, 0, 0x10);
        Object(0, "/Script/CoreUObject", 2, -1);
        Object(1, "Class", 1, 0); Object(2, "Package", 1, 0);
        Object(3, "/Script/UMG", 2, -1); Object(10, "/Script/SPGameFramework", 2, -1);
        for (const auto& [index, name] : std::map<int, std::string>{{4,"Widget"},{5,"UserWidget"},{6,"PanelWidget"},{7,"CanvasPanel"},{8,"PanelSlot"},{9,"WidgetTree"}})
            Object(index, name, 1, 3);
        Object(11, "SPGameUIManager", 1, 10); Object(14, "Object", 1, 0); Object(15, "Button", 1, 3);
        const uint32_t super = case_names ? 0x48 : 0x40;
        for (int i : {1,2,4,5,6,7,8,9,11,14,15}) {
            Put(Address(i) + super + 0x18, int32_t{0x380});
            if (i != 14) Put(Address(i) + super, Address(i == 5 || i == 6 || i == 15 ? 4 : i == 7 ? 6 : 14));
        }
        AddFields(4, {{"RenderOpacity","FloatProperty",0xf0,4},{"Visibility","EnumProperty",0xe9,1},{"Slot","ObjectProperty",0x38,8}});
        AddFields(5, {{"WidgetTree","ObjectProperty",0x288,8}});
        AddFields(6, {{"Slots","ArrayProperty",0x180,16}});
        AddFields(8, {{"Parent","ObjectProperty",0x40,8},{"Content","ObjectProperty",0x48,8}});
        AddFields(9, {{"RootWidget","ObjectProperty",0x40,8}});
        AddFields(11, {{"SPGameMainWidget","ObjectProperty",0x68,8}});
        Object(140, "/Engine/Transient", 14, -1);
        Object(144, "UIManager", 11, 140);
        Object(145, "WelcomeScreen", 5, 144);
        Object(146, "WidgetTree", 9, 145);
        Object(147, "RootCanvas", 7, 146);
        Object(148, "StartButton", 15, 146);
        Object(149, "CanvasSlot", 8, 147);
        Put(Address(144) + 0x68, Address(145));
        Put(Address(145) + 0x288, Address(146));
        Put(Address(146) + 0x40, Address(147));
        Put(Address(147) + 0x180, capture::Array{base + 0x29000, 1, 1});
        Put(base + 0x29000, Address(149));
        Put(Address(149) + 0x40, Address(147)); Put(Address(149) + 0x48, Address(148));
        Put(Address(148) + 0x38, Address(149));
        for (int i : {145,147,148}) { Put(Address(i) + 0xf0, i == 148 ? 0.5f : 1.f); Put(Address(i) + 0xe9, uint8_t{0}); }
        Put(base + 0x18c, cursor);
    }
    static uintptr_t Address(int index) { return base + 0x30000 + index * 0x400; }
    template<class T> void Put(uintptr_t address, const T& value) { std::memcpy(data.data() + address - base, &value, sizeof(value)); }
    uint32_t Name(const std::string& name) {
        if (names.contains(name)) return names.at(name);
        const uint32_t stride = case_names ? 4 : 2, text = case_names ? 6 : 2, id = cursor / stride;
        if (case_names) Put(base + 0x2000 + cursor, id);
        Put(base + 0x2000 + cursor + text - 2, static_cast<uint16_t>(name.size() << 6));
        std::memcpy(data.data() + 0x2000 + cursor + text, name.data(), name.size());
        cursor = (cursor + text + static_cast<uint32_t>(name.size()) + stride - 1) & ~(stride - 1);
        names[name] = id; return id;
    }
    void Object(int32_t index, const std::string& name, int type, int outer, uint32_t flags = 0) {
        const auto address = Address(index);
        Put(base + 0x20000 + index * sizeof(capture::Slot), capture::Slot{address, 0, 0, 1, 0});
        Put(address, base + 0x9000); Put(address + 8, flags); Put(address + 12, index); Put(address + 16, Address(type));
        Put(address + 24, Name(name));
        if (case_names) Put(address + 28, Name(name));
        Put(address + (case_names ? 40 : 32), outer < 0 ? uintptr_t{0} : Address(outer));
    }
    struct Field { std::string name, type; int32_t offset, size; uint64_t flags = 0; };
    void AddFields(int owner, const std::vector<Field>& list) {
        Put(Address(owner) + (case_names ? 0x58 : 0x50), fields);
        for (size_t i = 0; i < list.size(); ++i, fields += 0x80, kinds += 0x20) {
            const auto& field = list[i];
            Put(fields + 8, kinds); Put(kinds, Name(field.type)); if (case_names) Put(kinds + 4, Name(field.type));
            Put(fields + 0x10, Address(owner) | (compact ? uintptr_t{1} : uintptr_t{0}));
            if (!compact) Put(fields + 0x18, uint8_t{1});
            Put(fields + (compact ? 0x18 : 0x20), i + 1 == list.size() ? uintptr_t{0} : fields + 0x80);
            const auto name = Name(field.name);
            Put(fields + (compact ? 0x20 : 0x28), name);
            if (case_names) Put(fields + (compact ? 0x24 : 0x2c), name);
            Put(fields + (compact ? 0x30 : 0x38), int32_t{1});
            Put(fields + (compact ? 0x34 : 0x3c), field.size);
            Put(fields + (compact ? 0x38 : 0x40), field.flags);
            Put(fields + (compact ? 0x44 : 0x4c), field.offset);
        }
    }
};
Fixture* active = nullptr;
size_t read_count = 0;
bool Read(uintptr_t address, void* output, size_t count) {
    ++read_count;
    if (address < Fixture::base || address - Fixture::base > active->data.size() || count > active->data.size() - (address - Fixture::base)) return false;
    std::memcpy(output, active->data.data() + address - Fixture::base, count); return true;
}
std::pair<std::string, std::vector<std::string>> Run(Fixture* fixture) {
    active = fixture;
    const auto before = fixture->data;
    capture::Session session(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, fixture->data.size());
    for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
    assert(session.Done() && before == fixture->data);
    return {session.Status(), session.TakeLines()};
}
// Exercise reflected fields at deliberately shifted positions. The view must
// work with no dither function and only release handles returned by this owner.
void CheckFirstPerson(bool preserved) {
    Fixture f(preserved, preserved);
    active = &f;
    using Session = capture::Session;
    using View = silverpalace::camera::FirstPerson;
    const auto addr = Fixture::Address;
    const unsigned size_at = preserved ? 0x60 : 0x58;
    f.Object(20,"SPCameraGameSystem",1,10);
    f.Object(21,"ScriptStruct",1,0);
    f.Object(22,"Function",1,0);
    f.Object(23,"EnableStateEntryPointModify",22,20);
    f.Object(27,"GetZoomInfo",22,20);
    const auto tag_name = f.Name("Ground");
    f.Put(addr(27)+size_at,int32_t{16});
    f.Put(addr(27)+0xc0,uint32_t{0x420401});
    f.Put(addr(27)+0xc4,uint8_t{3});
    f.Put(addr(27)+0xc6,uint16_t{16});
    f.Put(addr(27)+0xc8,uint16_t{12});
    f.Put(addr(27)+0xf8,addr(67));
    f.AddFields(27, {{"ZoomTag","NameProperty",0,8,0x8000182},{"Default","FloatProperty",8,4,0x80},
        {"ReturnValue","FloatProperty",12,4,0x580}});
    f.Object(24,"StopStateEntryPointModify",22,20);
    f.Object(25,"SPCameraStateOverrideConfig",21,10);
    f.Object(26,"SPCameraBoneOverrideConfig",21,10);
    f.Object(154,"Camera",20,140);
    f.Object(40,"SPCameraProxyComponent",1,10);
    f.Object(41,"Proxy",40,140);
    f.Put(addr(20)+size_at,int32_t{512});
    f.AddFields(20, {{"CameraProxyHandleMap","MapProperty",128,80}});
    f.Put(addr(22)+size_at,int32_t{0x100});
    f.Put(addr(25)+size_at,int32_t{400});
    f.Put(addr(26)+size_at,int32_t{240});
    for (int i : {23,24}) {
        f.Put(addr(i)+size_at,int32_t{i == 23 ? 424 : 16});
        f.Put(addr(i)+0xc0,uint32_t{0x420401});
        f.Put(addr(i)+0xc4,static_cast<uint8_t>(i == 23 ? 5 : 2));
        f.Put(addr(i)+0xc6,static_cast<uint16_t>(i == 23 ? 424 : preserved ? 16 : 9));
        f.Put(addr(i)+0xc8,static_cast<uint16_t>(i == 23 ? 416 : 8));
        f.Put(addr(i)+0xf8,addr(i+40));
    }
    f.AddFields(23, {{"EPType","EnumProperty",0,1,0x8000182},{"Tag","EnumProperty",1,1,0x8000182},
        {"ModifyConfig","StructProperty",8,400,0x8000182},{"Priority","ByteProperty",408,1,0x80},
        {"ReturnValue","StructProperty",416,8,0x580}});
    f.AddFields(24, {{"ModifyID","StructProperty",0,8,0x8000182},{"ReturnValue","BoolProperty",8,1,0x580}});
    f.AddFields(25, {{"BoneOverrideConfig","StructProperty",8,240}});
    f.AddFields(26, {{"bSocketOffsetOverride","BoolProperty",0,1},{"SocketOffset","StructProperty",8,24},
        {"bTargetOffsetOverride","BoolProperty",32,1},{"TargetOffset","StructProperty",40,24},
        {"bActorOffsetOverride","BoolProperty",64,1},{"ActorOffset","StructProperty",72,24},
        {"bCameraFOVOverride","BoolProperty",96,1},{"CameraFOV","FloatProperty",100,4},
        {"bSpringArmLengthOverride","BoolProperty",104,1},{"SpringArmLength","FloatProperty",108,4},
        {"bPitchLimitOverride","BoolProperty",112,1},{"PitchLimit","StructProperty",120,16},
        {"bCollisionProbeSizeOverride","BoolProperty",136,1},{"bDitherProbeSizeOverride","BoolProperty",137,1},
        {"bEnableHorizontalLagOverride","BoolProperty",140,1},{"HorizontalLagSpeed","FloatProperty",144,4},
        {"HorizontalLagMaxDistance","FloatProperty",148,4},{"bEnableHorizontalLagDelayOverride","BoolProperty",152,1},
        {"HorizontalLagDelayTime","FloatProperty",156,4},{"bEnableVerticalLagOverride","BoolProperty",160,1},
        {"VerticalLagSpeed","FloatProperty",164,4},{"VerticalLagMaxDistance","FloatProperty",168,4},
        {"bEnableVerticalLagDelayOverride","BoolProperty",172,1},{"VerticalLagDelayTime","FloatProperty",176,4},
        {"bEnableRotLagOverride","BoolProperty",180,1},{"RotLagSpeed","FloatProperty",184,4},
        {"bEnableRotLagDelayOverride","BoolProperty",188,1},{"RotLagDelayTime","FloatProperty",192,4},
        {"bYawLimitOverride","BoolProperty",196,1},{"bIsRelativeYawLimit","BoolProperty",197,1},{"YawLimit","StructProperty",200,16}});
    f.Put(Fixture::base + 0x18c, f.cursor);
    const std::vector<capture::Range> roots{{Fixture::base + 0x100, 0x100}};
    Session ui(Read, roots, Fixture::base, f.data.size(), true);
    for (unsigned i = 0; i < 1000 && !ui.Done(); ++i) ui.Step();
    Session session(Read, roots, Fixture::base, f.data.size());
    session.BeginCameraBinding(preserved ? &ui : nullptr, true);
    assert(session.Done() == preserved);
    for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
    assert(session.ViewCurrent() && !session.CameraFunctionCurrent());
    silverpalace::engine::Bindings bindings;
    bindings.view_states = {3,4,1,2};
    bindings.view_tag = 30;
    bindings.high_priority_view_tag = 32;
    bindings.add_view = {addr(63)};
    View view;
    uint32_t flags = 0;
    assert(view.Prepare(session, bindings, &flags)); // Missing release registration.
    bindings.remove_view = {addr(64)};
    assert(!view.Prepare(session, bindings, &flags) && flags == 0xc0);
    using Third = silverpalace::camera::ThirdPerson;
    Third third;
    {
        Third::Activity activity;
        assert(activity.Select(100, true) == 0);
        activity.mode = 4;
        activity.sampled = 101;
        assert(activity.Select(102, true) == 4);
        assert(activity.Select(103, false) == 0 && activity.Current(103) == 0);
        assert(activity.Select(104, true) == 0 && activity.Current(104) == 0); // Last combat sample is still recent.
        activity.sampled = 105;
        assert(activity.Select(106, true) == 4);
        assert(activity.Select(107, false) == 0);
        activity.sampled = 108; // Cutscene observation alone.
        assert(activity.Fresh(109, false) && !activity.Fresh(109, true));
        assert(activity.Select(109, true) == 0);
        activity.mode = 2;
        activity.sampled = 110;
        assert(activity.Current(610) == 2 && activity.Current(611) == 0);
        assert(activity.Select(610, true) == 2 && activity.Select(611, true) == 0);
    }
    {
        Third::Settings base{.fov_enabled = true, .native_combat = true, .unlock_pitch = true, .fov = 80};
        Third::Route route;
        assert(route.Resolve(base, true) == base);
        route.mode = Third::Route::Native;
        const Third::Settings pitch_only{.unlock_pitch = true};
        assert(route.Resolve(base, true) == pitch_only);
        assert(route.Resolve(base, false) == pitch_only);
        route.mode = Third::Route::Custom;
        route.custom = base;
        route.custom.fov = 110;
        const auto result = route.Resolve(base, true);
        assert(result.fov == 110 && !result.native_combat && result.unlock_pitch);
        assert(base.fov == 80 && base.native_combat);
        assert(route.Resolve(base, false) == result); // Independent of the base third-person toggle.
        auto walking = route;
        walking.custom.fov = 70;
        walking.custom.length = {100, 160};
        walking.custom.distance = true;
        assert(walking.Resolve(base, false).fov == 70 && walking.Resolve(base, false).length.close == 100);
        assert(route.Resolve(base, false).fov == 110 && route.custom.length == base.length);
        walking.mode = Third::Route::Default;
        assert(walking.Resolve(base, false) == base.Gameplay(false));
        assert(walking.Resolve(base, true) == base);
        walking.mode = Third::Route::Custom;
        assert(walking.Resolve(base, true).fov == 70);
        walking.mode = Third::Route::Native;
        assert(walking.Resolve(base, true) == pitch_only);
        base.unlock_pitch = false;
        assert(walking.Resolve(base, true) == Third::Settings{});
        assert(walking.Resolve(base, false) == Third::Settings{});
    }
    assert(!third.ZoomSignature(session,bindings,flags));
    bindings.zoom_info = {addr(67)};
    assert(third.ZoomSignature(session,bindings,flags));
    silverpalace::camera::PlayerView names;
    assert(names.FindNames(session,true) && names.names[names.Ground] == tag_name);
    third.dispatch = reinterpret_cast<uintptr_t>(+[](uintptr_t camera, uintptr_t fn, void* parameters) {
        assert(camera == Fixture::Address(154) && fn == Fixture::Address(27));
        auto* p = static_cast<unsigned char*>(parameters);
        assert(capture::At<float>(p,8) == -1.f);
        const float input = capture::At<uint64_t>(p,0) == active->Name("Ground") ? .5f : 2.f;
        std::memcpy(p+12,&input,4);
    });
    assert(third.Zoom(session,tag_name) == .5f && !third.Zoom(session,tag_name+1));
    Third::Scroll slow, fast;
    using namespace std::chrono_literals;
    const auto start_time = Third::Scroll::Clock::time_point{};
    assert(slow.Sample(0.,start_time) == 0. && fast.Sample(0.,start_time) == 0.);
    const double first = fast.Sample(1.,start_time + 8ms);
    assert(first > .023 && first < .024);
    const double second = fast.Sample(1.,start_time + 16ms);
    assert(second > first && std::abs(second - slow.Sample(1.,start_time + 16ms)) < 1e-10);
    assert(fast.Sample(0.,start_time + 24ms) < second);
    assert(fast.Sample(.8,start_time + 500ms) == .8);
    for (int i = 1; i <= 25; ++i) fast.Sample(0.,start_time + 500ms + i * 8ms);
    assert(fast.position > .43 && fast.position < .45);
    for (int i = 26; i <= 420; ++i) fast.Sample(0.,start_time + 500ms + i * 8ms);
    assert(fast.position == 0.);
    Third::Settings cfg;
    auto unlocked = cfg;
    unlocked.unlock_pitch = true;
    auto custom = unlocked;
    custom.native_combat = custom.prevent_sprint = custom.fov_enabled = true;
    custom.distance = custom.framing = custom.tilt = true;
    custom.pitch = {8, 15};
    custom.side = {12, 24};
    assert(custom.Gameplay(true) == custom && custom.Gameplay(false) == unlocked);
    const Third::Route game_camera{.mode = Third::Route::Native, .custom = custom};
    unlocked = game_camera.Resolve(custom, true);
    assert(unlocked.Profile(true).unlock_pitch);
    custom.unlock_pitch = false;
    assert(!custom.Gameplay(false).Enabled());
    assert(unlocked.Enabled() && unlocked.UsesModifier() && !unlocked.NeedsZoom());
    assert(!unlocked.SameModifier(cfg, 0, 0) && !cfg.SameModifier(unlocked, 0, 0));
    assert(!third.Prepare(session, bindings, &flags, unlocked, 0));
    const auto* frame = third.parameters.data()+16;
    assert(third.state_count == 4 && frame[112] && !frame[96] && !frame[104] && !frame[0]);
    assert(capture::At<double>(frame,120) == -89.9 && capture::At<double>(frame,128) == 89.9);
    unlocked.native_combat = true;
    assert(!third.Prepare(session, bindings, &flags, unlocked, 0) && third.state_count == 2);
    Third::Range endpoints{300,400};
    endpoints.Reset(false,cfg.length,true);
    assert(endpoints == cfg.length);
    endpoints = {80,100};
    endpoints.Reset(true,cfg.length,true);
    assert(endpoints == cfg.length);
    endpoints = {80,400};
    endpoints.Reset(false,cfg.length,true);
    assert(endpoints.close == 80 && endpoints.distant == cfg.length.distant);
    endpoints = {10,-20};
    endpoints.Reset(true,cfg.height,false);
    assert(endpoints.close == 0 && endpoints.distant == -20);
    cfg.fov_enabled = true;
    cfg.fov = 98;
    assert(!third.Prepare(session,bindings,&flags,cfg,0));
    assert(!frame[112]);
    assert(frame[96] && capture::At<float>(frame,100)==98 && !frame[104] && !frame[0]);
    cfg.distance = cfg.framing = true;
    cfg.length = {150,450};
    cfg.side = {-20,40};
    cfg.height = {10,60};
    assert(!third.Prepare(session,bindings,&flags,cfg,.5));
    assert(frame[104] && capture::At<float>(frame,108)==300);
    assert(frame[0] && capture::At<double>(frame,16)==10 && capture::At<double>(frame,24)==35);
    for (int i : {32,64,112,136,137,140,160,180}) assert(!frame[i]);
    cfg.tilt = true;
    cfg.pitch = {30,0};
    const unsigned char pass[64] = {
        0x48,0x8b,0xf9, 0x49,0x8b,0xf0, 0x0f,0x28,0xf1,
        0x48,0x8b,0x87,0x20,0x01,0,0, 0x83,0xbf,0x28,0x01,0,0,0,
        0x4c,0x8b,0xc6, 0x0f,0x28,0xce, 0xff,0x50,0x30,0xcc};
    assert(Third::ModifierPass(pass,32,0x120));
    assert(!Third::ModifierPass(pass,32,0x130));
    assert(!Third::ModifierPass(pass,28,0x120));
    using Pitch = silverpalace::camera::PlayerView::PitchEdit;
    assert(Pitch::Adjust(15., 30.) == 45.);
    assert(Pitch::Adjust(15., -30.) == -15.);
    assert(Pitch::Adjust(350., -30.) == 320.);
    assert(Pitch::Adjust(80., 30.) < 90.);
    assert(Pitch::Adjust(-80., -30.) > -90.);
    assert(!third.Prepare(session,bindings,&flags,cfg,0));
    assert(capture::At<double>(frame,24)==10 && capture::At<float>(frame,108)==150);
    assert(!third.Prepare(session,bindings,&flags,cfg,1));
    assert(capture::At<float>(frame,108)==450 && capture::At<double>(frame,24)==60);
    auto moved = cfg;
    moved.pitch = {5, 15};
    moved.prevent_sprint = !cfg.prevent_sprint;
    assert(moved.SameModifier(cfg, .5, .5));
    assert(!moved.SameModifier(cfg, .6, .5));
    assert(!moved.SameModifier(cfg, .5, -1.)); // Retry a failed release.
    moved.native_combat = !cfg.native_combat;
    assert(!moved.SameModifier(cfg, .5, .5));
    cfg.length = {1280,-100};
    Third::Clamp(&cfg);
    assert(cfg.length.close == 1200 && cfg.length.distant == 1200 && !cfg.NeedsZoom());
    assert(!third.Prepare(session,bindings,&flags,cfg,1));
    assert(capture::At<double>(frame,16) == cfg.side.close);
    cfg.distance = false;
    assert(cfg.NeedsZoom());
    cfg.distance = true;
    cfg.framing = false;
    assert(cfg.UsesModifier() && !cfg.NeedsZoom());
    assert(!third.Prepare(session,bindings,&flags,cfg,0) && frame[104] && capture::At<float>(frame,108)==1200);
    static std::set<uint64_t> owned;
    third.dispatch = reinterpret_cast<uintptr_t>(+[](uintptr_t camera, uintptr_t fn, void* parameters) {
        auto* p = static_cast<unsigned char*>(parameters);
        assert(camera == Fixture::Address(154));
        if (fn == Fixture::Address(23)) {
            const uint64_t id = 1000ull + p[0];
            assert(owned.insert(id).second);
            std::memcpy(p+416,&id,sizeof(id));
        } else {
            assert(fn == Fixture::Address(24));
            assert(owned.erase(capture::At<uint64_t>(p,0)) == 1);
            p[8] = 1;
        }
    });
    cfg.native_combat = true;
    bindings.view_states[3] = 0; // Unused combat metadata must not gate exploration.
    assert(!third.Prepare(session,bindings,&flags,cfg,0) && third.Apply(session));
    assert((owned == std::set<uint64_t>{1003,1004}));
    assert(third.Release(session) && owned.empty());
    cfg.native_combat = false;
    assert(third.Prepare(session,bindings,&flags,cfg,0));
    bindings.view_states[3] = 2;
    assert(!third.Prepare(session,bindings,&flags,cfg,0) && third.Apply(session));
    assert(owned.size() == 4 && third.Release(session) && owned.empty());
    static uint8_t reject_state;
    static View::Settings expected;
    expected = {};
    static bool reject_release;
    view.dispatch = reinterpret_cast<uintptr_t>(+[](uintptr_t camera, uintptr_t fn, void* parameters) {
        auto* p = static_cast<unsigned char*>(parameters);
        assert(camera == Fixture::Address(154));
        if (fn == Fixture::Address(23)) {
            assert(p[0] && p[0] <= 4);
            assert(p[1] == 32 && p[408] == 255);
            const auto* bone = p+16;
            for (int i : {0,32,64,96,104,112}) assert(bone[i] == 1);
            assert(capture::At<View::Vector>(bone,8) == View::Vector{});
            assert(capture::At<double>(bone,88) == expected.height && capture::At<float>(bone,100) == expected.fov);
            assert(capture::At<float>(bone,108) == 0 && !bone[136] && !bone[137]);
            for (int i : {140,152,160,172,180,188}) assert(bone[i] == 1);
            for (int i : {144,184}) assert(capture::At<float>(bone,i) == 1000.f);
            assert(capture::At<float>(bone,164) == 1000.f && capture::At<float>(bone,168) == 0.01f);
            for (int i : {156,176,192}) assert(capture::At<float>(bone,i) == 0);
            assert(capture::At<double>(bone,120) == -65. && capture::At<double>(bone,128) == 89.9);
            assert(!bone[196] && !bone[197]); // The capsule can face away from the torso.
            if (p[0] == reject_state) return;
            const uint64_t id = 1000ull + p[0];
            assert(owned.insert(id).second);
            std::memcpy(p+416,&id,sizeof(id));
        } else {
            assert(fn == Fixture::Address(24));
            if (reject_release) return;
            assert(owned.erase(capture::At<uint64_t>(p,0)) == 1);
            p[8] = 1;
        }
    });
    reject_state = 1;
    assert(!view.Apply(session) && owned.empty() && !view.Active());
    reject_state = 0;
    assert(view.Apply(session) && owned.size() == 4 && !view.Apply(session));
    reject_release = true;
    assert(!view.Release(session) && view.Active());
    reject_release = false;
    assert(view.Release(session) && owned.empty() && view.Release(session));
    // First person must leave both combat states entirely native when opted out.
    view.settings.native_combat = true;
    bindings.view_states[3] = 0;
    assert(!view.Prepare(session, bindings, &flags) && view.Apply(session));
    assert((owned == std::set<uint64_t>{1003,1004}));
    assert(view.Release(session) && owned.empty());
    bindings.view_states[3] = 2;
    view.settings = {105, 24, 10};
    expected = view.settings;
    assert(!view.Prepare(session, bindings, &flags) && view.Apply(session) && view.Release(session));
    assert(!view.Prepare(session, bindings, &flags));
    const auto* pose = view.parameters.data()+16;
    const double pivot = capture::At<double>(pose,24);
    const double trim = capture::At<double>(pose,56);
    const double forward = capture::At<double>(pose,72);
    assert(capture::At<double>(pose,88) + pivot == 24);
    const double lens = capture::At<double>(pose,8);
    assert(lens == 0 && forward == 6 && pivot == 0 && trim == 0);
    // The full height must stay in the fixed offset, even on a tall rig.
    const View::Settings tall{90, 6.069786, 9.049700};
    const auto fixed = View::ActorOffset(tall);
    assert(fixed[2] == tall.height && std::abs(fixed[0] - 5.42982) < 1e-6);
    assert(capture::At<float>(pose,164) == 1000.f && capture::At<float>(pose,168) == 0.01f);
    assert(capture::At<double>(pose,16) == 0);
    view.settings = {150};
    expected = {120};
    assert(!view.Prepare(session, bindings, &flags) && view.Apply(session) && view.Release(session));
    // The camera system survives a team change, but its old handles do not.
    constexpr auto table = Fixture::base+0x29000;
    f.Put(addr(154)+128,capture::Array{table,4,4});
    f.Put(addr(154)+144,uint32_t{15});
    f.Put(addr(154)+168,int32_t{4});
    f.Put(addr(154)+172,int32_t{128});
    for (unsigned i = 0; i < 4; ++i) f.Put(table+i*sizeof(View::ProxyHandle),View::ProxyHandle{1001u+i,41,1,0,0});
    assert(view.Apply(session) && view.owners[0].address == addr(41));
    reject_release = true;
    assert(!view.Release(session) && view.Active());
    using Prior = silverpalace::camera::PreviousView;
    Prior old{session.Camera(),{},view};
    old.player.actor = {addr(31),31,1,addr(29)};
    old.player.proxy = view.owners[0];
    const capture::Identity next{addr(32),32,1,addr(29)};
    assert(!Prior::Separate(old.player,view,old.player.actor));
    assert(!Prior::Separate(old.player,view,{}));
    assert(Prior::Separate(old.player,view,next) && !old.Restore(session));
    ++old.player.proxy.serial;
    assert(!Prior::Separate(old.player,view,next));
    --old.player.proxy.serial;
    reject_release = false;
    f.Put(addr(154)+144,uint32_t{1}); // Only 1001 is still ours.
    owned = {1001};
    assert(old.Restore(session) && !old.modifier.Active() && owned.empty());
    view = std::move(old.modifier);
    f.Put(addr(154)+144,uint32_t{15});
    assert(view.Apply(session));
    f.Put(Fixture::base + 0x20000 + 41*sizeof(capture::Slot) + offsetof(capture::Slot, serial),int32_t{2});
    owned.clear();
    assert(view.Release(session) && !view.Active());
    f.Put(Fixture::base + 0x20000 + 154*sizeof(capture::Slot) + offsetof(capture::Slot, serial),int32_t{2});
    assert(!view.Apply(session) && owned.empty());
}
// Simulated runtime profiles have separate storage from the fixture's virtual
// UObject addresses. Only this owned test buffer may receive socket changes.
void CheckMeshDither() {
    using namespace silverpalace;
    Fixture f;
    active = &f;
    const auto addr = Fixture::Address;
    f.Object(20,"SPCameraGameSystem",1,10);
    f.Object(21,"ScriptStruct",1,0);
    f.Object(22,"Function",1,0);
    f.Object(23,"SetIgnoreDither",22,20);
    f.Object(24,"SPCameraCoreModule",21,10);
    f.Object(25,"SPCameraCollisionModule",21,10);
    f.Object(26,"/Script/Engine",2,-1);
    f.Object(27,"SceneComponent",1,26);
    f.Object(28,"PrimitiveComponent",1,26);
    f.Object(29,"SkinnedMeshComponent",1,26);
    f.Object(30,"CHARACTER",1,26);
    f.Object(31,"SetDitherByCameraOption",22,28);
    f.Object(32,"Camera",20,140);
    f.Object(33,"Player",30,140);
    f.Object(34,"Body",29,33);
    f.Object(35,"Hair",29,33);
    f.Object(36,"NPC",30,140);
    f.Object(37,"NpcMesh",29,36);
    f.Object(38,"Prop",28,33);
    f.Object(39,"Unrelated",29,140);
    f.Object(40,"Replacement",29,33);
    f.Object(41,"SPPawnAvatarComponent",1,10);
    f.Object(42,"HeroAvatar",41,33);
    f.Object(43,"RenderedBody",29,42);
    f.Object(44,"Cape",29,42);
    f.Object(45,"Root",27,33);
    f.Object(46,"Sibling",29,33);
    f.Object(47,"SilverUtility",1,10);
    f.Object(48,"Default__SilverUtility",47,10,0x30);
    f.Object(49,"SetCameraDitherState",22,47);
    f.Object(50,"SceneNPCActor",1,10);
    f.Object(51,"HumanFlowActor",1,10);
    f.Object(52,"Vendor",50,140);
    f.Object(53,"LeaderMesh",29,52);
    f.Object(54,"FollowMesh",29,52);
    f.Object(55,"Pedestrian",51,140);
    f.Object(56,"CollisionCylinder",28,55);
    f.Object(57,"CrowdMesh",29,55);
    f.Object(58,"NPCFlowManager",1,10);
    f.Object(59,"NPCFlowConfig",1,10);
    f.Object(60,"CityPedestrians",59,140);
    f.Object(61,"OtherDistrict",59,140);
    f.Object(62,"/Script/SPGameCore",2,-1);
    f.Object(63,"SPGameSystemManager",1,62);
    f.Object(64,"Systems",63,140);
    f.Object(65,"Flow",58,140,0x10); // Not live during the login scan.
    f.Object(66,"NPCCrowdManager",1,10);
    f.Object(67,"NPCCrowdConfig",1,10);
    f.Object(68,"CityCrowds",66,140);
    f.Object(69,"CityCrowdConfig",67,140);
    f.Object(70,"NPCDataManager",1,10);
    f.Object(71,"NPCShowManager",1,10);
    f.Object(72,"WalkData",70,65);
    f.Object(73,"WalkDisplay",71,65);
    f.Object(74,"WalkProfile_C",1,10);
    f.Object(75,"WalkProfile",74,140);
    f.Object(76,"SPPlayerController",1,10);
    f.Object(77,"Controller",76,140,0x10);
    f.Object(78,"LocalSystems",63,140,0x10);
    f.Object(79,"NewWalkers",58,140,0x10);
    f.Object(80,"NewCrowds",66,140,0x10);
    f.Put(addr(76)+0x58,int32_t{256});
    f.AddFields(76, {{"GameSystemManager","ObjectProperty",96,8}});
    f.Put(addr(74)+0x40,addr(59));
    for (int i : {70,71,74}) f.Put(addr(i)+0x58,int32_t{256});
    for (int i : {70,71}) f.AddFields(i, {{"NPCFlowConfig","WeakObjectProperty",104,8}});
    f.Put(addr(66)+0x58,int32_t{320});
    f.AddFields(66, {{"CrowdConfig","ObjectProperty",96,8},{"CameraFadeCrowdIDs","MapProperty",128,80},
                     {"CachedGroupToCameraDistanceSq","FloatProperty",208,4},{"CachedCrowdToCameraDistanceSq","FloatProperty",212,4}});
    f.Put(addr(68)+96,addr(69));
    f.Put(addr(68)+208,90000.f);
    f.Put(addr(68)+212,2500.f);
    for (int i : {58,59,63}) f.Put(addr(i)+0x58,int32_t{256});
    f.AddFields(58, {{"NPCFlowConfig","ObjectProperty",128,8},{"NPCDataManager","ObjectProperty",136,8},
                     {"NPCShowManager","ObjectProperty",144,8}});
    f.AddFields(59, {{"CameraHideCheckRadius","FloatProperty",152,4},{"CollisionFadeRadius","FloatProperty",156,4},
                     {"HorseCollisionFadeRadius","FloatProperty",160,4},{"CameraAroundCheckRadius","FloatProperty",164,4}});
    f.AddFields(63, {{"m_mapGameSystem","MapProperty",88,80},{"CollectedGameSystem","MapProperty",168,80}});
    for (int i : {50,51}) f.Put(addr(i)+0x58,int32_t{256});
    f.AddFields(50, {{"LeaderMesh","ObjectPtrProperty",128,8},{"FollowMeshes","ArrayProperty",136,16}});
    f.AddFields(51, {{"RootComponent","ObjectProperty",128,8}});
    f.Put(addr(28)+0x40,addr(27));
    f.Put(addr(29)+0x40,addr(28));
    for (int i : {20,22,24,25,27,28,29,30}) f.Put(addr(i)+0x58,int32_t{256});
    f.Put(addr(20)+0x58,int32_t{512});
    f.Put(addr(23)+0x58,int32_t{2});
    f.Put(addr(25)+0x58,int32_t{160});
    f.Put(addr(31)+0x58,int32_t{1});
    f.AddFields(20, {{"CoreModule","StructProperty",128,256}});
    f.AddFields(23, {{"In_IgnoreDither","BoolProperty",0,1,0x80},{"Reason","EnumProperty",1,1,0x80}});
    f.AddFields(24, {{"CollisionModule","StructProperty",32,160},{"PlayerController","WeakObjectProperty",208,8}});
    f.AddFields(25, {{"ActorsNeedDitherBody","SetProperty",0,80},{"ActorsNeedDitherArm","SetProperty",80,80}});
    f.AddFields(27, {{"AttachChildren","ArrayProperty",128,16}});
    f.AddFields(28, {{"DitherByCameraOption","EnumProperty",144,1}});
    f.AddFields(30, {{"mesh","ObjectProperty",128,8},{"RootComponent","ObjectProperty",136,8},
                     {"PawnAvatarComponent","WeakObjectProperty",152,8}});
    f.Put(addr(41)+0x58,int32_t{256});
    f.AddFields(41, {{"CharaMeshComp","ObjectPtrProperty",128,8}});
    f.Put(addr(49)+0x58,int32_t{2});
    f.AddFields(49, {{"State","BoolProperty",0,1,0x82},{"Reason","EnumProperty",1,1,0x8000182}});
    f.Put(addr(49)+0xc0, uint32_t{0x4422401});
    f.Put(addr(49)+0xc4, uint8_t{2});
    f.Put(addr(49)+0xc6, uint16_t{2});
    f.Put(addr(49)+0xf8, Fixture::base+0xc000);
    f.AddFields(31, {{"NewOption","EnumProperty",0,1,0x80}});
    f.Put(addr(31)+0xc0, uint32_t{0x4020401});
    f.Put(addr(31)+0xc4, uint8_t{1});
    f.Put(addr(31)+0xc6, uint16_t{1});
    f.Put(addr(31)+0xf8, Fixture::base+0xb000);
    f.Put(addr(33)+128,addr(34));
    f.Put(addr(36)+128,addr(37));
    const auto data = Fixture::base+0xa0000;
    f.Put(addr(34)+128,capture::Array{data,4,4});
    f.Put(data,std::array{addr(35),addr(38),addr(39),addr(34)});
    f.Put(addr(35)+144,uint8_t{1});
    f.Put(data+64,addr(36));
    for (int offset : {160,240}) {
        f.Put(addr(32)+offset,capture::Array{data+64,1,1});
        f.Put(addr(32)+offset+16,uint32_t{1});
        f.Put(addr(32)+offset+40,int32_t{1});
        f.Put(addr(32)+offset+44,int32_t{128});
    }
    f.Put(Fixture::base + 0x18c, f.cursor);
    capture::Session s(Read, {{Fixture::base + 0x100,0x100}},Fixture::base,f.data.size());
    s.BeginCameraBinding();
    for (unsigned i = 0; i < 1000 && !s.Done(); ++i) s.Step();
    camera::MeshDither dither;
    engine::Bindings bindings{};
    bindings.mesh_dither_options = true;
    assert(!dither.Resolve(s,bindings));
    bindings.mesh_dither = {Fixture::base+0xb000};
    assert(dither.Resolve(s,bindings));
    const auto reads_before = read_count;
    capture::Object confirmed{};
    const auto pawn = camera::PlayerView::Identity(s,addr(33), &confirmed);
    assert(pawn.address == addr(33) && confirmed.index == pawn.index && confirmed.type == pawn.type);
    assert(read_count - reads_before == 3); // Initial header, slot and confirmed header.
    static int calls = 0;
    const auto set = +[](uintptr_t object, uintptr_t method, void* params) {
        assert(method == Fixture::Address(31));
        active->Put(object+144,*static_cast<uint8_t*>(params));
        ++calls;
    };
    const auto mode = [&](int i) { return f.data[addr(i)-Fixture::base+144]; };
    assert(dither.Update(s,pawn,true,set) && calls == 3);
    assert(mode(34)==2 && mode(35)==2 && mode(37)==2 && !mode(38) && !mode(39));
    assert(dither.Update(s,pawn,true,set) && calls == 3);
    f.Put(addr(34)+144,uint8_t{1}); // A game-side reset without a pawn change.
    assert(dither.Update(s,pawn,true,set) && mode(34)==2 && calls == 4);
    f.Put(addr(33)+128,addr(40));
    f.Put(addr(32)+176,uint32_t{0}); // Stale sparse slot in both sets.
    f.Put(addr(32)+256,uint32_t{0});
    assert(dither.Update(s,pawn,true,set));
    assert(mode(40)==2 && mode(34)==1 && mode(35)==1 && !mode(37));
    f.Put(addr(40)+144,uint8_t{1});
    assert(dither.Update(s,{},false,set) && mode(40)==1 && dither.edits.empty());
    assert(dither.Update(s,pawn,true,set) && mode(40)==2);
    f.Put(Fixture::base+0x20000+40*sizeof(capture::Slot)+offsetof(capture::Slot,serial),int32_t{2});
    assert(dither.Update(s,{},false,set) && mode(40)==2 && dither.edits.empty());
    // The avatar can supply its own body and children independently of Character.Mesh.
    f.Put(addr(33)+128,uintptr_t{0});
    f.Put(addr(33)+136,addr(45));
    f.Put(addr(33)+152,std::array<int32_t,2>{42,1});
    f.Put(addr(42)+128,addr(43));
    f.Put(addr(43)+128,capture::Array{data,2,2});
    f.Put(data,std::array{addr(44),addr(39)});
    f.Put(addr(45)+128,capture::Array{data+16,2,2});
    f.Put(data+16,std::array{addr(46),addr(43)});
    assert(dither.Update(s,pawn,true,set) && mode(43)==2 && mode(44)==2 && mode(46)==2 && !mode(39));
    f.Put(addr(33)+156,int32_t{2});
    assert(dither.Update(s,pawn,true,set) && !mode(43) && !mode(44) && mode(46)==2);
    assert(dither.Update(s,{},false,set) && !mode(46) && dither.edits.empty());

    // Neither scene NPCs nor crowd actors require a Character.Mesh field.
    f.Put(addr(32)+176,uint32_t{1});
    f.Put(data+64,addr(52));
    f.Put(addr(52)+128,addr(53));
    f.Put(addr(52)+136,capture::Array{data,2,2});
    f.Put(data,std::array{addr(54),addr(39)});
    f.Put(addr(54)+144,uint8_t{1});
    assert(dither.Update(s,{},true,set) && mode(53)==2 && mode(54)==2 && !mode(39));
    f.Put(data+64,addr(55));
    f.Put(addr(55)+128,addr(56));
    f.Put(addr(56)+128,capture::Array{data,1,1});
    f.Put(data,addr(57));
    assert(dither.Update(s,{},true,set) && !mode(53) && mode(54)==1 && !mode(56) && mode(57)==2);
    f.Put(addr(32)+176,uint32_t{0});
    assert(dither.Update(s,{},true,set) && !mode(57) && dither.edits.empty());

    camera::PedestrianFade walkers;
    int writes = 0;
    const auto write = [&](uintptr_t address, float value) {
        assert((address>=addr(60)+152 && address<=addr(60)+160) || address==addr(61)+152
               || (address>=addr(75)+152 && address<=addr(75)+160));
        ++writes;
        f.Put(address,value);
        return true;
    };
    const auto radius = [&](int i) { return capture::At<float>(f.data.data(),addr(i)-Fixture::base+152); };
    f.Put(addr(60)+152,40.f);
    f.Put(addr(60)+156,15.f);
    f.Put(addr(60)+160,65.f);
    f.Put(addr(60)+164,110.f);
    f.Put(addr(61)+152,80.f);
    f.Put(addr(65)+128,addr(60));
    f.Put(addr(64)+88,capture::Array{data+256,2,2});
    f.Put(addr(64)+104,uint32_t{3});
    f.Put(addr(64)+128,int32_t{2});
    f.Put(addr(64)+132,int32_t{128});
    f.Put(data+256,std::array<uintptr_t,6>{addr(20),addr(32),0,addr(58),addr(65),0});
    assert(!walkers.Update(s,true,write) && !writes);
    f.Put(addr(65)+8,uint32_t{0});
    f.Put(addr(64)+104,uint32_t{2}); // Map no longer owns this camera.
    assert(!walkers.Update(s,true,write) && !writes);
    f.Put(addr(64)+104,uint32_t{3});
    assert(walkers.Update(s,true,write) && radius(60)==0 && writes==3);
    assert(walkers.Update(s,true,write) && writes==3);
    assert(capture::At<float>(f.data.data(),addr(60)-Fixture::base+156)==0);
    assert(capture::At<float>(f.data.data(),addr(60)-Fixture::base+160)==0);
    assert(capture::At<float>(f.data.data(),addr(60)-Fixture::base+164)==110.f);
    f.Put(addr(60)+152,60.f);
    assert(walkers.Update(s,true,write) && radius(60)==0 && writes==4);
    f.Put(addr(65)+128,addr(61));
    assert(walkers.Update(s,true,write) && radius(60)==60 && radius(61)==0);
    assert(!walkers.Update(s,false,[](uintptr_t,float){return false;}) && !walkers.edits.empty());
    assert(walkers.Update(s,false,write) && radius(61)==80 && walkers.edits.empty());
    assert(capture::At<float>(f.data.data(),addr(60)-Fixture::base+160)==65.f);
    assert(walkers.Update(s,true,write));
    f.Put(addr(61)+152,20.f);
    assert(walkers.Update(s,false,write) && radius(61)==20);
    assert(capture::At<float>(f.data.data(),addr(60)-Fixture::base+156)==15.f);
    camera::PedestrianFade crowds{camera::PedestrianFade::Kind::Groups};
    const auto set_group = [&](uintptr_t address, float value) {
        assert(address == addr(68)+212);
        f.Put(address,value);
        return true;
    };
    const auto group_value = [&](int offset) { return capture::At<float>(f.data.data(),addr(68)-Fixture::base+offset); };
    assert(walkers.Update(s,true,write) && crowds.Update(s,true,set_group));
    assert(radius(61)==0 && group_value(212)==0 && group_value(208)==90000);
    f.Put(addr(65)+136,addr(72));
    f.Put(addr(65)+144,addr(73));
    f.Put(addr(72)+104,std::array<int32_t,2>{75,1});
    f.Put(addr(73)+104,std::array<int32_t,2>{61,1});
    f.Put(addr(75)+152,55.f);
    assert(walkers.Update(s,true,write) && radius(75)==0 && walkers.edits.size()==2);
    f.Put(addr(65)+128,uintptr_t{0}); // Simultaneous weak configs during asset replacement.
    assert(walkers.Update(s,true,write) && radius(61)==0 && radius(75)==0 && group_value(212)==0);
    f.Put(addr(72)+104,std::array<int32_t,2>{75,2}); // Mismatched serial must release the old profile.
    assert(walkers.Update(s,true,write) && radius(75)==55 && radius(61)==0);
    f.Put(addr(68)+212,3600.f); // A performance profile repopulated the cache.
    assert(crowds.Update(s,true,set_group) && group_value(212)==0);
    assert(walkers.Update(s,false,write) && group_value(212)==0 && radius(61)==20);
    assert(crowds.Update(s,false,set_group) && group_value(212)==3600);
    assert(crowds.Update(s,true,set_group));
    f.Put(Fixture::base+0x20000+68*sizeof(capture::Slot)+offsetof(capture::Slot,serial),int32_t{2});
    assert(crowds.Update(s,false,set_group) && group_value(212)==0); // Never restore into a replacement.

    // The local controller and its registry can both arrive after login.
    // The old system and its map can remain readable in the previous district.
    f.Put(addr(32)+128+208,std::array<int32_t,2>{77,1});
    for (int i : {77,78,79,80}) f.Put(addr(i)+8,uint32_t{0});
    f.Put(addr(77)+96,addr(78));
    f.Put(addr(78)+168,capture::Array{data+512,3,3});
    f.Put(addr(78)+184,uint32_t{7});
    f.Put(addr(78)+208,int32_t{3});
    f.Put(addr(78)+212,int32_t{128});
    f.Put(data+512,std::array<uintptr_t,9>{addr(20),addr(32),0,addr(58),addr(79),0,addr(66),addr(80),0});
    f.Put(addr(79)+128,addr(60));
    f.Put(addr(80)+96,addr(69));
    f.Put(addr(80)+212,1600.f);
    const auto set_live_group = [&](uintptr_t address, float value) {
        assert(address == addr(80)+212);
        f.Put(address,value);
        return true;
    };
    assert(walkers.Update(s,true,write) && crowds.Update(s,true,set_live_group));
    assert(radius(60)==0 && radius(61)==20 && capture::At<float>(f.data.data(),addr(80)-Fixture::base+212)==0);
    // Swap only the walker system. The previous actor and config remain
    // valid and must be released without restoring stationary groups.
    f.Put(data+512+4*sizeof(uintptr_t),addr(65));
    assert(walkers.Update(s,true,write) && radius(60)==60 && radius(61)==0);
    assert(crowds.Update(s,true,set_live_group) && capture::At<float>(f.data.data(),addr(80)-Fixture::base+212)==0);
    assert(walkers.Update(s,false,write) && radius(61)==20);
    assert(crowds.Update(s,false,set_live_group) && capture::At<float>(f.data.data(),addr(80)-Fixture::base+212)==1600);
    // Ignore a map that no longer contains our camera.
    f.Put(addr(78)+184,uint32_t{6});
    f.Put(data+512+4*sizeof(uintptr_t),addr(79));
    assert(walkers.Update(s,true,write) && radius(60)==60 && radius(61)==0);
    assert(walkers.Update(s,false,write) && radius(61)==20);
    // No controller link or usable registry at login. Recover both
    // systems after a fresh scan without replacing the bound camera.
    f.Put(addr(64)+104,uint32_t{0});
    f.Put(addr(77)+96,uintptr_t{0});
    f.Put(addr(65)+8,uint32_t{0x10});
    f.Put(addr(68)+8,uint32_t{0x10});
    assert(!walkers.Update(s,true,write) && !crowds.Update(s,true,set_live_group));
    capture::Session refreshed(Read, {{Fixture::base + 0x100,0x100}},Fixture::base,f.data.size());
    refreshed.BeginCameraBinding(&s,false,false);
    for (unsigned i=0; i<1000 && !refreshed.Done(); ++i) refreshed.Step(std::chrono::microseconds(400));
    assert(refreshed.CameraFunctionCurrent() && refreshed.Camera()==s.Camera());
    s.RefreshPlayerObjects(refreshed);
    assert(walkers.Update(s,true,write) && crowds.Update(s,true,set_live_group));
    assert(radius(60)==0 && capture::At<float>(f.data.data(),addr(80)-Fixture::base+212)==0);
    assert(walkers.Update(s,false,write) && crowds.Update(s,false,set_live_group));
    assert(radius(60)==60 && capture::At<float>(f.data.data(),addr(80)-Fixture::base+212)==1600);

    camera::MaterialDither material;
    static int changes = 0;
    static uint8_t mask = 1 | 4;
    const auto apply = +[](uintptr_t object, uintptr_t fn, void* params) {
        assert(object == Fixture::Address(48) && fn == Fixture::Address(49));
        const auto* p = static_cast<uint8_t*>(params);
        assert(p[0] <= 1 && p[1] == 8);
        if (p[0]) mask &= ~p[1];
        else mask |= p[1];
        ++changes;
    };
    bindings.material_reason = 8;
    assert(!material.Update(s,bindings,true,apply) && !changes);
    bindings.material_dither = {Fixture::base+0xc000};
    assert(material.Update(s,bindings,true,apply) && mask == 13 && changes == 1);
    mask = 2; // The game cleared its material state without changing the camera.
    assert(material.Update(s,bindings,true,apply) && mask == 10 && changes == 2);
    assert(material.Update(s,bindings,false,apply) && mask == 2 && changes == 3);
    assert(material.Update(s,bindings,false,apply) && changes == 3);
    f.Put(addr(49)+0xc0,uint32_t{0x4420401}); // A non-static method must never be called on a CDO.
    assert(!material.Update(s,bindings,true,apply) && changes == 3);
    f.Put(addr(49)+0xc0,uint32_t{0x4422401});
    f.Put(addr(48)+8,uint32_t{0});
    assert(!material.Update(s,bindings,true,apply) && changes == 3);
}

void CheckPlayerView() {
    using Player = silverpalace::camera::PlayerView;
    using Look = silverpalace::camera::FirstPerson::Look;
    {
        // Frame-rate independent ease-in and ease-out, even on a full reversal.
        for (const int hz : {30,60,120,240}) {
            silverpalace::camera::FirstPerson::Shoulder shoulder;
            const double dt = 1./hz;
            for (int i = 0; i < hz/2; ++i) shoulder.Update(-90.,dt);
            assert(shoulder.angle == -45.);
            assert(shoulder.Update(-112.,dt) == -45. && shoulder.Update(-114.,dt) == -45.);
            double speed = 0;
            for (int i = 0; i < hz/2; ++i) {
                const double previous = shoulder.angle;
                const double angle = shoulder.Update(-135.,dt);
                assert(angle >= previous && angle <= 45.);
                if (!i) assert(angle - previous < 200.*dt);
                speed = std::max(speed, (angle - previous)/dt);
            }
            assert(speed < 570. && shoulder.angle == 45.);
            for (int i = 0; i < hz/2; ++i) shoulder.Update(180.,dt);
            assert(!shoulder.angle && !shoulder.Update(24.,dt));
            for (double travel : {90., 0., -90., 180.}) {
                for (int i = 0; i < hz/2; ++i) {
                    const double before = shoulder.angle;
                    assert(std::abs(shoulder.Update(travel,dt) - before) <= 245.*dt);
                }
                assert(shoulder.angle == (std::abs(travel) == 90. ? travel/2. : 0.));
            }
            // Retarget midway through a strafe. Braking should continue
            // from the existing velocity, with no one-frame stop.
            for (int i = 0; i < hz/8; ++i) shoulder.Update(90.,dt);
            const double mid_turn = shoulder.angle;
            assert(shoulder.speed > 150. && shoulder.Update(-90.,dt) > mid_turn);
            for (int i = 0; i < hz/2; ++i) {
                assert(std::abs(shoulder.Update(0.,dt,true)) <= 45.);
            }
            assert(shoulder.angle == -45. && shoulder.speed == 0.);
            assert(shoulder.Update(-90.,dt) == -45.);
        }
    }
    {
        Look look;
        constexpr double front = 0.;
        assert(look.Yaw(25.,front) == 25.);
        assert(look.Yaw(179.,front) == 85.);
        assert(look.Yaw(-179.,front) == 85.);
        assert(look.Yaw(-100.,front) == 85.);
        assert(look.Yaw(-101.,front) == 84.);
        look = {};
        assert(look.Yaw(-179.,180.) == -179.);
        assert(look.Yaw(175.,{}) == 175.);
        look = {};
        for (int i = 0; i <= 800; ++i)
            assert(look.Yaw(std::remainder(double(i),360.),front) == std::min(double(i),85.));
        assert(look.Yaw(79.,front) == 84.);
        look = {};
        const Player::Vec eye{106,200,90}, neck{100,200,75};
        const auto level_limit = look.Pitch(-89.,0.,eye,neck,90.,16./9.,.016);
        assert(level_limit == -65.);
        const auto lean = look.Pitch(-89.,0.,eye,{107,200,75},90.,16./9.,.016);
        assert(lean > level_limit && lean-level_limit < 1.);
        assert(look.Pitch(-12.,85.,eye,neck,120.,16./9.,.016) == -12.);
        assert(Look{}.Pitch(-89.,0.,eye,neck,120.,16./9.,.016) > level_limit);
        assert(Look{}.Pitch(-89.,0.,eye,neck,90.,4./3.,.016) > level_limit);
        assert(Look{}.Pitch(-89.,0.,eye,{},90.,0.,.016) == -65.);
        assert(Look{}.Pitch(-64.,0.,eye,neck,90.,16./9.,.016) == -64.);
        assert(Look{}.Pitch(89.,0.,eye,neck,90.,0.,.016) == 89.);
        assert(Look{}.Pitch(90.,0.,eye,neck,90.,0.,.016) == 89.9);
        assert(Look{}.Pitch(-89.,85.,eye,{106,209,87},120.,16./9.,.016) == -53.);
        look.Yaw(85.,front);
        auto moving = eye;
        look.Stabilize(&moving,{100,200,0},.016);
        moving[0] += 10;
        moving[1] += .5;
        look.Stabilize(&moving,{110,200,0},.016);
        assert(moving[0] == 116 && moving[1] > 200 && moving[1] < 200.2);
        moving[1] += 20;
        const auto jump = moving;
        look.Stabilize(&moving,{110,200,0},.016);
        assert(moving == jump);
    }
    silverpalace::camera::FirstPerson::Settings eyes{96};
    assert(eyes.self_shadows == 2 && !eyes.UseGameCamera(true) && !eyes.UseGameCamera(std::nullopt));
    eyes.self_shadows = -1;
    eyes.Clamp();
    assert(eyes.self_shadows == 0);
    eyes.self_shadows = 3;
    eyes.Clamp();
    assert(eyes.self_shadows == 2);
    eyes.native_combat = true;
    assert(eyes.UseGameCamera(true) && eyes.UseGameCamera(std::nullopt) && !eyes.UseGameCamera(false));
    eyes.native_combat = false;
    assert(Player::FitPair({0,0,0}, {0,0,12}, {4,-3,3}, {4,3,3}, &eyes));
    assert(eyes.height == 3 && eyes.forward == 4 && eyes.fov == 96);
    // Same dimensions in a rotated pose, translated away from world origin.
    assert(Player::FitPair({12,18,98}, {24,18,98}, {15,15,94}, {15,21,94}, &eyes));
    assert(eyes.height == 3 && eyes.forward == 4);
    assert(Player::FitPair({0,0,0}, {0,0,6}, {2,-1.5,1.5}, {2,1.5,1.5}, &eyes));
    assert(eyes.height == 1.5 && eyes.forward == 2 && eyes.fov == 96);
    // Eye spacing and lateral asymmetry must not move the camera forward.
    assert(Player::FitPair({}, {0,0,12}, {4,-1,3}, {4,3,3}, &eyes));
    assert(eyes.forward == 4 && eyes.height == 3);
    assert(Player::FitPair({}, {0,0,16.55}, {2.257,-2.354,5.089}, {2.257,2.354,5.089}, &eyes));
    assert(std::abs(eyes.forward - 2.257) < 1e-6);
    assert(!Player::FitPair({}, {}, {}, {}, &eyes));
    Fixture f;
    active = &f;
    const auto addr = Fixture::Address;
    f.Object(20,"SPCameraGameSystem",1,10);
    f.Object(21,"ScriptStruct",1,0);
    f.Object(22,"Function",1,0);
    f.Object(23,"SPCameraProxyComponent",1,10);
    f.Object(24,"SP_EntryPointID",21,10);
    f.Object(25,"SPExploreCameraStateEntryPointConfigStruct",21,10);
    f.Object(26,"SPInBattleCameraStateEntryPointConfigStruct",21,10);
    f.Object(27,"SPCameraSystemContext",21,10);
    f.Object(28,"SPPawnAvatarComponent",1,10);
    f.Object(29,"SPCharacter",1,10);
    f.Object(30,"SPCameraGameSystem_0",20,140);
    f.Object(31,"Hero",29,140);
    f.Put(addr(29)+0x58,int32_t{256});
    f.AddFields(29, {{"RootComponent","ObjectProperty",128,8},{"BaseEyeHeight","FloatProperty",136,4},
                     {"Controller","ObjectProperty",144,8},{"ControlInputVector","StructProperty",160,24},
                     {"LastControlInputVector","StructProperty",184,24},{"CharacterMovement","ObjectProperty",208,8},
                     {"Mesh","ObjectProperty",216,8}});
    f.Object(70,"/Script/Engine",2,-1);
    f.Object(72,"MinimalViewInfo",21,70);
    f.Object(73,"TViewTarget",21,70);
    f.Object(74,"PlayerController",1,70);
    f.Object(75,"Controller",74,140);
    f.Object(76,"PlayerCameraManager",1,70);
    f.Object(77,"LocalView",76,75);
    for (int i : {72,73,74,76}) f.Put(addr(i)+0x58, i==72 ? 64 : i==73 ? 80 : 256);
    f.AddFields(72,{{"Location","StructProperty",0,24},{"Rotation","StructProperty",24,24},{"FOV","FloatProperty",48,4},
                    {"AspectRatio","FloatProperty",52,4},{"PerspectiveNearClipPlane","FloatProperty",56,4}});
    f.AddFields(73,{{"Target","ObjectProperty",0,8},{"Pov","StructProperty",16,64}});
    f.AddFields(74,{{"PlayerCameraManager","ObjectProperty",88,8}});
    f.Object(78,"SPCameraManagerProxyActor",1,10);
    f.Object(79,"LocalProxy",78,75);
    f.Object(80,"OtherProxy",78,140);
    f.Object(81,"CameraActor",1,70);
    f.Object(82,"GroundCamera",81,140);
    f.Put(addr(77)+88,addr(79));
    f.AddFields(76,{{"CameraManagerProxyActor","ObjectPtrProperty",88,8},{"PCOwner","ObjectProperty",80,8},{"ViewTarget","StructProperty",96,80},
                    {"ModifierList","ArrayProperty",192,16},{"PendingViewTarget","StructProperty",208,80}});
    f.Put(addr(76)+0x58,int32_t{288});
    static std::vector<unsigned char> local_view(288);
    const auto manager_address = reinterpret_cast<uintptr_t>(local_view.data());
    f.Put(addr(31)+144,addr(75));
    f.Put(addr(75)+88,manager_address);
    f.Put(Fixture::base + 0x20000 + 77 * sizeof(capture::Slot),manager_address);
    f.Put(addr(77)+80,addr(75)); f.Put(addr(77)+96,addr(31));
    f.Put(addr(77)+136,12.);
    std::memcpy(local_view.data(),f.data.data()+addr(77)-Fixture::base,local_view.size());
    f.Put(addr(31)+128,addr(36));
    f.Put(addr(31)+208,addr(37));
    f.Put(addr(31)+136,64.f);
    f.Object(32,"LocalCamera",23,31);
    f.Object(33,"LocalAvatar",28,31);
    for (int i = 34; i <= 38; ++i) f.Object(i,"Mesh",14,i == 38 ? 140 : 31);
    for (int i = 39; i <= 41; ++i) f.Object(i,"Method",22,28);
    for (int i : {20,23,25,26}) f.Put(addr(i)+0x58, int32_t{i <= 23 ? 512 : 32});
    f.Put(addr(24)+0x58, int32_t{16});
    f.Put(addr(27)+0x58, int32_t{40});
    f.Object(45,"SPCameraCoreModule",21,10);
    f.Object(47,"PlayerCameraManager",1,10);
    f.Object(48,"Manager",47,31);
    f.Object(49,"GetSocketLocation",22,14);
    f.Object(122,"GetBoneIndex",22,14);
    f.Object(92,"Actor",1,70);
    f.Put(addr(29)+0x40,addr(92));
    f.Object(52,"GetComponentByClass",22,92);
    f.Put(addr(52)+0x58, int32_t{16});
    f.AddFields(52, {{"ComponentClass","ClassProperty",0,8,0x80},{"ReturnValue","ObjectProperty",8,8,0x580}});
    f.Put(addr(52)+0xc0, uint32_t{0x54020401});
    f.Put(addr(52)+0xc4, uint8_t{2});
    f.Put(addr(52)+0xc6, uint16_t{16});
    f.Put(addr(52)+0xf8, addr(93));
    f.Object(98,"K2_GetActorRotation",22,92);
    f.Put(addr(98)+0x58, int32_t{24});
    f.AddFields(98, {{"ReturnValue","StructProperty",0,24,0x580}});
    f.Put(addr(98)+0xc0, uint32_t{0x54820403});
    f.Put(addr(98)+0xc4, uint8_t{1});
    f.Put(addr(98)+0xc6, uint16_t{24});
    f.Put(addr(98)+0xf8, addr(99));
    f.Object(53,"DoesSocketExist",22,14);
    f.Put(addr(45)+0x58, int32_t{192});
    f.Object(83,"SPRoleManagerSystem",1,10);
    f.Object(84,"Roles",83,140);
    f.Object(100,"SPStructComponentBridge",1,10);
    f.Object(101,"Bridge",100,31);
    f.Object(102,"K2_GetActiveTPSOrStrafeState",22,100);
    f.Object(104,"K2_HasCharacterStatesComponent",22,100);
    f.Object(105,"Qm_IsCharacterInNormalLocomotion",22,83);
    f.Object(107,"SPCharacterInfoFacade",1,10);
    f.Object(108,"CharacterInfo",107,140);
    f.Object(109,"GetCharacterSpecialMoveState",22,107);
    for (int i : {102,104,105,109}) {
        f.Put(addr(i)+0x58, int32_t{1});
        f.AddFields(i, {{"ReturnValue",i == 102 || i == 109 ? "EnumProperty" : "BoolProperty",0,1,0x580}});
        f.Put(addr(i)+0xc0,uint32_t{i == 102 ? 0x4020401u : 0x54020401u});
        f.Put(addr(i)+0xc4,uint8_t{1});
        f.Put(addr(i)+0xc6,uint16_t{1});
        f.Put(addr(i)+0xf8,addr(i+10));
    }
    f.Object(121,"SceneComponent",1,70);
    f.Object(123,"SkinnedMeshComponent",1,70);
    f.Put(addr(123)+0x40,addr(121));
    f.Object(124,"MainBody",123,31);
    f.Object(125,"PoseableMeshComponent",1,70);
    f.Put(addr(125)+0x40,addr(123));
    f.Object(126,"PreviewBody",125,31);
    f.Put(addr(126)+240,addr(34));
    f.Put(addr(121)+0x58, int32_t{0x380});
    f.Put(addr(121)+0x40,addr(14));
    f.Object(34,"Mesh",121,31);
    f.Object(106,"K2_SetRelativeRotation",22,121);
    f.Put(addr(106)+0x58,int32_t{304});
    f.AddFields(106,{{"NewRotation","StructProperty",0,24,0x80},{"bSweep","BoolProperty",24,1,0x80},
                     {"SweepHitResult","StructProperty",32,264,0x180},{"bTeleport","BoolProperty",296,1,0x80}});
    f.Put(addr(106)+0xc0,uint32_t{0x4420401u});
    f.Put(addr(106)+0xc4,uint8_t{4});
    f.Put(addr(106)+0xc6,uint16_t{297});
    f.Put(addr(106)+0xf8,addr(116));
    f.Object(85,"Vr_IsRidingState",22,83);
    f.Object(86,"Ca_GetCurrentCharacter",22,83);
    f.Object(87,"GetHorseActor",22,83);
    f.Object(88,"Horse",29,140);
    f.Object(97,"MountMesh",14,88);
    f.AddFields(14, {{"AttachParent","ObjectProperty",240,8},{"RelativeLocation","StructProperty",272,24},
                     {"AttachChildren","ArrayProperty",352,16},
                     {"ComponentVelocity","StructProperty",296,24},{"RelativeRotation","StructProperty",320,24},
                     {"MovementMode","ByteProperty",344,1}});
    f.Put(addr(34)+320, Player::Vec{4.,-90.,-2.});
    f.Object(96,"Vr_GetRidingStateDetail",22,83);
    f.Put(addr(96)+0x58,int32_t{3});
    f.AddFields(96, {{"Out_WithWings","BoolProperty",0,1,0x180},{"Out_Grounded","BoolProperty",1,1,0x180},
                     {"ReturnValue","BoolProperty",2,1,0x580}});
    f.Put(addr(96)+0xc0,uint32_t{0x54420401});
    f.Put(addr(96)+0xc4,uint8_t{3});
    f.Put(addr(96)+0xc6,uint16_t{3});
    f.Put(addr(96)+0xf8,Fixture::base+0xb000+8*96);
    f.Put(addr(22)+0x58, int32_t{256});
    for (int i : {85,86,87}) {
        const int size = i == 85 ? 1 : 8;
        f.Put(addr(i)+0x58, size);
        f.AddFields(i, {{"ReturnValue", i == 85 ? "BoolProperty" : "ObjectProperty",0,size,0x580}});
        f.Put(addr(i)+0xc0, uint32_t{i == 87 ? 0x20401u : 0x54020401u});
        f.Put(addr(i)+0xc4, uint8_t{1});
        f.Put(addr(i)+0xc6, static_cast<uint16_t>(size));
        f.Put(addr(i)+0xf8, Fixture::base+0xb000+8*i);
    }
    f.Put(addr(30)+368,std::array<int32_t,2>{84,1});
    f.AddFields(20, {{"SystemCtx","StructProperty",128,40},{"CoreModule","StructProperty",176,192},
                     {"RoleManagerCache","WeakObjectProperty",368,8}});
    f.AddFields(45, {{"CameraActor","WeakObjectProperty",0,8},
                     {"PlayerController","WeakObjectProperty",8,8},{"PlayerCameraManager","WeakObjectProperty",16,8}});
    f.Put(addr(30)+176, std::array<int32_t,6>{82,1,75,1,77,1});
    f.AddFields(27, {{"CurrentControllerPawn","WeakObjectProperty",16,8}});
    f.Put(addr(30)+144, int32_t{31}); f.Put(addr(30)+148, int32_t{1});
    f.AddFields(23, {{"EntryPointConfigMap","MapProperty",128,80},{"OwnerCharacter","ObjectProperty",208,8},
                     {"CameraSystem","ObjectProperty",216,8}});
    f.Put(addr(32)+208,addr(31));
    f.Put(addr(32)+216,addr(30));
    f.AddFields(24, {{"ID","NameProperty",8,8}});
    f.AddFields(25, {{"bAttachToSocket","BoolProperty",0,1},{"AttachSocketName","NameProperty",8,8}});
    f.AddFields(26, {{"bAttachSocket","BoolProperty",0,1},{"AttachSocket","NameProperty",8,8}});
    f.Object(42,"SPCameraSpeedModifyEntryPointConfigStruct",21,10);
    f.Object(43,"CameraBasicConfig",21,10);
    f.Object(44,"SPZoomInputEntryPointExtConfig",21,10);
    f.Put(addr(42)+0x58,int32_t{312});
    f.Put(addr(43)+0x58,int32_t{88});
    f.Put(addr(44)+0x58,int32_t{184});
    f.AddFields(42, {{"bIsDefaultRunning","BoolProperty",0,1},{"bEnableSpeedModify","BoolProperty",8,1},{"DefaultCamera","StructProperty",16,88},
                     {"ZoomCfg","StructProperty",104,184},{"bAttachToSocket","BoolProperty",288,1},
                     {"AttachSocketName","NameProperty",296,8},{"SpeedAccInterpSpeed","FloatProperty",304,4},
                     {"SpeedDccInterpSpeed","FloatProperty",308,4}});
    f.AddFields(43, {{"SpringLength","FloatProperty",0,4},{"DefaultFOV","FloatProperty",4,4},
                     {"SocketOffset","StructProperty",8,24},{"TargetOffset","StructProperty",32,24},
                     {"ActorOffset","StructProperty",56,24},{"bEnableHorizontalLag","BoolProperty",80,1}});
    f.AddFields(44, {{"bZoomEnabled","BoolProperty",0,1},{"CloseCamera","StructProperty",8,88},
                     {"MidCamera","StructProperty",96,88}});
    f.Object(56,"SPExploreCameraStateEntryPointConfigStruct",21,10);
    f.Put(addr(56)+0x58, int32_t{104});
    f.AddFields(56, {{"bAttachToSocket","BoolProperty",0,1},{"AttachSocketName","NameProperty",8,8},
                     {"DefaultCamera","StructProperty",16,88}});
    static std::vector<uint64_t> profiles(74);
    const float indoor_values[]{150.f,80.f};
    std::memcpy(&profiles[62], indoor_values, sizeof(indoor_values));
    profiles[72] = 1;
    const float stock_rates[]{2.f, .5f};
    std::memcpy(&profiles[58], stock_rates, sizeof(stock_rates));
    profiles[20] = profiles[21] = profiles[33] = 1;
    for (int i : {22,34,45}) {
        const float initial[] = {i == 22 ? 220.f : 150.f, 60.f};
        std::memcpy(&profiles[i], initial, sizeof(initial));
        profiles[i+10] = 1;
    }
    profiles[4] = 1;
    profiles[5] = 77; // An existing attachment name belongs to the game.
    const auto original = profiles;
    const auto data = Fixture::base+0xa0000;
    f.Put(addr(32)+128, capture::Array{data,7,7});
    f.Put(addr(32)+144,uint32_t{31});
    f.Put(addr(32)+168,int32_t{7}); f.Put(addr(32)+172,int32_t{128});
    const std::array keys{"EP_EXPLORE_VELOCITY_STATE","EP_EXPLORE_STRAFE_VELOCITY_STATE",
        "EP_IN_BATTLE_VELOCITY_STATE","EP_IN_BATTLE_STRAFE_STATE","EP_PHOTO_STATE_FIRST_PERSON","EP_EXPLORE_SPEED_MODIFY",
        "EP_EXPLORE_INDOOR"};
    for (size_t i = 0; i < keys.size(); ++i) {
        Player::Slot slot{};
        const auto key = f.Name(keys[i]);
        std::memcpy(slot.key+8,&key,sizeof(key));
        slot.instance = reinterpret_cast<uintptr_t>(profiles.data()+(i == 6 ? 60 : 4*i));
        slot.type = addr(i == 6 ? 56 : i == 5 ? 42 : i < 2 ? 25 : 26);
        f.Put(data + i * sizeof(slot),slot);
    }
    for (const auto* key : Player::keys) f.Name(key);
    f.Put(Fixture::base + 0x18c, f.cursor);
    capture::Session session(Read, {{Fixture::base + 0x100,0x100}},Fixture::base,f.data.size(),true);
    for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
    const auto reader = +[](uintptr_t p, void* dest, size_t count) {
        const auto view_base = reinterpret_cast<uintptr_t>(local_view.data());
        if (p >= view_base && p + count <= view_base + local_view.size()) {
            std::memcpy(dest,reinterpret_cast<void*>(p),count); return true;
        }
        const auto base = reinterpret_cast<uintptr_t>(profiles.data());
        if (p >= base && p + count <= base + profiles.size()*sizeof(uint64_t)) {
            std::memcpy(dest,reinterpret_cast<void*>(p),count); return true;
        }
        return Read(p,dest,count);
    };
    capture::Session view(reader, {},Fixture::base,f.data.size());
    // A cold title-screen scan sees neither the local pawn nor its proxy.
    f.Put(addr(30)+148,int32_t{0});
    f.Put(addr(32)+8,uint32_t{0x10});
    view.BeginCameraBinding(&session, true);
    for (unsigned i = 0; i < 1000 && !view.Done(); ++i) view.Step();
    Player player;
    player.Bind(view, {});
    assert(!player.actor.address && !player.NeedsPlayerRefresh());
    capture::Session other(reader, {},Fixture::base,f.data.size());
    other.BeginCameraBinding(&view, true, false);
    for (unsigned i = 0; i < 1000 && !other.Done(); ++i) other.Step();
    assert(other.Done() && other.CameraCurrent());
    f.Put(addr(30)+148,int32_t{1});
    f.Put(addr(32)+8,uint32_t{0});
    player.Bind(view, {});
    assert(player.actor.address == addr(31) && player.avatar.address == addr(33) && !player.proxy.address);
    assert(player.NeedsPlayerRefresh());
    assert(!player.NeedsPlayerRefresh()); // No continuous scan when unavailable.
    capture::Session refreshed(Read, {},Fixture::base,f.data.size());
    refreshed.BeginCameraBinding(&view, true, false);
    for (unsigned i = 0; i < 1000 && !refreshed.Done(); ++i) refreshed.Step(std::chrono::microseconds(700));
    player.Bind(refreshed, {});
    assert(player.proxy.address == addr(32) && !player.NeedsPlayerRefresh());
    Player warmed;
    warmed.Bind(other,{});
    assert(!warmed.proxy.address);
    other.RefreshPlayerObjects(refreshed);
    warmed.Bind(other,{});
    assert(warmed.proxy.address==addr(32) && !warmed.NeedsPlayerRefresh());
    player.Bind(refreshed,{});
    assert(player.proxy.address==addr(32)); // Sharing did not consume the ready first-person lookup.
    player.proxy = {};
    assert(player.NeedsPlayerRefresh()); // A later loss can recover again.
    player = {};
    assert(player.FindNames(view) && player.names[Player::Head] == f.Name("head"));
    player.actor = Player::ControllerPawn(view);
    assert(player.actor.address == addr(31));
    silverpalace::engine::Bindings camera_bindings{};
    camera_bindings.actor_rotation = {addr(99)};
    player.Methods(view,camera_bindings);
    assert(player.actor_rotation.address == addr(98));
    {
        Player local;
        local.actor = player.actor;
        auto bindings = camera_bindings;
        bindings.component_by_class = {addr(93)};
        bindings.tps_state = 1;
        bindings.get_strafe = {addr(112)};
        bindings.character_states = {addr(114)};
        bindings.locomotion = {addr(115)};
        bindings.set_relative_rotation = {addr(116)};
        bindings.hook_state = 7;
        bindings.ascent_state = 8;
        bindings.descent_state = 9;
        bindings.jump_state = 10;
        bindings.fall_state = 11;
        bindings.falling_mode = 3;
        bindings.special_move = {addr(119)};
        static uint8_t special = 0;
        static double neck_x = 100;
        static double rendered_x = 100;
        static double pose = 0.;
        static Player::Vec rotation{2.,0.,-1.};
        static unsigned turns = 0, samples = 0;
        static uint8_t mode = 1;
        static bool normal = true;
        local.event = +[](uintptr_t object, uintptr_t fn, void* args) {
            const auto address = Fixture::Address;
            auto* p = static_cast<uint8_t*>(args);
            if (fn == address(52)) {
                assert(object == address(31) && capture::At<uintptr_t>(p,0) == address(100));
                const auto bridge = address(101);
                std::memcpy(p+8, &bridge, 8);
            } else if (fn == address(98)) {
                assert(object == address(31));
                std::memcpy(p,&rotation,sizeof(rotation));
            } else if (fn == address(106)) {
                assert(object == address(34) && !p[24] && !p[296]);
                const auto mesh = capture::At<Player::Vec>(p,0);
                assert(mesh[0] == 4. && mesh[2] == -2.);
                active->Put(object+320,mesh);
                ++turns;
            } else if (fn == address(49)) {
                assert(object == address(34) || object == address(126));
                Player::Vec neck{object == address(126) ? rendered_x : neck_x,200,75};
                const auto bone = capture::At<Player::Name>(p,0);
                if (bone == 10001 || bone == 10002) {
                    double mesh = 0.;
                    assert(Read(object+328,&mesh,sizeof(mesh)));
                    const double r = (rotation[1]+mesh+90.+pose)*silverpalace::camera::FirstPerson::radians;
                    const double side = bone == 10001 ? -10. : 10.;
                    neck = {100.-side*std::sin(r),200.+side*std::cos(r),20.};
                }
                ++samples;
                std::memcpy(p+8, &neck, sizeof(neck));
            } else if (fn == address(109)) {
                assert(object == address(108));
                p[0] = special;
            } else if (fn == address(105)) {
                assert(object == address(84));
                p[0] = normal;
            } else {
                assert(object == address(101));
                if (fn == address(104)) p[0] = 1;
                else if (fn == address(102)) p[0] = mode;
                else assert(false); // No movement state changes, even for backward input.
            }
        };
        // No avatar part accessor yet. Only accept this pawn's actual mesh
        // and only with callable skeletal/socket methods.
        local.bone_index = Player::Identity(view,addr(122));
        local.exists = Player::Identity(view,addr(53));
        local.socket_location = Player::Identity(view,addr(49));
        local.location_ready = true;
        f.Put(addr(31)+216,addr(38));
        assert(local.BindMainMesh(view,true));
        f.Put(addr(31)+216,addr(34));
        assert(local.BindMainMesh(view,false));
        assert(!local.BindMainMesh(view,true) && local.body.address == addr(34));
        local.bone_index = {};
        assert(local.BindMainMesh(view,true)); // A plain scene component is insufficient.
        f.Put(addr(31)+216,addr(124));
        assert(!local.BindMainMesh(view,true) && local.body.address == addr(124));
        local.bone_index = Player::Identity(view,addr(122));
        f.Put(addr(31)+216,addr(34));
        assert(!local.BindMainMesh(view,true));
        f.Put(addr(31)+216,uintptr_t{});
        local.Methods(view,bindings);
        local.BindMovement(view,bindings);
        assert(local.movement.tps == 1 && local.movement.turn.address == addr(106));
        assert(local.movement.info.address == addr(108) && local.movement.hook == 7);
        assert(local.movement.mode == addr(37)+344);
        local.socket_location = Player::Identity(view,addr(49));
        local.location_ready = true;
        local.anchor = player.names[Player::Neck];
        local.names = player.names;
        const auto saved = local_view;
        assert(!local.Tilt(view,local.actor,0.,true));
        const auto frame = [&](double yaw, double distance = 15.) {
            const Player::Vec eye{100,200,75+distance};
            std::memcpy(local_view.data()+112,&eye,sizeof(eye));
            std::memcpy(local_view.data()+144,&yaw,sizeof(yaw));
            assert(local.ApplyView(view,manager_address,manager_address+112,{},.016f));
            return capture::At<double>(local_view.data(),144);
        };
        const auto mesh_yaw = [&] {
            double value = 0;
            assert(Read(addr(34)+328,&value,sizeof(value)));
            return value;
        };
        // At rest every extra degree past the stop turns the body. Reverse
        // immediately, then enter W or S without a camera or movement snap.
        for (const double sign : {-1.,1.}) {
            for (const double direction : {-1.,1.}) {
                assert(local.Detach(view));
                rotation[1] = 0.;
                f.Put(addr(31)+184,Player::Vec{});
                for (int i = 0; i <= 850; ++i) {
                    const double raw = std::remainder(sign*i,360.);
                    assert(frame(raw) == raw);
                    assert(std::abs(std::remainder(raw-mesh_yaw()-90.,360.) - sign*std::min(i,85)) < .01);
                }
                const double yaw = sign*129.;
                assert(frame(yaw) == yaw && mesh_yaw() == sign*45.-90.);
                assert(local.look.last_side == sign*84.);
                // Looking past the shoulder already turned the visual body.
                // Jumping may turn the capsule and briefly leave normal motion.
                normal = false;
                f.Put(addr(36)+296,Player::Vec{0,80,440});
                for (auto state : {bindings.jump_state, bindings.fall_state}) {
                    special = state;
                    rotation[1] = state == bindings.jump_state ? yaw : -yaw;
                    assert(frame(yaw) == yaw && local.look.last_side == sign*84.);
                    assert(std::abs(std::remainder(rotation[1]+mesh_yaw()+90.-sign*45.,360.)) < .01);
                }
                special = 0;
                f.Put(addr(37)+344,bindings.falling_mode);
                for (int i = 0; i < 10; ++i) {
                    rotation[1] += 3.;
                    assert(frame(yaw) == yaw && local.look.last_side == sign*84.);
                    assert(std::abs(std::remainder(rotation[1]+mesh_yaw()+90.-sign*45.,360.)) < .01);
                }
                f.Put(addr(37)+344,uint8_t{0});
                f.Put(addr(36)+296,Player::Vec{});
                rotation[1] = 0.;
                assert(frame(yaw) == yaw && mesh_yaw() == sign*45.-90.);
                normal = true;
                const double r = yaw * silverpalace::camera::FirstPerson::radians;
                const Player::Vec travel{direction*std::cos(r),direction*std::sin(r),0.};
                f.Put(addr(31)+184,travel);
                rotation[1] = std::remainder(yaw+(direction < 0 ? 180. : 0.),360.);
                double previous = sign*84.;
                for (int i = 0; i < 30; ++i) {
                    assert(frame(yaw) == yaw);
                    const auto side = std::remainder(yaw-rotation[1]-mesh_yaw()-90.,360.);
                    assert(std::abs(side) <= std::abs(previous) && std::abs(side-previous) < 10.);
                    previous = side;
                }
                assert(std::abs(previous) < .01);
            }
        }
        assert(local.Detach(view));
        rotation[1] = 0.;
        f.Put(addr(31)+184,Player::Vec{});
        turns = 0;
        // Simulate the authored 90/180 degree turn on top of a changing
        // capsule. The visual rotation must not feed back into the next sample.
        local.movement.left = 10001;
        local.movement.right = 10002;
        // Brief gaps between taps must not expose the native turn, restart
        // the shoulder blend or follow a stale, opposite braking velocity.
        rotation[1] = 90.;
        double previous_torso = 0.;
        for (int i = 0; i < 60; ++i) {
            normal = i % 4 < 2;
            pose = normal ? 0. : -90.;
            f.Put(addr(31)+184,Player::Vec{0., normal ? 1. : 0., 0.});
            f.Put(addr(36)+296,Player::Vec{0.,-80.,0.});
            assert(frame(0.) == 0.);
            const double visible = std::remainder(rotation[1]+mesh_yaw()+90.+pose,360.);
            assert(visible >= previous_torso - .01 && visible - previous_torso < 5.);
            previous_torso = visible;
        }
        assert(std::abs(previous_torso - 45.) < .01);
        pose = 0.;
        normal = true;
        // Repeat after the steady-state pose sampler has gone idle.
        f.Put(addr(31)+184,Player::Vec{0.,1.,0.});
        for (int i = 0; i < 50; ++i) frame(0.);
        assert(local.movement.pivot == 0.);
        pose = -90.;
        f.Put(addr(31)+184,Player::Vec{});
        frame(0.);
        assert(std::abs(rotation[1]+mesh_yaw()+90.+pose-45.) < .01);
        pose = 0.;
        f.Put(addr(31)+184,Player::Vec{});
        f.Put(addr(36)+296,Player::Vec{});
        for (int i = 0; i < 24; ++i) {
            frame(0.);
            const double visible = std::remainder(rotation[1]+mesh_yaw()+90.,360.);
            assert(visible <= previous_torso + .01 && previous_torso - visible < 5.);
            previous_torso = visible;
        }
        assert(std::abs(previous_torso) < .01 && local.Detach(view));
        local.gameplay_until = 0;
        local.look = {};
        f.Put(addr(31)+184,Player::Vec{});
        std::copy(saved.begin(),saved.end(),local_view.begin());
        rotation[1] = 0.;
        // Strafe, stop facing forward, then jump without directional input.
        // The airborne animation can turn inside the mesh even if the pawn
        // is still facing sideways, or reset the mesh during a half-turn.
        for (const double sign : {-1.,1.}) {
            assert(frame(0.) == 0.);
            rotation[1] = sign*90.;
            f.Put(addr(31)+184,Player::Vec{0.,sign,0.});
            for (int i = 0; i < 30; ++i) frame(0.);
            f.Put(addr(31)+184,Player::Vec{});
            for (int i = 0; i < 50; ++i) frame(0.);
            assert(std::abs(rotation[1]+mesh_yaw()+90.) < .01);
            normal = false;
            special = bindings.jump_state;
            for (int i = 0; i < 52; ++i) {
                if (i == 4) {
                    f.Put(addr(37)+344,bindings.falling_mode);
                    special = 0;
                }
                if (i == 7) f.Put(addr(34)+328,-90.);
                rotation[1] = sign*(i < 9 ? 90. : 180.);
                pose = sign*(i < 6 ? -90. : 180.);
                assert(frame(0.) == 0.);
                assert(std::abs(std::remainder(rotation[1]+mesh_yaw()+90.+pose,360.)) < .01);
            }
            f.Put(addr(37)+344,uint8_t{0});
            for (int i = 0; i < 16; ++i) {
                normal = i >= 3;
                pose = i < 6 ? sign*180. : 0.;
                assert(frame(0.) == 0.);
                assert(std::abs(std::remainder(rotation[1]+mesh_yaw()+90.+pose,360.)) < .01);
            }
            rotation[1] = 0.;
            assert(local.Detach(view));
        }
        // A running jump carries its shoulder through the air. Landing
        // directly into the opposite strafe retargets from the live pose.
        rotation[1] = -90.;
        f.Put(addr(31)+184,Player::Vec{0.,-1.,0.});
        for (int i=0; i<32; ++i) frame(0.);
        special = bindings.jump_state;
        normal = false;
        for (int i=0; i<22; ++i) {
            pose = i < 10 ? 180. : 0.;
            rotation[1] = 90.;
            assert(frame(0.) == 0.);
            assert(std::abs(std::remainder(rotation[1]+mesh_yaw()+90.+pose+45.,360.)) < .01);
        }
        special = 0;
        f.Put(addr(31)+184,Player::Vec{0.,1.,0.});
        double last = -45.;
        for (int i=0; i<32; ++i) {
            normal = i >= 3;
            assert(frame(0.) == 0.);
            const double visible = std::remainder(rotation[1]+mesh_yaw()+90.,360.);
            assert(visible >= last - .01 && visible - last < 6.);
            last = visible;
        }
        assert(std::abs(last-45.) < .01 && local.Detach(view));
        rotation[1] = 0.;
        // Going straight into a reversal or strafe can produce a delayed
        // turn in the pose. Only the gradual shoulder adjustment may show.
        for (double direction : {180., -90., 90.}) {
            f.Put(addr(31)+184,Player::Vec{1.,0.,0.});
            for (int i = 0; i < 45; ++i) frame(0.);
            double previous = 0.;
            for (int i = 0; i < 72; ++i) {
                const double target = i < 36 ? direction : 0.;
                // Simulate the movement vector arriving a frame late.
                const auto r = (i >= 1 && i <= 36 ? direction : 0.) * silverpalace::camera::FirstPerson::radians;
                f.Put(addr(31)+184,Player::Vec{std::cos(r),std::sin(r),0.});
                rotation[1] = target;
                pose = i < 8 ? -direction : i >= 36 && i < 44 ? direction : 0.;
                assert(frame(0.) == 0.);
                const auto visible = std::remainder(rotation[1]+mesh_yaw()+90.+pose,360.);
                assert(std::abs(visible - previous) < 4.);
                previous = visible;
            }
            assert(std::abs(previous) < .01 && local.Detach(view));
        }
        f.Put(addr(31)+184,Player::Vec{});
        turns = 0;
        for (double start : {90.,-90.,180.,-180.}) {
            assert(frame(0.) == 0.);
            rotation[1] = start;
            const double r = start*silverpalace::camera::FirstPerson::radians;
            f.Put(addr(31)+184,Player::Vec{std::cos(r),std::sin(r),0.});
            for (int i = 0; i < 12; ++i) {
                pose = (i < 9 ? -start : 0.);
                assert(frame(0.) == 0.);
                const double visible = rotation[1]+mesh_yaw()+90.+pose;
                assert(std::abs(std::remainder(visible-local.movement.shoulder.angle,360.)) < .01);
            }
            assert(local.Detach(view));
            f.Put(addr(31)+184,Player::Vec{});
            rotation[1] = 0.;
        }
        turns = 0;
        // Feed the rendered yaw back as input. The capsule turns toward
        // travel every frame, but the animated mesh must face independently.
        local.look = {};
        assert(frame(0.) == 0.);
        for (auto [travel, torso] : {std::pair{-90.,-45.}, {90.,45.}, {180.,0.},
                                    {-135.,45.}, {135.,-45.}, {-45.,-45.}, {45.,45.}}) {
            const double angle = travel * silverpalace::camera::FirstPerson::radians;
            f.Put(addr(31)+184,Player::Vec{std::cos(angle),std::sin(angle),0.});
            double yaw = 0.;
            for (int i = 0; i < 120; ++i) {
                rotation[1] = std::remainder(yaw + travel,360.);
                yaw = frame(yaw);
                assert(yaw == 0. && rotation[1] == travel);
                if (i >= 25) assert(std::abs(std::remainder(rotation[1]+mesh_yaw()+90.-torso,360.)) < .01);
            }
        }
        // Once settled, an unchanged pose does not need another setter call.
        assert(turns > 0 && turns < 7*26);
        const auto settled_turns = turns;
        const auto settled = samples;
        frame(0.);
        assert(samples == settled+1 && turns == settled_turns);
        f.Put(addr(31)+184,Player::Vec{-1.,0.,0.});
        rotation[1] = 180.;
        for (int i = 0; i < 20; ++i) frame(0.);
        assert(mesh_yaw() == 90.);
        assert(frame(115.) == 115.);
        assert(local.Detach(view) && mesh_yaw() == -90.);
        // Backpedal across the world yaw seam and keep dragging past each
        // shoulder. Neither the capsule nor a hidden native orbit can spin us.
        for (const double sign : {-1., 1.}) {
            const double start = sign * 170.;
            rotation[1] = start;
            f.Put(addr(31)+184,Player::Vec{});
            assert(frame(start) == start);
            for (int i = 0; i <= 420; ++i) {
                const double raw = std::remainder(start + sign*i, 360.);
                rotation[1] = std::remainder(raw + 180., 360.);
                const double r = rotation[1] * silverpalace::camera::FirstPerson::radians;
                f.Put(addr(31)+184,Player::Vec{std::cos(r),std::sin(r),0.});
                const auto shown = frame(raw);
                assert(shown == raw);
                assert(std::abs(std::remainder(rotation[1]+mesh_yaw()+90.-shown,360.)) < .01);
            }
            assert(local.Detach(view) && mesh_yaw() == -90.);
        }
        rotation[1] = 0.;
        f.Put(addr(31)+184,Player::Vec{});
        assert(frame(0.) == 0.);
        mode = 2; // The player actually aims.
        f.Put(addr(31)+184,Player::Vec{1.,0.,0.});
        const auto prior = turns;
        assert(frame(110.) == 85.);
        mode = 3;
        assert(frame(120.) == 85.);
        mode = 1;
        normal = false;
        assert(frame(140.) == 85.);
        normal = true;
        assert(frame(150.,300.) == 85.);
        local.movement.tps = 0;
        assert(frame(175.) == 85. && turns == prior);
        local.movement.tps = 1;
        f.Put(addr(31)+184,Player::Vec{});
        assert(local.Detach(view));
        f.Put(addr(36)+296,Player::Vec{0,80,0});
        rotation[1] = 90.;
        for (int i = 0; i < 22; ++i) assert(frame(0.) == 0.);
        assert(mesh_yaw() == -135.);
        f.Put(addr(36)+296,Player::Vec{});
        // Hold forward after the capsule stops sideways. On native aim,
        // restore our visual correction without changing gameplay state.
        for (int i = 0; i < 22; ++i) assert(frame(0.) == 0.);
        assert(mesh_yaw() == -180.);
        mode = 2;
        frame(0.);
        assert(mesh_yaw() == -90.);
        mode = 1;
        // A subsequent change made by the game belongs to the game.
        assert(local.MeshYaw(view,45.));
        f.Put(addr(34)+328,-76.);
        assert(local.Detach(view) && mesh_yaw() == -76.);
        f.Put(addr(34)+328,-90.);
        f.Put(addr(36)+272,Player::Vec{0,0,1});
        assert(!local.Travel(view,.016));
        f.Put(addr(36)+272,Player::Vec{1000,0,1});
        assert(!local.Travel(view,.016));
        f.Put(addr(36)+272,Player::Vec{999,0,1});
        assert(local.Travel(view,.016) == 180.);
        f.Put(addr(36)+272,Player::Vec{});
        rotation[1] = 0.;
        local.look = {};
        const auto before_hook = turns;
        // An unrelated action alone does not authorize a camera correction.
        special = 6;
        frame(0.,300.);
        assert(capture::At<double>(local_view.data(),128) == 375.);
        special = bindings.hook_state;
        assert(frame(130.,300.) == 85.);
        local.look = {};
        for (neck_x = 100.; neck_x < 400.; neck_x += 10.) {
            assert(frame(0.,300.) == 0. && turns == before_hook);
            assert(std::abs(capture::At<double>(local_view.data(),112) - neck_x - 3.6) < .001);
            assert(capture::At<double>(local_view.data(),128) == 79.);
        }
        special = 0;
        frame(0.,300.);
        assert(capture::At<double>(local_view.data(),128) == 79.);
        for (int i = 0; i < 65; ++i) frame(0.,300.);
        assert(!local.movement.landing && capture::At<double>(local_view.data(),128) == 375.);
        local.gameplay_until = GetTickCount64() + 60000;
        // Test the actual incoming camera endpoint during the hook blend.
        const auto pending_hook = [&](int index) {
            const auto actor = addr(index);
            const Player::Vec pullback{330.,200.,300.};
            std::memcpy(local_view.data()+208,&actor,sizeof(actor));
            std::memcpy(local_view.data()+224,&pullback,sizeof(pullback));
            return local.ApplyView(view,manager_address,manager_address+224,{},.016f);
        };
        neck_x = 100.;
        special = bindings.hook_state;
        assert(!pending_hook(80) && capture::At<double>(local_view.data(),224) == 330.);
        local.BindViewBody(view);
        assert(pending_hook(79) && capture::At<double>(local_view.data(),224) == 103.6);
        assert(capture::At<float>(local_view.data(),280) == 0.f);
        assert(!pending_hook(80) && capture::At<float>(local_view.data(),280) == 0.f);
        assert(pending_hook(82) && capture::At<double>(local_view.data(),224) == 103.6);
        local.ReleaseViewBody();
        assert(capture::At<float>(local_view.data(),280) == 0.f);
        for (auto state : {bindings.hook_state, bindings.ascent_state, bindings.descent_state}) {
            special = state;
            neck_x = 100.;
            frame(0.,300.);
            assert(capture::At<double>(local_view.data(),128) == 79.);
            special = 0;
            // Restart motion after landing, beyond the old handoff timeout.
            f.Put(addr(31)+184,Player::Vec{1.,0.,0.});
            for (int i = 0; i < 80; ++i) {
                neck_x += 2.;
                frame(0.,300.);
                assert(std::abs(capture::At<double>(local_view.data(),112) - neck_x - 3.6) < .001);
                assert(capture::At<double>(local_view.data(),128) == 79.);
            }
        }
        // A one-frame lunge can precede the camera's native socket update.
        f.Put(addr(31)+184,Player::Vec{});
        neck_x = 130.;
        frame(0.);
        assert(std::abs(capture::At<double>(local_view.data(),112) - 133.6) < .001);
        // The running animation can lean forward again while the native
        // camera and source mesh are stationary. Track even small offsets.
        f.Put(addr(34)+352,capture::Array{addr(127)+128,1,1});
        f.Put(addr(127)+128,addr(126));
        local.body_ready = true;
        local.BindViewBody(view);
        assert(local.view_pose.address == addr(126));
        neck_x = 100.;
        for (double lean : {0.,1.,4.,11.,17.,12.,6.,2.,0.}) {
            rendered_x = 100.+lean;
            frame(0.);
            assert(std::abs(capture::At<double>(local_view.data(),112)-rendered_x-3.6) < .001);
        }
        local.ReleaseViewBody();
        assert(!local.view_pose.address);
        f.Put(addr(34)+352,capture::Array{});
        neck_x = 130.;
        local.gameplay_until = 0;
        frame(0.,300.);
        assert(capture::At<double>(local_view.data(),128) == 375.);
        std::copy(saved.begin(),saved.end(),local_view.begin());
    }
    const auto target = [&](int index) {
        const auto actor = addr(index);
        std::memcpy(local_view.data()+96,&actor,sizeof(actor));
    };
    for (int index : {79,82,31}) {
        target(index);
        const auto before = local_view;
        assert(!player.Tilt(view,player.actor,-15.) && local_view==before);
        const auto apply = [&] { return player.pitch.Apply(view,manager_address,manager_address+112); };
        assert(!player.pitch.Apply(view,manager_address,manager_address+128));
        assert(!player.pitch.Apply(view,addr(79),manager_address+112));
        target(80);
        assert(!apply());
        target(index);
        assert(apply() && capture::At<double>(local_view.data(),136)==-3.);
        for (size_t i=0; i<before.size(); ++i)
            if (i<136 || i>=144) assert(before[i]==local_view[i]);
        // The game computes a fresh pose each frame. Disabling tilt leaves
        // the next native output untouched without replaying an older frame.
        const double next = 26.;
        std::memcpy(local_view.data()+136,&next,8);
        assert(apply() && capture::At<double>(local_view.data(),136)==11.);
        std::memcpy(local_view.data()+136,&next,8);
        assert(!player.Tilt(view,player.actor,0.) && !apply());
        assert(capture::At<double>(local_view.data(),136)==26.);
        std::copy(before.begin(),before.end(),local_view.begin());
    }
    target(80);
    assert(player.Tilt(view,player.actor,10.) && !player.pitch.address);
    target(82);
    for (int i : {180,188,196}) {
        f.Put(addr(30)+i,int32_t{2});
        assert(player.Tilt(view,player.actor,10.) && !player.pitch.address);
        f.Put(addr(30)+i,int32_t{1});
    }
    {
        silverpalace::camera::Transition blend;
        const auto saved = local_view;
        const auto write_pose = [&](double x, double pitch, float fov) {
            std::memcpy(local_view.data()+112,&x,8);
            std::memcpy(local_view.data()+136,&pitch,8);
            std::memcpy(local_view.data()+160,&fov,4);
        };
        const auto value = [&](int offset) { return capture::At<double>(local_view.data(),offset); };
        const auto apply = [&](float dt) { blend.Apply(view,manager_address,manager_address+112,dt); };
        target(79);
        write_pose(100.,5.,90.f);
        assert(!player.Tilt(view,player.actor,0.,true) && blend.Begin(view,player.pitch));
        write_pose(300.,25.,70.f);
        const auto before = local_view;
        blend.Apply(view,manager_address,manager_address+128,.14f);
        assert(local_view==before && !blend.started);
        apply(.14f);
        assert(std::abs(value(112)-200.)<.001 && std::abs(value(136)-15.)<.001);
        assert(std::abs(capture::At<float>(local_view.data(),160)-80.f)<.001f);
        for (size_t j=0; j<local_view.size(); ++j)
            if (j<112 || (j>=144 && j<160) || j>=164) assert(before[j]==local_view[j]);
        write_pose(340.,25.,70.f);
        apply(.07f); // Live rider movement is added to the blend.
        assert(std::abs(value(112)-308.75)<.001);
        assert(blend.Begin(view,player.pitch)); // Reverse mid-transition from the displayed pose.
        write_pose(100.,5.,90.f);
        apply(.01f);
        assert(value(112)>305. && value(112)<309.);
        for (int i=0;i<30;++i) { write_pose(100.,5.,90.f); apply(.01f); }
        assert(!blend.Active() && value(112)==100. && value(136)==5.);
        assert(blend.Begin(view,player.pitch));
        target(80);
        write_pose(500.,-12.,100.f);
        apply(.02f);
        assert(!blend.Active() && value(112)==500. && value(136)==-12.);
        target(79);
        assert(blend.Begin(view,player.pitch));
        write_pose(5000.,5.,90.f);
        apply(.02f);
        assert(!blend.Active() && value(112)==5000.);
        for (int fps : {30,60,120}) {
            write_pose(100.,5.,90.f);
            assert(blend.Begin(view,player.pitch));
            for (int i=0; i<fps/10; ++i) {
                write_pose(300.,25.,70.f);
                apply(1.f/fps);
            }
            assert(std::abs(value(112)-158.309)<.01);
        }
        write_pose(300.,25.,70.f);
        apply(0.f);
        assert(!blend.Active() && value(112)==300.);
        // The frontal and both shoulder views, including wraparound at the
        // back and crossing the horizon from either vertical stop.
        const auto angle = [&](double yaw, double pitch) {
            write_pose(300.,pitch,90.f);
            std::memcpy(local_view.data()+144,&yaw,8);
        };
        for (const auto start : {-180., -120., -90., 0., 90., 120., 180.}) {
            for (const double up : {-1.,1.}) {
                angle(start,up*89.);
                assert(blend.Begin(view,player.pitch));
                double previous = start;
                for (int i = 0; i < 60; ++i) {
                    angle(0.,-up*73.);
                    apply(.01f);
                    assert(std::abs(value(144)-previous) < 7.);
                    assert(std::abs(value(144)) <= std::abs(previous)+.001);
                    previous = value(144);
                    if (i == 0) assert(std::abs(value(136)-up*89.) < 1.);
                }
                assert(!blend.Active() && previous == 0. && value(136) == -up*73.);
            }
        }
        angle(179.,0.);
        assert(blend.Begin(view,player.pitch));
        angle(-179.,0.);
        apply(.14f);
        assert(std::abs(std::abs(value(144))-180.) < .001);
        std::copy(saved.begin(),saved.end(),local_view.begin());
    }
    // Keep the rider eye position but leave every mounted view angle native.
    {
        silverpalace::engine::Bindings riding{};
        riding.riding = {Fixture::base+0xb000+8*85};
        riding.current_character = {Fixture::base+0xb000+8*86};
        riding.horse = {Fixture::base+0xb000+8*87};
        static bool riding_now = true, detailed_now = false, horse_current = false;
        static double rider_x = 100.;
        const auto dispatch = +[](uintptr_t object, uintptr_t method, void* params) {
            if (method == Fixture::Address(98)) {
                assert(object == Fixture::Address(riding_now || detailed_now ? 88 : 31));
                const Player::Vec rotation{0.,90.,0.};
                std::memcpy(params,rotation.data(),sizeof(rotation));
                return;
            }
            if (method == Fixture::Address(49)) {
                assert(object == Fixture::Address(34));
                const Player::Vec head{rider_x,200,300};
                std::memcpy(static_cast<unsigned char*>(params)+8,head.data(),sizeof(head));
                return;
            }
            assert(object == Fixture::Address(84));
            if (method == Fixture::Address(85)) *static_cast<uint8_t*>(params) = riding_now;
            else if (method == Fixture::Address(96)) {
                auto* args = static_cast<uint8_t*>(params);
                args[0] = args[1] = 1;
                args[2] = detailed_now;
            } else *static_cast<uintptr_t*>(params) = Fixture::Address(method == Fixture::Address(86) && !horse_current ? 31 : 88);
        };
        assert(!Player::Riding(view,dispatch,{}).rider.address);
        Player rider;
        rider.mount = Player::Riding(view,dispatch,riding);
        assert(rider.mount.rider.address == addr(31) && rider.mount.horse.address == addr(88));
        rider.actor = rider.mount.rider;
        rider.actor_rotation = Player::Identity(view, addr(98));
        rider.body = Player::Identity(view, addr(34));
        rider.socket_location = Player::Identity(view, addr(49));
        rider.location_ready = true;
        rider.event = dispatch;
        rider.anchor = player.names[Player::Head];
        f.Put(addr(31)+144,uintptr_t{0});
        const auto saved = local_view;
        for (int index : {88,79,82,31}) {
            target(index);
            assert(!rider.Tilt(view,rider.actor,0.) && rider.Current(view));
            const auto update = [&] { return rider.ApplyView(view,manager_address,manager_address+112,{96},.016f); };
            const double yaw = 90.;
            std::memcpy(local_view.data()+144,&yaw,8);
            const auto before = local_view;
            assert(!rider.ApplyView(view,manager_address,manager_address+128,{96},.016f) && local_view == before);
            assert(update());
            assert(capture::At<double>(local_view.data(),112)==100.);
            assert(std::abs(capture::At<double>(local_view.data(),120)-203.6)<1.e-6);
            assert(capture::At<double>(local_view.data(),128)==304.);
            assert(capture::At<float>(local_view.data(),160)==96.f);
            for (size_t j=0; j<before.size(); ++j)
                if (j<112 || (j>=136 && j<160) || j>=164) assert(before[j]==local_view[j]);
            target(80);
            assert(!update() && !rider.Current(view));
        }
        assert(rider.Tilt(view,rider.actor,0.));
        target(79);
        assert(!rider.Tilt(view,rider.actor,0.));
        rider.BindViewBody(view);
        assert(rider.view_actor == "Hero" && rider.view_controller == "Controller");
        for (double yaw : {-180., -120., 0., 95., 210., 355.}) {
            Player::Vec rider_eye{};
            for (double pitch : {-89., 0., 90.}) {
                const Player::Vec native{pitch,yaw,-2.};
                std::memcpy(local_view.data()+136,&native,sizeof(native));
                assert(rider.ApplyView(view,manager_address,manager_address+112,{96},.016f));
                assert(capture::At<float>(local_view.data(),168) == capture::At<float>(saved.data(),168));
                if (pitch == -89.) rider_eye = capture::At<Player::Vec>(local_view.data(),112);
                else assert(capture::At<Player::Vec>(local_view.data(),112) == rider_eye);
                assert(std::memcmp(local_view.data()+136,&native,sizeof(native)) == 0);
                assert(!rider.movement.applied && !rider.movement.forward && !rider.look.output);
            }
        }
        rider.ReleaseViewBody();
        std::memcpy(local_view.data()+136,saved.data()+136,sizeof(Player::Vec));
        const double ahead = 90.;
        std::memcpy(local_view.data()+144,&ahead,8);
        const auto dismount = local_view;
        riding_now = false;
        assert(!rider.ApplyView(view,manager_address,manager_address+112,{96},.016f) && local_view == dismount);
        // The temporary pullback can occur before or after possession changes.
        const auto mounted = rider.mount;
        const auto bridge = [&] { return rider.ApplyView(view,manager_address,manager_address+112,{96,6,9},.08f,true); };
        const double pullback = -180.;
        target(31); // The controller handed back the view after the last tick.
        f.Put(addr(30)+148,int32_t{0}); // Neither pawn is possessed for one frame.
        std::memcpy(local_view.data()+112,&pullback,8);
        assert(bridge() && capture::At<double>(local_view.data(),112)==100. && rider.pitch.target == rider.actor);
        f.Put(addr(30)+148,int32_t{1});
        assert(capture::At<double>(local_view.data(),128)==304.);
        rider.mount = {};
        target(79);
        std::memcpy(local_view.data()+112,&pullback,8);
        assert(bridge() && capture::At<double>(local_view.data(),112)==100.);
        const float foot_fov = 90.f;
        for (double weight : {0., .5, 1.}) {
            rider_x = 100. + weight * 6.;
            const double near_eye = rider_x - 1.;
            std::memcpy(local_view.data()+112,&near_eye,8);
            std::memcpy(local_view.data()+160,&foot_fov,4);
            assert(bridge());
            assert(std::abs(capture::At<double>(local_view.data(),112) - (rider_x-weight)) < 1.e-6);
            assert(std::abs(capture::At<float>(local_view.data(),160) - (96.-6.*weight)) < 1.e-5);
        }
        rider_x = 100.;
        const double foot_step = rider_x - 16.;
        std::memcpy(local_view.data()+112,&foot_step,8);
        assert(bridge() && capture::At<double>(local_view.data(),112)==100. && !rider.handoff);
        // The incoming camera can already be in the blend while the active
        // target is the proxy. Reject unrelated incoming views.
        const auto incoming = [&](int index) {
            const auto actor = addr(index);
            std::memcpy(local_view.data()+208,&actor,8);
            std::memcpy(local_view.data()+224,&pullback,8);
            return rider.ApplyView(view,manager_address,manager_address+224,{96},.016f,true);
        };
        assert(!incoming(80) && capture::At<double>(local_view.data(),224) == pullback);
        assert(incoming(31) && capture::At<double>(local_view.data(),224) == 103.6);
        assert(incoming(79) && capture::At<float>(local_view.data(),272) == 96.f && !rider.handoff);
        std::memcpy(local_view.data()+112,&pullback,8);
        assert(bridge() && capture::At<double>(local_view.data(),112)==100. && !rider.handoff);
        target(80);
        assert(!bridge());
        target(79);
        rider.mount = mounted;
        assert(!Player::Riding(view,dispatch,riding).rider.address);
        // Vehicle possession can change the current character and clear the camera's role cache.
        f.Put(addr(30)+372,int32_t{0});
        riding.riding_detail = {Fixture::base+0xb000+8*96};
        detailed_now = horse_current = true;
        rider.mount = Player::Riding(view,dispatch,riding);
        assert(rider.mount.detailed && rider.mount.rider == rider.actor && rider.mount.horse.address == addr(88));
        assert(rider.ApplyView(view,manager_address,manager_address+112,{96},.016f));
        f.Put(addr(30)+144,int32_t{88});
        Player pending;
        pending.mount = Player::Riding(view,dispatch,riding);
        assert(!pending.mount.rider.address && pending.Bind(view, {}) && !pending.actor.address);
        assert(pending.NeedsPlayerRefresh() && !pending.NeedsPlayerRefresh());
        view.RefreshPlayerObjects(refreshed);
        f.Put(addr(36)+240,addr(97));
        assert(Player::Riding(view,dispatch,riding).rider == rider.actor);
        f.Put(addr(36)+240,addr(38));
        assert(!Player::Riding(view,dispatch,riding).rider.address);
        f.Put(addr(36)+240,uintptr_t{0});
        f.Put(addr(30)+144,int32_t{31});
        detailed_now = horse_current = false;
        assert(!rider.ApplyView(view,manager_address,manager_address+112,{96},.016f));
        assert(!Player::Riding(view,dispatch,riding).rider.address);
        f.Put(addr(30)+372,int32_t{1});
        std::copy(saved.begin(),saved.end(),local_view.begin());
        f.Put(addr(31)+144,addr(75));
    }
    target(31);
    player.proxy = Player::Identity(view, addr(32));
    Player::ThirdProfile sprint{};
    sprint.sprint = true;
    assert(!player.Attach(view, {}, &sprint)); // Sprint entry is not allocated yet.
    f.Put(addr(32)+144,uint32_t{63});
    assert(player.Attach(view, {}, &sprint) && player.edits.size()==1);
    assert(!profiles[20] && !profiles[21] && profiles[56] == original[56]);
    for (size_t i = 0; i < original.size(); ++i)
        if (i != 20 && i != 21 && i != 58) assert(profiles[i] == original[i]);
    assert(player.Current(view));
    profiles[20] = 1;
    assert(!player.Current(view));
    profiles[20] = 0;
    profiles[21] = 1;
    assert(!player.Current(view));
    assert(player.Detach(view) && profiles == original);
    player.anchor = f.Name("soc_cm_head");
    assert(!player.Attach(view)); // A camera helper is not the head.
    player.anchor = player.names[Player::Head];
    f.Put(addr(32)+144,uint32_t{29}); // An unoccupied slot still contains stale bytes.
    assert(!player.Attach(view) && player.edits.empty());
    f.Put(addr(32)+144,uint32_t{63});
    // The battle socket profiles must also stay untouched before the handoff.
    assert(player.Attach(view, {.native_combat=true}) && player.edits.size()==4 && player.Current(view));
    assert(profiles[1] == player.anchor && profiles[5] == player.anchor);
    for (int i = 8; i < 16; ++i) assert(profiles[i] == original[i]);
    assert(player.Detach(view) && profiles == original);
    assert(player.Attach(view) && player.edits.size()==6 && !profiles[20] && !profiles[21]);
    assert(profiles[56] == 1 && profiles[57] == player.anchor);
    const auto* rates = reinterpret_cast<const unsigned char*>(&profiles[58]);
    assert(capture::At<float>(rates,0) == Player::ramp_in
        && capture::At<float>(rates,4) == Player::ramp_out);
    assert(!profiles[33] && player.Current(view));
    for (int i : {22,34,45}) {
        const auto* values = reinterpret_cast<const unsigned char*>(&profiles[i]);
        assert(capture::At<float>(values,0)==0 && capture::At<float>(values,4)==90);
        assert(std::abs(capture::At<double>(values,56)-3.6)<1e-6 && capture::At<double>(values,8)==0 && !profiles[i+10]);
        assert(capture::At<double>(values,24)==0 && capture::At<double>(values,72)==4);
    }
    profiles[21] = 1;
    profiles[34] = original[34];
    assert(player.Current(view));
    profiles[21] = 0;
    assert(player.Current(view));
    profiles[45] = 123; // Preserve a game-side change to the mid profile on detach.
    for (int i = 0; i < 4; ++i) assert(profiles[i*4] == 1 && profiles[i*4+1] == player.anchor);
    assert(!profiles[16] && !profiles[17]);
    profiles[5] = 123; // The game has retargeted one state.
    assert(player.Detach(view) && profiles[21] == 1 && profiles[5] == 123 && profiles[4] == 1);
    for (int i : {0,2,3}) assert(!profiles[i*4] && !profiles[i*4+1]);
    for (int i = 20; i < 59; ++i) assert(profiles[i] == (i == 45 ? 123 : original[i]));

    // The office switches to a separate ECS_NONE profile on the same pawn.
    assert(player.Attach(view));
    f.Put(addr(32)+144,uint32_t{127});
    assert(!player.Current(view) && player.Detach(view));
    const auto outside = profiles;
    assert(player.Attach(view, {98}) && player.Current(view));
    assert(profiles[60] == 1 && profiles[61] == player.anchor && !profiles[72]);
    const auto* indoor = reinterpret_cast<const unsigned char*>(&profiles[62]);
    assert(capture::At<float>(indoor,0)==0 && capture::At<float>(indoor,4)==98);
    assert(player.Detach(view) && profiles == outside);
    assert(player.Attach(view));
    profiles[62] = original[62];
    assert(!player.Current(view) && player.Detach(view) && profiles == outside);
    assert(player.Attach(view, {}, &sprint) && profiles[62] == original[62] && !profiles[60]);
    assert(player.Detach(view) && profiles == outside);

    player.avatar = Player::Identity(view,addr(33));
    player.body = Player::Identity(view,addr(34));
    player.socket_location = Player::Identity(view,addr(49));
    player.exists = Player::Identity(view,addr(53));
    player.anchor = player.names[Player::Head];
    player.location_ready = true;
    static double scale = 1;
    static bool eyes_present = true, tip_present = true, corners = false, collapsed = false, trailing = false;
    static bool leaning = false, neck_present = true;
    player.event = +[](uintptr_t object, uintptr_t method, void* args) {
        if (method == Fixture::Address(98)) {
            assert(object == Fixture::Address(31));
            *static_cast<Player::Vec*>(args) = {0,0,0};
            return;
        }
        assert(object == Fixture::Address(34));
        auto* p = static_cast<unsigned char*>(args);
        const auto key = capture::At<uint64_t>(p,0);
        const bool left = key == active->Name("eyeBall_l"), right = key == active->Name("eyeBall_r");
        const bool tip = key == active->Name("head_tip_end");
        const bool inner_left = key == active->Name("insideeye_l"), inner_right = key == active->Name("insideeye_r");
        if (method == Fixture::Address(53)) {
            p[8] = (inner_left || inner_right) ? corners : (left || right) ? eyes_present : !tip || tip_present;
            if (key == active->Name("neck_01")) p[8] = neck_present;
            return;
        }
        assert(method == Fixture::Address(49));
        Player::Vec point{100,200,75};
        if (corners && (inner_left || inner_right)) {
            if (!collapsed) point = {108.19,200+(inner_left ? -1.72 : 1.72),80.03};
        } else if (corners && (left || right)) {
            point = {104.12,200+(left ? -2.763 : 2.763),81.07};
        } else if (tip) point[2] += (corners ? 20.894 : 14)*scale;
        else if (key == active->Name("neck_01")) { point[2] -= 9*scale; if (leaning) point[0] += 7; }
        else if (left || right) {
            point[0] += 4*scale;
            point[1] += (left ? -3 : 3)*scale;
            point[2] += 5*scale;
        }
        if (trailing && key == active->Name("head")) point[0] -= 34;
        std::memcpy(p+8,point.data(),sizeof(point));
    };
    // Refit on a character swap without compounding clearance or changing FOV.
    for (double ratio : {1., .75, 1.25, 1.}) {
        scale = ratio;
        player.FitEyes(view,&eyes);
        assert(eyes.fov == 96 && eyes.forward == 7*ratio && eyes.height == 5*ratio);
    }
    // A wide face with recessed eye pivots. Calibration is independent of
    // motion. Apply only the measured offset above the head, not the capsule height.
    corners = true;
    player.FitEyes(view,&eyes);
    assert(std::abs(eyes.forward - 9.05) < .001 && std::abs(eyes.height - 6.07) < .001 && eyes.fov == 96);
    profiles = original;
    assert(player.Attach(view,eyes) && player.Current(view));
    assert(profiles[57] == player.anchor && profiles[56] == 1);
    for (int i = 0; i < 4; ++i) assert(profiles[i*4] == 1 && profiles[i*4+1] == player.anchor);
    collapsed = true;
    assert(player.Current(view));
    assert(player.Detach(view) && profiles == original);
    collapsed = false; // Refit on a new activation.
    player.FitCamera(view,&eyes);
    assert(player.anchor == player.names[Player::Neck] && std::abs(eyes.height - 15.07) < .001);
    {
        const auto saved = local_view;
        assert(player.collar && player.actor_rotation.address);
        assert(!player.Tilt(view,player.actor,0.,true) && player.pitch.aspect == manager_address+164);
        const Player::Vec eye{106,200,81}, rotation{-85,125,4};
        const float fov = 90, aspect = 16.f/9.f;
        std::memcpy(local_view.data()+112,&eye,sizeof(eye));
        std::memcpy(local_view.data()+160,&fov,sizeof(fov));
        std::memcpy(local_view.data()+164,&aspect,sizeof(aspect));
        const auto apply = [&] {
            std::memcpy(local_view.data()+136,&rotation,sizeof(rotation));
            assert(player.ApplyView(view,manager_address,manager_address+112,eyes,.016f));
            assert(capture::At<double>(local_view.data(),144) == 85.);
            assert(capture::At<double>(local_view.data(),152) == 4.);
            assert(!std::memcmp(local_view.data()+112,&eye,sizeof(eye)) && capture::At<float>(local_view.data(),160)==fov);
            return capture::At<double>(local_view.data(),136);
        };
        const auto standing = apply();
        leaning = true;
        assert(std::abs(apply()-standing) < 1. && standing <= -53.);
        leaning = false;
        const double distant = -180.;
        std::memcpy(local_view.data()+112,&distant,8);
        std::memcpy(local_view.data()+136,&rotation,sizeof(rotation));
        const auto sequence = local_view;
        assert(!player.ApplyView(view,manager_address,manager_address+112,eyes,.016f) && local_view == sequence);
        target(80);
        const auto other_view = local_view;
        assert(!player.ApplyView(view,manager_address,manager_address+112,eyes,.016f) && local_view == other_view);
        std::copy(saved.begin(),saved.end(),local_view.begin());
    }
    {
        const auto saved = local_view;
        auto local = player;
        local.look = {};
        assert(!local.Tilt(view,local.actor,0.,true));
        local.BindViewBody(view);
        assert(local.view_actor == "Hero" && local.view_controller == "Controller");
        local.body_ready = true;
        const float native_near = 6.25f;
        std::memcpy(local_view.data()+168,&native_near,sizeof(native_near));
        local.gameplay_until = GetTickCount64() + 60000;
        const Player::Vec eye{100+eyes.forward*.60,200,66+eyes.height};
        const float fov = 90.f;
        std::memcpy(local_view.data()+160,&fov,sizeof(fov));
        const auto apply = [&](double pitch) {
            const Player::Vec rotation{pitch,0,0};
            std::memcpy(local_view.data()+112,&eye,sizeof(eye));
            std::memcpy(local_view.data()+136,&rotation,sizeof(rotation));
            assert(local.ApplyView(view,manager_address,manager_address+112,eyes,.016f));
            assert(capture::At<Player::Vec>(local_view.data(),112) == eye);
            assert(capture::At<float>(local_view.data(),160) == fov && capture::At<double>(local_view.data(),144) == 0.);
            assert(capture::At<float>(local_view.data(),168) == native_near);
        };
        for (double angle : {0., -20., -40., -65., -65., 89.9, 0.}) {
            apply(angle);
            assert(capture::At<double>(local_view.data(),136) == angle);
        }
        target(80);
        assert(!local.ApplyView(view,manager_address,manager_address+112,eyes,.016f));
        local.BindViewBody(view);
        assert(local.view_actor.empty() && !local.body_ready);
        target(31);
        local.BindViewBody(view);
        assert(local.Restore(view) && local.view_actor.empty() && local.view_controller.empty());
        assert(capture::At<float>(local_view.data(),168) == native_near);
        std::copy(saved.begin(),saved.end(),local_view.begin());
    }
    assert(player.Attach(view,eyes));
    // The first stride must not require a second attachment, even if the head trails.
    trailing = true;
    assert(player.Current(view) && profiles[57] == player.names[Player::Neck]);
    assert(player.Detach(view) && profiles == original);
    eyes = {};
    eyes.fov = 102;
    player.FitCamera(view,&eyes);
    assert(player.anchor == player.names[Player::Neck] && std::abs(eyes.height - 15.07) < .001);
    assert(std::abs(eyes.forward - 9.05) < .001 && eyes.fov == 102);
    assert(player.Attach(view,eyes) && player.Current(view) && profiles[57] == player.names[Player::Neck]);
    assert(player.Detach(view) && profiles == original);
    trailing = false;
    eyes.fov = 96;
    neck_present = false;
    ++player.fitted_body.serial;
    player.FitCamera(view,&eyes);
    assert(!player.collar && !player.neck_fit && player.anchor == player.names[Player::Head]);
    assert(std::abs(eyes.height - 6.07) < .001);
    neck_present = true;
    corners = false;
    tip_present = false;
    player.FitEyes(view,&eyes);
    assert(eyes.forward == 7);
    eyes_present = false;
    scale = .75;
    player.FitEyes(view,&eyes);
    assert(eyes.fov == 96 && eyes.forward == 4.5 && eyes.height == 3);
    player.FitCamera(view,&eyes);
    assert(player.anchor == player.names[Player::Neck] && eyes.height == 9.75 && eyes.forward == 4.5);
    camera_bindings.component_by_class = {addr(93)};
    player.anchor = player.names[Player::Head];
    player.event = +[](uintptr_t object, uintptr_t fn, void* args) {
        const auto address = Fixture::Address;
        auto* p = static_cast<unsigned char*>(args);
        assert(fn == address(52) && object == address(31));
        const auto part = address(capture::At<uintptr_t>(p,0) == address(28) ? 33 : 32);
        std::memcpy(p+8, &part, 8);
    };
    assert(Player::Component(view,player.actor,player.event,"SPPawnAvatarComponent",camera_bindings).address == addr(33));
    assert(Player::Component(view,player.actor,player.event,"SPCameraProxyComponent",camera_bindings).address == addr(32));
    // Only the local actor is requested. No visibility or bone events
    // should run, including when a component belongs to a different actor.
    player.event = +[](uintptr_t, uintptr_t, void*) { assert(false); };
    assert(!player.Tilt(view,player.actor,0.,true));
    player.BindViewBody(view);
    assert(player.view_actor == "Hero" && player.view_controller == "Controller" && player.HasOverrides());
    player.ReleaseViewBody();
    assert(player.view_actor.empty() && player.view_controller.empty());
    const auto local_body = player.body;
    player.body = Player::Identity(view, addr(38));
    player.BindViewBody(view);
    assert(player.view_actor.empty());
    player.body = local_body;

    // Same local controller, now using the office profile and its own zoom channel.
    f.Object(89,"IsIndoorCameraActive",22,20);
    f.Put(addr(89)+0x58, int32_t{1});
    f.AddFields(89, {{"ReturnValue","BoolProperty",0,1,0x580}});
    f.Put(addr(89)+0xc0, uint32_t{0x40020401});
    f.Put(addr(89)+0xc4, uint8_t{1});
    f.Put(addr(89)+0xc6, uint16_t{1});
    f.Put(addr(89)+0xf8, addr(90));
    f.Object(91,"SPObserveCameraEntryPointExtConfig",21,10);
    f.Put(addr(43)+0x58,int32_t{104});
    f.Put(addr(44)+0x58,int32_t{224});
    f.Put(addr(56)+0x58,int32_t{448});
    f.Put(addr(91)+0x58,int32_t{104});
    f.AddFields(43, {{"SpringLength","FloatProperty",0,4},{"DefaultFOV","FloatProperty",4,4},
                     {"SocketOffset","StructProperty",8,24},{"PitchLimit","StructProperty",88,16}});
    f.AddFields(44, {{"bZoomEnabled","BoolProperty",0,1},{"ZoomMidValue","FloatProperty",4,4},
                     {"ZoomTag","NameProperty",8,8},{"CloseCamera","StructProperty",16,104},{"MidCamera","StructProperty",120,104}});
    f.AddFields(56, {{"DefaultCamera","StructProperty",16,104},{"ZoomCfg","StructProperty",120,224},
                     {"ObserveCfg","StructProperty",344,104}});
    f.AddFields(91, {{"ObserveCamera","StructProperty",0,104}});
    profiles.resize(172);
    const auto address = reinterpret_cast<uintptr_t>(profiles.data());
    for (size_t i = 0; i < keys.size(); ++i)
        f.Put(data + i * sizeof(Player::Slot) + offsetof(Player::Slot, instance), address + (i == 6 ? 60 : 4*i)*8);
    f.Put(addr(32)+144,uint32_t{127});
    profiles[76] = f.Name("Interior");
    // The outdoor limits and lateral offsets come from the original profile.
    f.Put(data + offsetof(Player::Slot, instance),address+116*8);
    f.Put(data + offsetof(Player::Slot, type),addr(56));
    const auto set_profile = [&](size_t i, double side, double stop) {
        std::memcpy(&profiles[i+2],&side,8);
        std::memcpy(&profiles[i+12],&stop,8);
    };
    set_profile(118,70.,35.);
    set_profile(133,2.,20.);
    set_profile(146,40.,35.);
    set_profile(62,40.,35.);
    set_profile(77,4.,20.);
    set_profile(90,40.,35.);
    const float split = 1.f;
    std::memcpy(reinterpret_cast<unsigned char*>(&profiles[75])+4, &split, sizeof(split));
    f.Put(Fixture::base + 0x18c, f.cursor);
    capture::Session office(reader, {},Fixture::base,f.data.size());
    office.BeginCameraBinding(&view,false,false);
    for (unsigned i = 0; i < 1000 && !office.Done(); ++i) office.Step();
    const auto inside = +[](uintptr_t system, uintptr_t fn, void* params) {
        assert(system == Fixture::Address(30) && fn == Fixture::Address(89));
        *static_cast<uint8_t*>(params) = 1;
    };
    assert(!Player::IndoorActive(office,inside,camera_bindings));
    camera_bindings.indoor_camera = {addr(90)};
    assert(Player::IndoorActive(office,inside,camera_bindings));
    const auto stock = profiles;
    silverpalace::camera::ThirdPerson::Settings cfg{};
    {
        cfg.unlock_pitch = true;
        const auto defaults = cfg.Profile(false);
        assert(defaults.center && player.Attach(office,{},&defaults));
        assert(player.edits.empty() && profiles == stock && player.framing.ready);
        auto& frame = player.framing;
        assert(frame.Shift(35.,70.,.016) == 0. && frame.Shift(-85.,70.,.016) == 0.);
        assert(frame.Shift(60.,2.,.016) == 0.);
        frame.weight = 0;
        const auto start = frame.Shift(60.,70.,.016);
        assert(start > 0 && start < 20);
        auto fast = frame;
        for (int i = 0; i < 10; ++i) frame.Shift(60.,70.,.016);
        for (int i = 0; i < 20; ++i) fast.Shift(60.,70.,.008);
        assert(std::abs(fast.weight-frame.weight) < 1.e-6);
        const auto saved = local_view;
        target(31);
        assert(!player.Tilt(office,player.actor,0.,true));
        const Player::Vec root{100,200,30}, eye{30,180,-50}, rotation{65,90,0};
        f.Put(addr(36)+272,root);
        std::memcpy(local_view.data()+112,&eye,sizeof(eye));
        std::memcpy(local_view.data()+136,&rotation,sizeof(rotation));
        player.CenterView(office,manager_address,manager_address+112,.3);
        assert(capture::At<double>(local_view.data(),112) == 98.);
        assert(capture::At<double>(local_view.data(),120) == 180. && capture::At<double>(local_view.data(),128) == -50.);
        assert(!std::memcmp(local_view.data()+136,&rotation,sizeof(rotation)));
        // At the lower pole the centre ray must actually hit the capsule,
        // even at close zoom and for a camera on the opposite shoulder.
        for (double yaw : {0., 45., 90., 180., -120.}) {
            const Player::Vec up{89.9,yaw,0.};
            std::memcpy(local_view.data()+112,&eye,sizeof(eye));
            std::memcpy(local_view.data()+136,&up,sizeof(up));
            player.CenterView(office,manager_address,manager_address+112,.016);
            const auto centered = capture::At<Player::Vec>(local_view.data(),112);
            const double radians = silverpalace::camera::FirstPerson::radians;
            const double reach = (root[2]-centered[2])/std::tan(up[0]*radians);
            assert(std::abs(centered[0]+reach*std::cos(yaw*radians)-root[0]) < 1.e-6);
            assert(std::abs(centered[1]+reach*std::sin(yaw*radians)-root[1]) < 1.e-6);
            assert(centered[2] == eye[2] && !std::memcmp(local_view.data()+136,&up,sizeof(up)));
        }
        std::memcpy(local_view.data()+136,&rotation,sizeof(rotation));
        assert(frame.Shift(20.,70.,.016) > 0.);
        for (int i=0; i<60; ++i) frame.Shift(20.,70.,.016);
        assert(frame.weight == 0.);
        target(80);
        std::memcpy(local_view.data()+112,&eye,sizeof(eye));
        player.CenterView(office,manager_address,manager_address+112,.3);
        assert(!std::memcmp(local_view.data()+112,&eye,sizeof(eye)));
        std::copy(saved.begin(),saved.end(),local_view.begin());
    }
    cfg.distance = cfg.framing = cfg.fov_enabled = cfg.unlock_pitch = cfg.prevent_sprint = true;
    cfg.fov = 77;
    cfg.length = {80,350};
    cfg.height = {12,51};
    cfg.side = {-10,20};
    auto plan = cfg.Profile(true);
    assert(cfg.Profile(false) == sprint);
    assert(player.Attach(office, {}, &plan) && player.Current(office));
    assert(player.indoor_zoom == profiles[76] && (profiles[75]&255) == 1 && !profiles[20] && !profiles[21]);
    for (int i : {62,77,90,103}) {
        const auto* p = reinterpret_cast<const unsigned char*>(&profiles[i]);
        const bool near_end = i == 77 || i == 103;
        assert(capture::At<float>(p,0) == (near_end ? 80.f : 350.f) && capture::At<float>(p,4) == 77.f);
        assert(capture::At<double>(p,16) == (near_end ? -10. : 20.) && capture::At<double>(p,24) == (near_end ? 12. : 51.));
        assert(capture::At<double>(p,88) == -89.9 && capture::At<double>(p,96) == 89.9);
    }
    assert(!profiles[60] && !profiles[61] && profiles[72] == 1);
    assert(player.Detach(office) && profiles == stock);
    profiles[76] = f.Name("Ground");
    assert(!player.Attach(office, {}, &plan) && player.edits.empty() && profiles[20] == stock[20]);
    profiles = stock;
    cfg = {.unlock_pitch = true};
    plan = cfg.Profile(true);
    assert(player.Attach(office, {}, &plan) && profiles[75] == stock[75] && profiles[62] == stock[62]);
    assert(player.framing.ready && player.framing.close.side == 4. && player.framing.distant.limit == 35.);
    profiles[73] = 123;
    assert(!player.Current(office) && player.Detach(office) && profiles[73] == 123);
}

void CheckAudioNames(bool preserved) {
    Fixture f(preserved);
    active=&f;
    f.Name("AKE_Play_Chimes_NewSeason");
    f.Put(Fixture::base+0x18c,f.cursor);
    capture::Session session(Read,{{Fixture::base+0x100,0x100}},Fixture::base,f.data.size());
    unsigned hits=0;
    assert(session.VisitNames([&](std::string_view s) { hits+=s=="AKE_Play_Chimes_NewSeason"; }));
    assert(hits==1);
    active=nullptr;
}

struct ScanClock {
    using Clock = std::chrono::steady_clock;
    static inline Clock::time_point time{};
    static inline Clock::duration advance{};
    static Clock::time_point now() {
        const auto value = time;
        time += advance;
        return value;
    }
};

void CheckLargeHudScan() {
    using namespace std::chrono_literals;
    Fixture fixture;
    active = &fixture;
    constexpr int32_t count = 1999999, chunks = (count + 65535) / 65536;
    constexpr uintptr_t slots = 0x20000000, objects = 0x30000000;
    fixture.Put(Fixture::base + 0x100, capture::ObjectArray{Fixture::base + 0x300, 0, chunks * 65536, count, chunks, chunks});
    for (int i = 0; i < chunks; ++i)
        fixture.Put(Fixture::base + 0x300 + i * sizeof(uintptr_t), slots + i * 65536 * sizeof(capture::Slot));
    // Generate unrelated objects without allocating a full game-sized heap.
    const auto reader = +[](uintptr_t address, void* output, size_t size) {
        if (address < slots) return Read(address, output, size);
        if (address >= objects) {
            const auto index = static_cast<int32_t>((address - objects) / 64);
            // Reflection setup probes both supported object layouts.
            assert(index >= 160 && index < count && (size == 40 || size == 48));
            if (!Read(Fixture::Address(140), output, size)) return false;
            std::memcpy(static_cast<unsigned char*>(output) + 12, &index, sizeof(index));
            return true;
        }
        ++read_count;
        const auto first = (address - slots) / sizeof(capture::Slot);
        const auto length = size / sizeof(capture::Slot);
        assert(length && first + length <= count && (first % 65536) + length <= 65536);
        // The manager is in the second batch. Fall back to individual reads.
        if (first == 128 && length > 1) return false;
        for (size_t i = 0; i < length; ++i) {
            const auto index = first + i;
            capture::Slot slot{objects + index * 64, 0, 0, 1, 0};
            if (index < 160) std::memcpy(&slot, active->data.data() + 0x20000 + index * sizeof(slot), sizeof(slot));
            std::memcpy(static_cast<unsigned char*>(output) + i * sizeof(slot), &slot, sizeof(slot));
        }
        return true;
    };
    read_count = 0;
    capture::Session scan(reader, {{Fixture::base + 0x100, 0x100}}, Fixture::base, fixture.data.size(), true);
    for (int i = 0; i < 250 && !scan.Done(); ++i) {
        const auto before = read_count;
        scan.Step<ScanClock>();
        assert(read_count - before < 17000);
        ScanClock::time += 1min; // The inspector was closed between steps.
    }
    assert(scan.MainWidget() && scan.MainWidget()->manager.address == Fixture::Address(144));
    assert(read_count > 2000000 && read_count < count + 25000);

    // Time consumed within a step still trips the active-work guard.
    capture::Session stalled(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, fixture.data.size(), true);
    ScanClock::advance = 46s;
    stalled.Step<ScanClock>();
    ScanClock::advance = 0s;
    assert(stalled.Done() && !stalled.MainWidget() && stalled.Status().find("45 s") != std::string::npos);
}

// Exercise name lookup against a resident face and a language pack that
// arrived after discovery. A changed language must evict the previous names.
void CheckTextLayout() {
    Fixture f;
    active = &f;
    const auto addr = Fixture::Address;
    f.Object(20, "TextLayoutWidget", 1, 3);
    f.Object(21, "SPTextBlock", 1, 10);
    f.Object(22, "Label", 21, 146);
    f.Object(23, "OtherTextBlock", 1, 10);
    f.Object(24, "OtherLabel", 23, 146);
    f.Put(addr(20)+0x58, int32_t{0x380});
    f.Put(addr(21)+0x58, int32_t{0x380});
    f.Put(addr(23)+0x58, int32_t{0x380});
    f.Put(addr(20)+0x40, addr(4));
    f.Put(addr(21)+0x40, addr(20));
    f.Put(addr(23)+0x40, addr(20));
    f.AddFields(4, {{"RenderOpacity","FloatProperty",0xf0,4},{"PixelSnapping","EnumProperty",0xf4,1},
                    {"Visibility","EnumProperty",0xe9,1},{"Slot","ObjectProperty",0x38,8}});
    f.AddFields(20, {{"WrapTextAt","FloatProperty",0x190,4},
                     {"LineHeightPercentage","FloatProperty",0x1a4,4},
                     {"ApplyLineHeightToBottomLine","BoolProperty",0x1a8,1}});
    f.AddFields(23, {{"PixelSnapping","EnumProperty",0xf4,1},{"WrapTextAt","FloatProperty",0x190,4}});
    f.Put(Fixture::base+0x18c, f.cursor);
    capture::Session source(Read, {{Fixture::base+0x100,0x100}}, Fixture::base, f.data.size(), true);
    capture::Session reader(Read, {}, Fixture::base, f.data.size(), true);
    assert(!reader.BindTextLayout(source));
    while (!source.Done()) source.Step();
    assert(reader.BindTextLayout(source));
    const auto handle = Fixture::base+0x29080, outer = handle+8;
    f.Put(handle, addr(22));
    f.Put(outer, addr(146));
    assert(reader.TextLayoutWidget(handle, outer, 0x1a4)==addr(22));
    for (float width : {0.f,150.5f,32768.f}) {
        f.Put(addr(22)+0x190,width);
        assert(reader.TextLayoutWidget(handle,outer,0x1a4,0,0x190)==addr(22));
    }
    assert(!reader.TextLayoutWidget(handle,outer,0x1a4,0,0x194));
    for (float invalid : {-1.f,32769.f,std::bit_cast<float>(0x7f800000u),std::bit_cast<float>(0xffffffffu)}) {
        f.Put(addr(22)+0x190,invalid);
        assert(!reader.TextLayoutWidget(handle,outer,0x1a4,0,0x190));
        assert(reader.TextLayoutWidget(handle,outer,0x1a4)==addr(22));
    }
    f.Put(addr(22)+0x190,0.f);
    for (uint8_t policy = 0; policy <= 2; ++policy) {
        f.Put(addr(22)+0xf4,policy);
        assert(reader.TextLayoutWidget(handle,outer,0x1a4,0xf4)==addr(22));
    }
    assert(!reader.TextLayoutWidget(handle,outer,0x1a4,0xf0));
    f.Put(addr(22)+0xf4,uint8_t{3});
    assert(!reader.TextLayoutWidget(handle,outer,0x1a4,0xf4));
    f.Put(addr(22)+0xf4,uint8_t{0});
    // A shadowing field on another owner cannot authorize the native setter.
    f.Put(handle,addr(24));
    assert(reader.TextLayoutWidget(handle,outer,0x1a4)==addr(24));
    assert(!reader.TextLayoutWidget(handle,outer,0x1a4,0xf4));
    assert(!reader.TextLayoutWidget(handle,outer,0x1a4,0,0x190));
    f.Put(handle,addr(22));
    // The persistent font reader survives many page opens between edits.
    // Exceed the session's aggregate two million reads on valid widgets.
    for (int i=0; i<200000; ++i)
        assert(reader.TextLayoutWidget(handle, outer, 0x1a4)==addr(22));
    assert(!reader.TextLayoutWidget(handle, outer, 0x194));
    f.Put(outer, addr(147));
    assert(!reader.TextLayoutWidget(handle, outer, 0x1a4));
    f.Put(outer, addr(146));
    f.Put(handle, addr(148));
    assert(!reader.TextLayoutWidget(handle, outer, 0x1a4));
    f.Put(handle, addr(22));
    f.Put(addr(22)+8, uint32_t{0x8000});
    assert(!reader.TextLayoutWidget(handle, outer, 0x1a4));
    active = nullptr;
}

void CheckCachedFont(const std::vector<uint8_t>& bytes) {
    Fixture f;
    active = &f;
    const auto addr = Fixture::Address;
    const auto manager = addr(23), cache = addr(24), face = addr(25), map = cache+0x40;
    constexpr auto holder = Fixture::base+0x29080, storage = holder+0x20, data = Fixture::base+0x70000;
    constexpr auto slots = Fixture::base+0x2a000;
    const auto asset = capture::FontNames::english[0].asset;
    f.Object(20,"SPGlobalFontManager",1,10);
    f.Object(21,"SPFontResidentCache",1,10);
    f.Object(22,"SPResidentFontFace",1,10);
    f.Object(23,"GlobalFonts",20,144);
    f.Object(24,"FontCache",21,23);
    f.Object(25,"ResidentFace",22,24);
    for (int i : {20,21,22}) f.Put(addr(i)+0x40,addr(14));
    f.Put(addr(20)+0x58,int32_t{0x380});
    f.Put(addr(21)+0x58,int32_t{0x100});
    f.Put(addr(22)+0x58,int32_t{0x68});
    f.AddFields(11, {{"SPGameMainWidget","ObjectProperty",0x68,8},{"FontManager","ObjectProperty",0x78,8}});
    f.AddFields(20, {{"ResidentFontCache","ObjectProperty",0xc0,8}});
    f.AddFields(21, {{"ResidentFaces","MapProperty",0x40,0x50},{"LoadedSourceAssets","ArrayProperty",0x90,16}});
    f.Put(addr(144)+0x78,manager);
    f.Put(holder,manager);
    f.Put(manager+0xc0,cache);
    f.Put(face+0x28,Fixture::base+0x9100);
    f.Put(storage,capture::Array{data,int32_t(bytes.size()),int32_t(bytes.size())});
    std::copy(bytes.begin(),bytes.end(),f.data.begin()+(data-Fixture::base));

    // The soft path key is two non-preserved FNames and an empty FString.
    // The transient resident object's name does not identify the source.
    struct Entry {
        uint32_t package, packageNumber, assetName, assetNumber;
        capture::Array subpath;
        uintptr_t value;
        int32_t next, hash;
    };
    static_assert(sizeof(Entry) == 0x30);
    const Entry match{f.Name("/Game/Font/Packs/en/SPUIFace_EN_Default"),0,f.Name(asset),0,{},face,-1,0};
    const auto wrong = f.Name("/Game/Other/SPUIFace_EN_Default");
    const auto serif = f.Name("SPUIFace_EN_Serif");
    f.Put(Fixture::base+0x18c,f.cursor);
    capture::Session source(Read,{{Fixture::base+0x100,0x100}},Fixture::base,f.data.size(),true);
    while (!source.Done()) source.Step();
    capture::Session reader(Read,{},Fixture::base,f.data.size(),true);
    assert(reader.BindTextLayout(source));
    const auto cached = [&] { return capture::FontNames::Cached(reader,holder,asset); };
    assert(cached().empty());
    f.Put(map,capture::Array{slots,2,2});
    f.Put(map+40,int32_t{2});
    f.Put(map+44,int32_t{128});
    f.Put(slots,match);
    f.Put(slots+sizeof(Entry),match);
    f.Put(face+0x30,storage);
    f.Put(face+0x38,storage+0x30);
    assert(cached().empty()); // Both unallocated slots contain stale matching bytes.
    f.Put(map+16,uint32_t{2});
    const auto before = f.data;
    assert(cached() == bytes && f.data == before);
    assert(capture::FontNames::Cached(reader,holder,"SPUIFace_EN_Serif").empty());
    f.Put(map+16,uint32_t{3});
    assert(cached().empty()); // Duplicate live keys are ambiguous.
    f.Put(map+16,uint32_t{2});
    f.Put(face+0x28,uintptr_t{0});
    assert(cached().empty());
    f.Put(face+0x28,Fixture::base+0x9100);
    f.Put(face+0x48,storage);
    f.Put(face+0x50,storage+0x30);
    assert(cached().empty()); // Two candidate shared references.
    f.Put(face+0x30,uintptr_t{0});
    f.Put(face+0x38,uintptr_t{0});
    assert(cached() == bytes);
    auto other = match;
    other.package = wrong;
    f.Put(slots+sizeof(Entry),other);
    assert(cached().empty());
    other = match;
    other.assetName = serif;
    f.Put(slots+sizeof(Entry),other);
    assert(cached().empty());
    other = match;
    other.value = manager;
    f.Put(slots+sizeof(Entry),other);
    assert(cached().empty());
    f.Put(slots+sizeof(Entry),match);
    f.Put(face+8,uint32_t{0x8000});
    assert(cached().empty());
    f.Put(face+8,uint32_t{0});
    assert(cached() == bytes);
    // The old face remains live, but its cache entry is retired mid-copy.
    capture::Session replaced([](uintptr_t p,void* out,size_t n) {
        if (!Read(p,out,n)) return false;
        if (p == data && n > 12) active->Put(slots+sizeof(Entry)+0x20,uintptr_t{0});
        return true;
    },{},Fixture::base,f.data.size(),true);
    assert(replaced.BindTextLayout(source));
    assert(capture::FontNames::Cached(replaced,holder,asset).empty());
    active = nullptr;
}

void CheckResidentFont(bool preserved) {
    Fixture f(preserved,preserved);
    active = &f;
    const auto addr = Fixture::Address;
    const auto face = addr(23), holder = Fixture::base+0x29080, storage = holder+0x20, data = Fixture::base+0x70000;
    const auto asset = capture::FontNames::english[0].asset;
    f.Object(20,"/Script/Engine",2,-1);
    f.Object(21,"FontFace",1,20);
    f.Object(22,"/Game/Font/Packs/en/SPUIFace_EN_Default",2,-1);
    f.Object(23,asset,21,22);
    const auto classSize = addr(21)+(preserved ? 0x60 : 0x58);
    f.Put(classSize,int32_t{0x90});
    const auto flagOffset = f.fields+4*0x80+(preserved ? 0x44 : 0x4c);
    f.AddFields(21, {{"SourceFilename","StrProperty",0x30,16},{"LoadingPolicy","EnumProperty",0x41,1},
        {"DescendOverriddenValue","IntProperty",0x4c,4},{"bIsDescendOverridden","BoolProperty",0x50,1},
        {"bEnableDistanceFieldRendering","BoolProperty",0x68,1},{"MinDistanceFieldPpem","IntProperty",0x6c,4}});
    f.Put(Fixture::base+0x18c,f.cursor);
    f.Put(holder,face);
    f.Put(face+0x58,storage);
    f.Put(face+0x60,storage+0x30);

    // A standalone SFNT with a single empty glyph. Compute its directory
    // and checksums here so malformed copies can be tested independently.
    std::vector<uint8_t> bytes(12+16*8);
    const auto put = [&](size_t i, uint32_t v) {
        for (int j = 0; j < 4; ++j) bytes[i+j] = uint8_t(v >> (24-8*j));
    };
    const auto checksum = [&](size_t start) {
        uint32_t sum = 0;
        for (size_t j = start; j < bytes.size(); ++j) sum += uint32_t(bytes[j]) << (24-8*(j%4));
        return sum;
    };
    put(0,0x10000);
    put(4,0x00080080);
    put(8,0x00030000);
    size_t entry = 12, head = 0;
    for (const auto& [tag,length] : std::map<std::string,uint32_t>{{"cmap",274},{"glyf",12},{"head",54},
            {"hhea",36},{"hmtx",4},{"loca",4},{"maxp",32},{"name",20}}) {
        const auto start = bytes.size();
        bytes.resize(start+((length+3)&~3u));
        if (tag == "head") {
            head = start;
            put(start,0x10000);
            put(start+12,0x5f0f3cf5);
            put(start+16,1000);
        } else if (tag == "maxp" || tag == "hhea") {
            put(start,0x10000);
            bytes[start+(tag == "maxp" ? 5 : 35)] = 1;
        } else if (tag == "name") {
            put(start,1);
            put(start+4,0x00120003);
            put(start+12,0x00010002);
            bytes[start+19] = 'A';
        } else if (tag == "cmap") {
            put(start,1);
            put(start+8,12);
            put(start+12,262);
        } else if (tag == "loca") bytes[start+3] = 6;
        std::copy(tag.begin(),tag.end(),bytes.begin()+entry);
        put(entry+4,checksum(start));
        put(entry+8,uint32_t(start));
        put(entry+12,length);
        entry += 16;
    }
    put(head+8,0xb1b0afbau-checksum(0));
    const auto count = int32_t(bytes.size());
    f.Put(storage,capture::Array{data,count,count});
    std::copy(bytes.begin(),bytes.end(),f.data.begin()+(data-Fixture::base));
    capture::Session source(Read,{{Fixture::base+0x100,0x100}},Fixture::base,f.data.size(),true);
    while (!source.Done()) source.Step();
    capture::Session reader(Read,{},Fixture::base,f.data.size(),true);
    assert(reader.BindTextLayout(source));
    const auto resident = [&] { return capture::FontNames::Resident(reader,holder,asset); };
    const auto before = f.data;
    assert(resident() == bytes && f.data == before);
    assert(capture::FontNames::Resident(reader,holder,"SPUIFace_EN_Serif").empty());
    for (auto offset : {size_t{0},size_t{20},head+12,bytes.size()-1}) {
        f.Put(data+offset,uint8_t(bytes[offset]^0xff));
        assert(resident().empty());
        f.Put(data+offset,bytes[offset]);
    }
    f.Put(storage,capture::Array{data,count,count-1});
    assert(resident().empty());
    f.Put(storage,capture::Array{data,0x4000000,0x4000000});
    assert(resident().empty());
    f.Put(storage,capture::Array{data,count,count});
    f.Put(classSize,int32_t{0x98});
    assert(resident().empty());
    f.Put(classSize,int32_t{0x90});
    f.Put(flagOffset,int32_t{0x60});
    assert(resident().empty());
    f.Put(flagOffset,int32_t{0x68});
    f.Put(face+(preserved ? 40 : 32),addr(3));
    assert(resident().empty());
    f.Put(face+(preserved ? 40 : 32),addr(22));
    f.Put(face+8,uint32_t{0x8000});
    assert(resident().empty());
    f.Put(face+8,uint32_t{0});
    f.Put(holder,addr(21));
    assert(resident().empty());
    f.Put(holder,face);
    f.Put(face+0x58,uintptr_t{0});
    assert(resident().empty());
    f.Put(face+0x58,storage);
    assert(resident() == bytes);
    capture::Session replaced([](uintptr_t p,void* out,size_t n) {
        if (!Read(p,out,n)) return false;
        if (p == Fixture::base+0x70000 && n > 12) active->Put(Fixture::base+0x290a0,uintptr_t{0});
        return true;
    },{},Fixture::base,f.data.size(),true);
    assert(replaced.BindTextLayout(source));
    assert(capture::FontNames::Resident(replaced,holder,asset).empty());
    active = nullptr;
    if (!preserved) CheckCachedFont(bytes);
}

void CheckFontNames() {
    Fixture f;
    active = &f;
    const auto addr = Fixture::Address;
    f.Object(20, "SPGlobalFontManager", 1, 10);
    f.Object(24, "GlobalFonts", 20, 144);
    f.Put(addr(20)+0x58, int32_t{0x380});
    f.Put(addr(20)+0x40, addr(14));
    f.AddFields(11, {{"SPGameMainWidget","ObjectProperty",0x68,8},{"FontManager","ObjectProperty",0x78,8}});
    f.AddFields(20, {{"ActiveProfile","StructProperty",0x90,0x78}});
    f.Put(addr(144)+0x78,addr(24));
    const auto en = f.Name("c_en"), ja = f.Name("c_ja"), de = f.Name("c_de");
    f.Put(addr(24)+0x90,en);
    f.Put(Fixture::base+0x18c, f.cursor);
    capture::Session session(Read, {{Fixture::base+0x100,0x100}}, Fixture::base, f.data.size(), true);
    while (!session.Done()) session.Step();
    capture::FontNames names;
    const auto check = [&](size_t i, std::string_view typeface, std::string_view asset) {
        assert(names.faces[i].typeface == typeface && names.faces[i].asset == asset);
    };
    // Ready even before the game has loaded a single font face.
    check(0,"Inter 18pt","SPUIFace_EN_Default");
    check(1,"EB Garamond","SPUIFace_EN_Serif");
    names.Update(session);
    check(2,"Mirra Auriolic","SPUIFace_Common_Art");
    check(3,"Trajan Pro 3 Bold","SPUIFace_Common_Numeric");
    check(4,"SPUISerif Regular","SPUIFace_Martian");
    f.Put(addr(24)+0x90,ja);
    names.Update(session);
    check(0,"Source Han Sans JP Regular","SPUIFace_JA_Default");
    check(1,"TsukushiMincho-B-TT","SPUIFace_JA_Serif");
    check(2,"Mirra Auriolic","SPUIFace_Common_Art");
    check(4,"SPUISerif Regular","SPUIFace_Martian");
    f.Put(addr(24)+0x90,de);
    names.Update(session);
    check(0,"Inter 18pt","SPUIFace_EN_Default");
    check(1,"EB Garamond","SPUIFace_EN_Serif");
}

void CheckManagerOwners(bool preserved) {
    // Only the intermediate owner has a separate method table. The manager,
    // its reflected class, the transient package and all widgets stay native.
    Fixture f(preserved);
    const auto address = Fixture::Address;
    const auto outer = preserved ? 40 : 32;
    const auto owner_slot = Fixture::base + 0x20000 + 142 * sizeof(capture::Slot);
    f.Object(141, "GameEngine", 14, 140);
    f.Object(142, "GameInstance", 14, 141);
    f.Object(144, "UIManager", 11, 142);
    f.Put(Fixture::base + 0x18c, f.cursor);
    active = &f;
    const auto scan = [&] {
        const auto before = f.data;
        capture::Session session(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, f.data.size(), true);
        for (int i = 0; i < 1000 && !session.Done(); ++i) session.Step();
        assert(session.Done() && f.data == before);
        return session;
    };
    assert(scan().MainWidget());
    // This address is deliberately outside the readable fixture.
    constexpr uintptr_t external = 0x25000000;
    f.Put(address(142), external);
    auto session = scan();
    assert(session.MainWidget() && session.RefreshMainWidget());
    assert(session.MainWidget()->manager.address == address(144));
    assert(session.MainWidget()->widget.address == address(145));
    assert(silverpalace::ui_hide::Target(Read, *session.MainWidget()).OwnsRoot());
    const auto good = f.data;
    const auto reject = [&](uintptr_t at, auto value) {
        f.Put(at, value);
        assert(!scan().MainWidget());
        assert(!session.RefreshMainWidget());
        f.data = good;
    };
    reject(owner_slot, address(141));
    reject(owner_slot + 8, 1u << 29);
    reject(address(142), uintptr_t{0});
    reject(address(142) + 8, uint32_t{0x8000});
    reject(address(142) + 16, address(148));
    reject(address(142) + outer, address(142));
    reject(address(141) + outer, address(144));
    reject(address(141) + outer, address(3));
    reject(address(140), external);
    reject(address(144), external);
    reject(address(145), external);
    assert(session.RefreshMainWidget());
}

int main() {
    CheckManagerOwners(false);
    CheckManagerOwners(true);
    CheckTextLayout();
    CheckFontNames();
    CheckResidentFont(false);
    CheckResidentFont(true);
    CheckLargeHudScan();
    {
        using Receiver = silverpalace::photos::ScreenshotReceiver;
        using Array = capture::Array;
        Fixture f;
        active = &f;
        capture::PhotoScreen screen{};
        screen.photo = {Fixture::Address(150),150,7,Fixture::Address(20)};
        screen.service = {Fixture::Address(151),151,8,Fixture::Address(19)};
        screen.listener = 103;
        const auto entries = Fixture::base+0x1000, photo = entries+0x100, service = photo+0x80;
        Receiver::List header{{entries,2,4},2,0};
        f.Put(entries,Array{service,3,0});
        f.Put(entries+16,Array{photo,3,0});
        f.Put(photo,Receiver::Member{Fixture::base,0,102,150,7,0x12000});
        f.Put(service,Receiver::Member{Fixture::base,0,103,151,8,0x13000});
        auto match = [&]{ return Receiver::Match(Fixture::base,header,screen,Read); };
        assert(match().photo_method == 0x12000 && match().service_method == 0x13000);
        ++screen.listener;
        assert(!match().list);
        --screen.listener;
        ++screen.photo.serial;
        assert(!match().list);
        --screen.photo.serial;
        ++header.locked;
        assert(!match().list);
        --header.locked;
        f.Put(entries,Array{photo,3,0});
        assert(!match().list);
        // Width and height are passed by value, pixels by reference.
        uint8_t sample[64]{0x48,0x8b,0xd9,0x8b,0xfa,0x41,0x8b,0xf0,0x49,0x8b,0xe9,
            0x48,0x8d,0x49,0x18,0xe8,0,0,0,0,0x4c,0x8b,0xcd,0x44,0x8b,0xc6,0x8b,0xd7,0xff,0x53,0x20,0xcc};
        assert(Receiver::Inspect(sample,32).Valid());
        sample[30] = 0x28;
        assert(!Receiver::Inspect(sample,32).Valid());
        sample[30] = 0x20;
        sample[8] = 0x41;
        assert(!Receiver::Inspect(sample,32).Valid());
    }
    for (bool preserved : {false,true}) for (bool compact : {false,true}) {
        Fixture f(preserved,compact);
        active = &f;
        const auto addr = Fixture::Address;
        f.Object(16, "/Script/Engine", 2, -1);
        for (auto [index, name] : std::map<int,std::string>{{17,"World"},{18,"GameViewportClient"},
            {19,"SPScreenshotSystem"},{20,"SPPhotoSystem"},{21,"UMG_PhotoUI_Main_C"},{22,"UMG_PhotoUI_Share_C"}}) {
            f.Object(index, name, 1, index < 19 ? 16 : 10);
            f.Put(addr(index) + (preserved ? 0x48 : 0x40), addr(index >= 21 ? 5 : 14));
            f.Put(addr(index) + (preserved ? 0x60 : 0x58), int32_t{0x380});
        }
        f.AddFields(17, {{"OwningGameInstance","ObjectProperty",0xb8,8}});
        f.AddFields(18, {{"GameInstance","ObjectProperty",0x58,8},{"World","ObjectProperty",0x70,8}});
        f.AddFields(19, {{"SavingScreenshotTexture","ObjectProperty",0x340,8}});
        f.AddFields(20, {{"RenderTarget","ObjectProperty",0x70,8},{"bSavingPhoto","BoolProperty",0x90,1},
                         {"bLastSaveSuccess","BoolProperty",0x91,1}});
        f.Put(addr(151)+0x370,uint64_t{77});
        f.Object(150,"Photo",20,140); f.Object(151,"Capture",19,140);
        f.Object(152,"Viewport",18,140); f.Object(153,"CurrentWorld",17,140);
        f.Object(154,"Camera",21,146); f.Object(155,"Preview",22,146);
        f.Object(156,"Panel",8,147); f.Object(157,"ShareSlot",8,147);
        f.Object(158,"OtherCapture",19,153);
        f.Put(addr(152)+0x58,addr(140)); f.Put(addr(152)+0x70,addr(153)); f.Put(addr(153)+0xb8,addr(140));
        f.Put(addr(154)+0x38,addr(156)); f.Put(addr(156)+0x48,addr(154));
        f.Put(addr(155)+0x38,addr(157)); f.Put(addr(157)+0x48,addr(155));
        f.Put(addr(155)+0xe9,uint8_t{1});
        f.Put(Fixture::base + 0x18c, f.cursor);
        capture::Session session(Read, {{Fixture::base+0x100,0x100}}, Fixture::base, f.data.size(), true);
        session.BeginPhotoBinding(nullptr);
        for (unsigned i=0; i<1000 && !session.Done(); ++i) session.Step();
        const auto screen = session.ActivePhoto();
        assert(screen && screen->service.address == addr(151) && screen->panel.address == addr(154));
        assert(!screen->request && screen->listener == 77);
        f.Put(addr(150)+0x80,uint64_t{1});
        assert(session.ActivePhoto()->request == 1 && session.ActivePhoto() != screen);
        f.Put(addr(150)+0x80,uint64_t{0});
        f.Put(addr(155)+0xe9,uint8_t{0});
        assert(session.Album(*screen)->visible && !session.Album(*screen)->success);
        assert(!session.ActivePhoto());
        f.Put(addr(155)+0xe9,uint8_t{1}); f.Put(addr(150)+0x90,uint8_t{1});
        assert(!session.Album(*screen)->visible && session.Album(*screen)->saving);
        f.Put(addr(150)+0x91,uint8_t{1});
        assert(session.Album(*screen)->success);
        assert(!session.ActivePhoto());
        f.Put(addr(150)+0x90,uint8_t{0}); f.Put(addr(156)+0x48,addr(155));
        assert(!session.ActivePhoto());
        f.Put(addr(156)+0x48,addr(154));
        assert(session.ActivePhoto() == screen);
        f.Put(Fixture::base+0x20000+151*sizeof(capture::Slot)+offsetof(capture::Slot,serial),int32_t{2});
        assert(!session.ActivePhoto());
    }
    CheckAudioNames(false);
    CheckAudioNames(true);
    {
        using namespace silverpalace::engine;
        auto* page = static_cast<unsigned char*>(VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        assert(page);
        const auto address = reinterpret_cast<uintptr_t>(page);
        unsigned char value[2]{};
        DWORD previous = 0;
        {
            ReadScope reads;
            assert(silverpalace::engine::Read(address, value, 1));
            page[0] = 45;
            assert(silverpalace::engine::Read(address, value, 1) && value[0] == 45);
            assert(VirtualProtect(page + 4096, 4096, PAGE_NOACCESS, &previous));
            assert(!silverpalace::engine::Read(address + 4095, value, 2));
            // Help text may extend across chunks and end exactly at the page boundary.
            struct FakeVariable { uintptr_t table, help; };
            const auto help = +[](uintptr_t object) { return reinterpret_cast<FakeVariable*>(object)->help; };
            uintptr_t slots[]{0, reinterpret_cast<uintptr_t>(help)};
            FakeVariable variable{reinterpret_cast<uintptr_t>(slots), address + 4096 - 260 * sizeof(wchar_t)};
            bindings.data = {variable.table, variable.table + sizeof(slots)};
            bindings.code = {slots[1], slots[1] + 1};
            auto* text = reinterpret_cast<wchar_t*>(variable.help);
            std::fill_n(text, 259, L'x');
            const silverpalace::console::Variable binding{reinterpret_cast<uintptr_t>(&variable)};
            assert(silverpalace::console::Help(binding) == std::string(259, 'x'));
            text[259] = L'y';
            assert(silverpalace::console::Help(binding).empty());
            bindings = {};
            assert(VirtualProtect(page, 4096, PAGE_NOACCESS, &previous));
            assert(!silverpalace::engine::Read(address, value, 1));
        }
        assert(VirtualProtect(page, 4096, PAGE_READWRITE | PAGE_GUARD, &previous));
        {
            ReadScope reads;
            assert(!silverpalace::engine::Read(address, value, 1));
            MEMORY_BASIC_INFORMATION info{};
            assert(VirtualQuery(page, &info, sizeof(info)) && (info.Protect & PAGE_GUARD));
        }
        assert(VirtualFree(page, 0, MEM_RELEASE));
    }
    {
        using namespace silverpalace::engine;
        const auto method = reinterpret_cast<uintptr_t>(&silverpalace::engine::Read);
        uintptr_t entry = method;
        const auto table = reinterpret_cast<uintptr_t>(&entry);
        const auto widget = reinterpret_cast<uintptr_t>(&table);
        bindings.data = {table, table + sizeof(entry)};
        bindings.code = {method, method + 1};
        {
            ReadScope reads;
            assert(Slot(widget, 0, true) == method);
            assert(Slot(widget, 0, true) == method);
            entry = table; // A changed virtual slot must never reuse the previous method.
            assert(!Slot(widget, 0, true));
            bindings.code = {table, table + sizeof(entry)};
            assert(!Slot(widget, 0, true)); // Non-executable even when inside the candidate range.
        }
        assert(!ReadScope::GetterEntry(method));
        bindings = {};
    }
    {
        using namespace silverpalace::hdr;
        Surface ui{1, 7, 1920, 1080, 87};
        Inputs inputs{{2, 1, 1920, 1080, 24}, {3, 1, 1920, 1080, 21}, {4, 1, 600, 300, 91}};
        assert(ui.UsedView() && inputs.out.UsedView() && inputs.t0.UsedView() && inputs.t1.UsedView());
        assert(!(Surface{4, 1, 600, 300, 28}.UsedView()));
        assert(inputs.Label(ui));
        inputs.t1 = {4, 1, 500, 500, 91};
        assert(inputs.Label(ui)); // Investigation eye, rendered at 1x.
        inputs.t1.fmt = 87;
        assert(!inputs.Label(ui));
        inputs.t1.fmt = 91;
        inputs.t1.h = 499;
        assert(!inputs.t1.UsedView());
        assert(!inputs.Label(ui));
        inputs.t1.h = 500;
        inputs.t0.fmt = 24;
        assert(!inputs.Label(ui));
        inputs.t0.fmt = 21;
        inputs.t1.w = 2042;
        assert(!inputs.Label(ui));
        auto stale = ui;
        ++stale.serial;
        assert(!ui.SameResource(stale));
        Order order;
        assert(!order.World() && !order.Clear(true) && order.Composite(true));
        assert(order.World());
        order.pending = true;
        assert(order.Clear(true));
        order.pending = false;
        assert(order.Composite(true));
        assert(!order.Clear(true) && !order.World() && !order.Composite(true));
        assert(!order.World() && !order.Composite(true));
        assert(!order.World() && !order.Clear(false) && !order.Composite(true));
        assert(!order.World() && !order.Clear(true) && !order.Composite(false));
        assert(!order.World() && !order.Clear(true) && !order.Clear(true) && !order.Composite(true));
    }
    CheckPlayerView();
    CheckMeshDither();
    CheckFirstPerson(false);
    CheckFirstPerson(true);
    for (bool preserved : {false,true}) for (bool compact : {false,true}) {
        Fixture fixture(preserved,compact);
        const auto [status, lines] = Run(&fixture);
        if (!status.starts_with("Capture complete; live manager and widgets observed")) std::cerr << status << '\n';
        assert(status.starts_with("Capture complete; live manager and widgets observed"));
        assert(std::any_of(lines.begin(),lines.end(),[](const auto& s){return s.find("StartButton opacity=0.500000 visibility=0") != s.npos;}));
        assert(std::any_of(lines.begin(),lines.end(),[](const auto& s){return s.find("field=SPGameMainWidget") != s.npos;}));
        assert(std::any_of(lines.begin(),lines.end(),[](const auto& s){return s.find("field=child") != s.npos;}));
    }
    // A detached loaded widget is not part of the manager's hierarchy.
    Fixture detached;
    detached.Object(150, "PooledWidget", 15, 140);
    detached.Put(Fixture::base + 0x18c, detached.cursor);
    const auto detached_result = Run(&detached);
    assert(std::none_of(detached_result.second.begin(), detached_result.second.end(), [](const auto& line){return line.find("PooledWidget") != line.npos;}));
    Fixture hidden;
    hidden.Put(Fixture::Address(147) + 0xe9, uint8_t{1});
    const auto hidden_result = Run(&hidden);
    assert(std::any_of(hidden_result.second.begin(), hidden_result.second.end(), [](const auto& line){return line.starts_with("pruned ");}));
    assert(std::none_of(hidden_result.second.begin(), hidden_result.second.end(), [](const auto& line){return line.find("StartButton") != line.npos;}));
    Fixture unavailable;
    unavailable.Put(Fixture::base + 0x190, uintptr_t{0});
    assert(Run(&unavailable).first.starts_with("Reflection roots unavailable"));
    Fixture bad_fields;
    bad_fields.Put(Fixture::Address(4) + 0x50, Fixture::base + 0xdead0);
    assert(Run(&bad_fields).first.starts_with("UI field metadata incomplete"));
    {
        Fixture f;
        active = &f;
        f.Object(20,"SPCameraGameSystem",1,10);
        f.Object(22,"Function",1,0);
        f.Object(23,"SetIgnoreDither",22,20);
        f.Object(154,"Camera",20,140);
        f.Put(Fixture::Address(22)+0x58, int32_t{0x100});
        f.Put(Fixture::Address(23)+0x58, int32_t{2});
        f.Put(Fixture::Address(23)+0xc0, uint32_t{0x4420401});
        f.Put(Fixture::Address(23)+0xc4, uint8_t{2});
        f.Put(Fixture::Address(23)+0xc6, uint16_t{2});
        f.Put(Fixture::Address(23)+0xf8, Fixture::base+0xb000);
        const uintptr_t reason_flags = f.fields + 0x80 + (f.compact ? 0x38 : 0x40);
        f.AddFields(23, {{"In_IgnoreDither","BoolProperty",0,1,0x10000000000082ULL},{"Reason","EnumProperty",1,1,0x10000008000182ULL}});
        f.Put(Fixture::base + 0x18c, f.cursor);
        const auto before = f.data;
        const std::vector<capture::Range> ranges{{Fixture::base + 0x100, 0x100}};
        capture::Session ui(Read,ranges,Fixture::base,f.data.size(),true);
        for (unsigned i = 0; i < 1000 && !ui.Done(); ++i) ui.Step();
        assert(ui.MainWidget());
        capture::Session warm(Read,{},Fixture::base,f.data.size());
        read_count = 0;
        warm.BeginCameraBinding(&ui);
        assert(warm.Done() && warm.CameraSignature());
        const auto warm_reads = read_count;
        read_count = 0;
        assert(warm.CameraFunctionCurrent() && warm.CameraSignature());
        const auto repeat_reads = read_count;
        capture::Session cold(Read,ranges,Fixture::base,f.data.size());
        read_count = 0;
        cold.BeginCameraBinding();
        for (unsigned i = 0; i < 1000 && !cold.Done(); ++i) cold.Step();
        assert(cold.CameraSignature());
        assert(repeat_reads < warm_reads && warm_reads < read_count);
        const auto camera_serial = Fixture::base + 0x20000 + 154*sizeof(capture::Slot) + offsetof(capture::Slot, serial);
        f.Put(camera_serial,int32_t{2});
        capture::Session replaced(Read,{},Fixture::base,f.data.size());
        replaced.BeginCameraBinding(&ui);
        assert(!warm.CameraCurrent() && !replaced.Done());
        for (unsigned i = 0; i < 1000 && !replaced.Done(); ++i) replaced.Step();
        assert(replaced.CameraSignature() && replaced.Camera().serial == 2);
        f.Put(camera_serial,int32_t{1});
        assert(warm.CameraSignature());
        assert(warm.CameraFunctionFlagsOffset({Fixture::base+0xb000}) == 0xc0);
        assert(!warm.CameraFunctionFlagsOffset({Fixture::base+0xc000}));
        f.Put(Fixture::Address(23)+0xc0, uint32_t{0x4420001}); // Missing FUNC_Native.
        assert(!warm.CameraFunctionFlagsOffset({Fixture::base+0xb000}));
        f.Put(Fixture::Address(23)+0xc0, uint32_t{0x4420401});
        f.Put(Fixture::Address(23)+0xc6, uint16_t{3});
        assert(!warm.CameraFunctionFlagsOffset({Fixture::base+0xb000}));
        f.Put(Fixture::Address(23)+0xc6, uint16_t{2});
        silverpalace::camera::FadeOverride fade;
        std::vector<bool> requests;
        const auto method = [&](uintptr_t address, uintptr_t function, bool ignore) {
            assert(address == Fixture::Address(154) && function == Fixture::Address(23));
            requests.push_back(ignore);
        };
        assert(fade.Update(warm,true,method) && fade.active);
        assert(fade.Update(warm,true,method));
        // Never dispatch through a recycled function, even during release.
        const auto method_serial = Fixture::base + 0x20000 + 23*sizeof(capture::Slot) + offsetof(capture::Slot, serial);
        f.Put(method_serial, int32_t{2});
        assert(!warm.CameraSignature());
        assert(!fade.Update(warm,false,method) && fade.active && requests.size() == 1);
        f.Put(method_serial, int32_t{1});
        assert(fade.Update(warm,false,method) && !fade.active);
        assert(requests == std::vector<bool>({true,false}) && before == f.data);
        const capture::Identity pawn{Fixture::Address(31),31,1,0};
        assert(fade.Update(warm,true,method));
        assert(fade.Update(warm,true,method,pawn));
        assert(fade.Update(warm,true,method,pawn));
        assert(fade.Update(warm,true,method,pawn,true));
        assert(fade.Update(warm,true,method,pawn,true));
        assert(fade.Update(warm,false,method));
        assert(requests == std::vector<bool>({true,false,true,true,true,false}));
        requests.clear();
        // A camera mode reset can keep the same pawn, serial and view.
        assert(fade.Update(warm, true, method, pawn, false, 1000));
        assert(fade.Update(warm, true, method, pawn, false, 1249));
        assert(requests.size() == 1);
        assert(fade.Update(warm, true, method, pawn, false, 1250));
        assert(requests.size() == 2);
        auto replacement = pawn;
        ++replacement.serial;
        assert(fade.Update(warm, true, method, replacement, false, 1251));
        assert(fade.Update(warm, false, method, replacement, false, 3002));
        assert(fade.Update(warm, false, method, replacement, false, 9000));
        assert(requests == std::vector<bool>({true, true, true, false}));
        requests.clear();
        f.Put(reason_flags, uint64_t{0x180}); // A mutable output does not match the request.
        capture::Session mismatch(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, f.data.size());
        mismatch.BeginCameraBinding();
        for (unsigned i = 0; i < 1000 && !mismatch.Done(); ++i) mismatch.Step();
        assert(mismatch.CameraCurrent() && !fade.Update(mismatch,true,method) && !fade.active && requests.empty());
        f.Put(reason_flags, uint64_t{0x10000008000182ULL});
        assert(fade.Update(warm,true,method));
        f.Put(Fixture::base + 0x20000 + 154*sizeof(capture::Slot) + offsetof(capture::Slot, serial), int32_t{2});
        assert(!fade.Update(warm,false,method) && !fade.active && requests.size() == 1);
    }
    Fixture bad_link;
    bad_link.Put(Fixture::Address(149) + 0x40, Fixture::Address(145));
    const auto broken = Run(&bad_link);
    assert(std::none_of(broken.second.begin(),broken.second.end(),[](const auto& s){return s.find("field=child") != s.npos;}));
    for (bool preserved : {false,true}) for (bool compact : {false,true}) {
        Fixture fixture(preserved,compact);
        fixture.Object(140, "/Engine/Transient", 14, -1);
        fixture.Object(16, "/Script/SPGameUINavigation", 2, -1);
        fixture.Object(17, "UINavigationManager", 1, 16);
        fixture.Put(Fixture::Address(17) + (preserved ? 0x48 : 0x40), Fixture::Address(14));
        fixture.Put(Fixture::Address(17) + (preserved ? 0x60 : 0x58), int32_t{0x380});
        fixture.AddFields(11, {{"SPGameMainWidget","ObjectProperty",0x68,8},{"NavigationManager","ObjectProperty",0x70,8}});
        fixture.Object(18, "SPRoleManagerSystem", 1, 10);
        fixture.Object(154, "RoleManager", 18, 140);
        fixture.Object(155, "PreviewRole", 18, 145);
        fixture.Object(152, "NavigationManager", 17, 144);
        fixture.Put(Fixture::Address(144) + 0x70, Fixture::Address(152));
        fixture.Put(Fixture::base + 0x18c, fixture.cursor);
        active = &fixture;
        const auto before = fixture.data;
        capture::Session session(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, fixture.data.size(), true);
        for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
        assert(session.Done() && session.MainWidget() && before == fixture.data);
        assert(session.RoleManager() && session.RoleManager()->address == Fixture::Address(154));
        fixture.Put(Fixture::Address(154) + (preserved ? 40 : 32), Fixture::Address(145));
        assert(!session.RoleManager());
        read_count = 0;
        const auto initial = session.NavigationManager();
        const auto initial_reads = read_count;
        read_count = 0;
        assert(initial && initial->address == Fixture::Address(152) && session.NavigationManager() == initial);
        assert(read_count < initial_reads && read_count < 20);
        fixture.Put(Fixture::Address(144) + 0x68, uintptr_t{});
        assert(!session.NavigationManager());
        fixture.Put(Fixture::Address(144) + 0x68, Fixture::Address(145));
        assert(session.NavigationManager() == initial);
        fixture.Put(Fixture::Address(144) + 0x70, Fixture::Address(148));
        assert(!session.NavigationManager()); // Same-size UObject of the wrong class is not the manager.
        fixture.Object(153, "ReplacementNavigationManager", 17, 144);
        fixture.Put(Fixture::base + 0x18c, fixture.cursor);
        fixture.Put(Fixture::Address(144) + 0x70, Fixture::Address(153));
        assert(session.NavigationManager() && session.NavigationManager()->address == Fixture::Address(153));
        silverpalace::ui_hide::Target target(Read, *session.MainWidget());
        silverpalace::ui_hide::State state{};
        assert(target.OwnsRoot() && target.Read(&state) == silverpalace::ui_hide::Access::Live);
        assert(state.opacity == 1.f && state.visibility == 0);
        // Reflected readback must track both properties without a Slate getter.
        const auto root = *session.MainWidget();
        const auto baseline = state;
        fixture.Put(root.widget.address + root.opacity_offset, 0.f);
        fixture.Put(root.widget.address + root.visibility_offset, uint8_t{2});
        assert(target.Read(&state) == silverpalace::ui_hide::Access::Live && state.opacity == 0.f && state.visibility == 2);
        fixture.Put(root.widget.address + root.opacity_offset, baseline.opacity);
        fixture.Put(root.widget.address + root.visibility_offset, baseline.visibility);
        assert(target.Read(&state) == silverpalace::ui_hide::Access::Live && state == baseline);
        const auto root_node = session.DescribeWidget(*session.MainWidget(), Fixture::Address(145), 0, {});
        assert(root_node);
        const auto canvas = session.Children(*root_node);
        assert(canvas.size() == 1);
        const auto buttons = session.Children(canvas.front());
        assert(buttons.size() == 1 && buttons.front().name == "StartButton");
        silverpalace::ui_hide::Target child(Read, buttons.front().binding);
        silverpalace::ui_hide::Target parent_target(Read, canvas.front().binding);
        assert(parent_target.OwnsRoot());
        read_count = 0;
        assert(child.OwnsRoot());
        const auto full_path_reads = read_count;
        read_count = 0;
        assert(child.OwnsRoot(&parent_target) && read_count < full_path_reads);
        assert(child.OwnsRoot() && child.Read(&state) == silverpalace::ui_hide::Access::Live && state.opacity == .5f);
        std::unordered_map<uintptr_t, capture::WidgetNode> hierarchy{{Fixture::Address(145), *root_node},
            {Fixture::Address(147), canvas.front()}, {Fixture::Address(148), buttons.front()}};
        const auto path = silverpalace::ui_widgets::FocusPath(Read, hierarchy, Fixture::Address(148));
        assert((path == std::vector<uintptr_t>{Fixture::Address(148), Fixture::Address(147), Fixture::Address(145)}));
        assert(std::find(path.begin(), path.end(), Fixture::Address(150)) == path.end()); // No sibling selection.
        assert(silverpalace::ui_widgets::FocusPath(Read, hierarchy, Fixture::Address(150)).empty());
        fixture.Put(Fixture::Address(148) + 0xf0, 0.f);
        assert(silverpalace::ui_widgets::FocusPath(Read, hierarchy, Fixture::Address(148)) == path); // Auto-hidden remains navigable.
        for (uint8_t visibility : {1,2}) {
            fixture.Put(Fixture::Address(148) + 0xe9, visibility);
            assert(silverpalace::ui_widgets::FocusPath(Read, hierarchy, Fixture::Address(148)).empty());
        }
        fixture.Put(Fixture::Address(148) + 0xe9, uint8_t{0});
        fixture.Put(Fixture::Address(148) + 0xf0, .5f);
        hierarchy.at(Fixture::Address(147)).parent = Fixture::Address(148);
        assert(silverpalace::ui_widgets::FocusPath(Read, hierarchy, Fixture::Address(148)).empty()); // Broken/cyclic snapshot.
        hierarchy.at(Fixture::Address(147)).parent = Fixture::Address(145);
        // Reparenting invalidates ownership without making the still-live object
        // unavailable for restoration. Restoring it cannot touch a replacement.
        fixture.Put(Fixture::Address(149) + 0x40, Fixture::Address(145));
        assert(parent_target.OwnsRoot() && !child.OwnsRoot(&parent_target));
        assert(!child.OwnsRoot() && child.Read(&state) == silverpalace::ui_hide::Access::Live);
        assert(silverpalace::ui_widgets::FocusPath(Read, hierarchy, Fixture::Address(148)).empty());
        fixture.Put(Fixture::Address(149) + 0x40, Fixture::Address(147));
        assert(child.OwnsRoot());
        // Plain UMG panels/images often have no allocated weak serial. They
        // are valid through the live slot, header and owning widget-tree path.
        const auto serial_address = Fixture::base + 0x20000 + 148 * sizeof(capture::Slot) + 16;
        fixture.Put(serial_address, int32_t{0});
        auto lazy_binding = buttons.front().binding;
        lazy_binding.widget.serial = 0;
        silverpalace::ui_hide::Target lazy_child(Read, lazy_binding);
        assert(lazy_child.OwnsRoot() && lazy_child.Read(&state) == silverpalace::ui_hide::Access::Live);
        fixture.Put(serial_address, int32_t{23});
        assert(lazy_child.Read(&state) == silverpalace::ui_hide::Access::Live);
        fixture.Put(serial_address, int32_t{24});
        assert(lazy_child.Read(&state) == silverpalace::ui_hide::Access::Retired);
        fixture.Put(serial_address, int32_t{1});
        fixture.Put(Fixture::Address(147) + 0x188, int32_t{0});
        assert(!child.OwnsRoot()); // Removed last slot may leave its pointer in capacity storage.
        fixture.Put(Fixture::Address(147) + 0x188, int32_t{1});
        assert(child.OwnsRoot());
        fixture.Object(151, "ReplacementScreen", 5, 144);
        fixture.Put(Fixture::Address(151) + 0xf0, .75f);
        fixture.Put(Fixture::base + 0x18c, fixture.cursor);
        fixture.Put(Fixture::Address(144) + 0x68, Fixture::Address(151));
        const auto replacement = session.RefreshMainWidget();
        assert(replacement && replacement->widget.address == Fixture::Address(151));
        assert(!target.OwnsRoot() && target.Read(&state) == silverpalace::ui_hide::Access::Live);
        fixture.Put(Fixture::base + 0x20000 + 145 * sizeof(capture::Slot) + 16, int32_t{2});
        assert(target.Read(&state) == silverpalace::ui_hide::Access::Retired);
    }
    {
        // A switcher's inactive page remains a live UObject tree. It must not
        // reveal notifications/quests or report controller focus.
        Fixture fixture;
        fixture.Object(18, "WidgetSwitcher", 1, 3);
        fixture.Put(Fixture::Address(18) + 0x40, Fixture::Address(6));
        fixture.Put(Fixture::Address(18) + 0x58, int32_t{0x380});
        fixture.AddFields(18, {{"ActiveWidgetIndex","IntProperty",0x200,4}});
        fixture.Object(147, "RootSwitcher", 18, 146);
        fixture.Put(Fixture::Address(147) + 0x200, int32_t{0});
        fixture.Put(Fixture::base + 0x18c, fixture.cursor);
        active = &fixture;
        capture::Session session(Read, {{Fixture::base + 0x100,0x100}}, Fixture::base, fixture.data.size(), true);
        for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
        assert(session.MainWidget());
        auto root = session.DescribeWidget(*session.MainWidget(), Fixture::Address(145), 0, {});
        assert(root);
        auto panel = session.Children(*root); assert(panel.size() == 1);
        auto buttons = session.Children(panel.front()); assert(buttons.size() == 1);
        assert(buttons.front().active_index_field == Fixture::Address(147) + 0x200 && buttons.front().active_index == 0);
        std::unordered_map<uintptr_t, capture::WidgetNode> tree{{Fixture::Address(145), *root},
            {Fixture::Address(147), panel.front()}, {Fixture::Address(148), buttons.front()}};
        const auto unmodified = [](uintptr_t, silverpalace::ui_hide::State state) { return state; };
        std::byte storage[2048];
        std::pmr::monotonic_buffer_resource scratch(storage, sizeof(storage), std::pmr::null_memory_resource());
        std::pmr::unordered_map<uintptr_t, bool> cache(&scratch);
        assert(silverpalace::ui_widgets::GameVisible(Read, tree, Fixture::Address(148), &cache, unmodified));
        assert(!silverpalace::ui_widgets::FocusPath(Read, tree, Fixture::Address(148)).empty());
        fixture.Put(Fixture::Address(147) + 0x200, int32_t{1}); cache.clear();
        assert(!silverpalace::ui_widgets::GameVisible(Read, tree, Fixture::Address(148), &cache, unmodified));
        assert(silverpalace::ui_widgets::FocusPath(Read, tree, Fixture::Address(148)).empty());
        assert(silverpalace::ui_widgets::GameVisible(Read, tree, Fixture::Address(147), &cache, unmodified)); // Siblings/parent unaffected.
        fixture.Put(Fixture::Address(147) + 0x200, int32_t{0});
        fixture.Put(Fixture::Address(147) + 0xf0, 0.f); cache.clear();
        assert(!silverpalace::ui_widgets::GameVisible(Read, tree, Fixture::Address(148), &cache, unmodified));
        cache.clear();
        assert(silverpalace::ui_widgets::GameVisible(Read, tree, Fixture::Address(148), &cache,
            [](uintptr_t address, silverpalace::ui_hide::State state) {
                if (address == Fixture::Address(147)) state.opacity = 1.f; // Owned auto-hide, not the game's intent.
                return state;
            }));
        fixture.Put(Fixture::Address(145) + 0xe9, uint8_t{1}); cache.clear();
        assert(!silverpalace::ui_widgets::GameVisible(Read, tree, Fixture::Address(148), &cache,
            [](uintptr_t address, silverpalace::ui_hide::State state) {
                if (address == Fixture::Address(147)) state.opacity = 1.f;
                return state;
            }));
        assert(silverpalace::ui_widgets::FocusPath(Read, tree, Fixture::Address(148)).empty());
    }
    {
        // Generated list entries are not UPanelWidget Slots. Follow only the
        // reflected active pool and bind an entry's semantic icon identity.
        for (bool malformed : {false, true}) {
            Fixture pool;
            pool.Object(18, "ScriptStruct", 1, 0);
            pool.Object(19, "UserWidgetPool", 18, 3);
            pool.Object(20, "/Script/SlateCore", 2, -1);
            pool.Object(21, "SlateBrush", 18, 20);
            pool.Object(22, "UniFallView", 1, 3);
            pool.Object(23, "ActivityEntry", 1, 3);
            pool.Object(24, "Image", 1, 3);
            pool.Object(25, "/Game/IconA", 2, -1);
            pool.Object(27, "/Game/IconB", 2, -1);
            pool.Put(Fixture::Address(19) + 0x58, int32_t{malformed ? 0x30 : 0x40});
            pool.Put(Fixture::Address(21) + 0x58, int32_t{0x40});
            for (int type : {22,23,24}) {
                pool.Put(Fixture::Address(type) + 0x58, int32_t{0x380});
                pool.Put(Fixture::Address(type) + 0x40, Fixture::Address(type == 23 ? 5 : 4));
            }
            pool.AddFields(19, {{"ActiveWidgets","ArrayProperty",0,16},{"InactiveWidgets","ArrayProperty",16,16}});
            pool.AddFields(21, {{"ResourceObject","ObjectProperty",0x20,8}});
            pool.AddFields(22, {{"EntryWidgetPool","StructProperty",0x1a0,0x40}});
            pool.AddFields(23, {{"Image","ObjectProperty",0x300,8}});
            pool.AddFields(24, {{"Brush","StructProperty",0x180,0x40}});
            pool.Object(148, "MenuList", 22, 146);
            pool.Object(151, "ActiveEntry", 23, 148);
            pool.Object(152, "InactiveEntry", 23, 148);
            pool.Object(153, "Image", 24, 151);
            pool.Object(154, "IconA", 14, 25);
            pool.Object(155, "IconB", 14, 27);
            pool.Put(Fixture::Address(148) + 0x1a0, capture::Array{Fixture::base + 0x2a000,1,1});
            pool.Put(Fixture::Address(148) + 0x1b0, capture::Array{Fixture::base + 0x2a010,1,1});
            pool.Put(Fixture::base + 0x2a000, Fixture::Address(151));
            pool.Put(Fixture::base + 0x2a010, Fixture::Address(152));
            pool.Put(Fixture::Address(151) + 0x300, Fixture::Address(153));
            pool.Put(Fixture::Address(153) + 0x1a0, Fixture::Address(154));
            pool.Put(Fixture::base + 0x18c, pool.cursor);
            active = &pool;
            capture::Session session(Read, {{Fixture::base + 0x100,0x100}}, Fixture::base, pool.data.size(), true);
            for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
            assert(session.MainWidget());
            auto root = session.DescribeWidget(*session.MainWidget(), Fixture::Address(145), 0, {});
            assert(root);
            auto canvas = session.Children(*root); assert(canvas.size() == 1);
            auto list = session.Children(canvas.front()); assert(list.size() == 1);
            auto entries = session.Children(list.front());
            if (malformed) { assert(entries.empty()); continue; }
            assert(entries.size() == 1 && entries.front().binding.widget.address == Fixture::Address(151));
            auto icon = session.WidgetImageResource(entries.front(), "Image");
            assert(icon && icon->path == "/Game/IconA.IconA");
            auto binding = entries.front().binding;
            binding.edges.insert(binding.edges.end(), icon->edges.begin(), icon->edges.end());
            silverpalace::ui_hide::Target target(Read, binding);
            silverpalace::ui_hide::State state{};
            assert(target.OwnsRoot());
            pool.Put(Fixture::Address(153) + 0x1a0, Fixture::Address(155));
            assert(!target.OwnsRoot() && target.Read(&state) == silverpalace::ui_hide::Access::Live);
            assert(session.WidgetImageResource(entries.front(), "Image")->path == "/Game/IconB.IconB");
            pool.Put(Fixture::Address(153) + 0x1a0, Fixture::Address(154));
            assert(target.OwnsRoot());
            pool.Put(Fixture::Address(148) + 0x1a8, int32_t{0});
            assert(!target.OwnsRoot() && session.Children(list.front()).empty());
            pool.Put(Fixture::Address(148) + 0x1a8, int32_t{1});
            pool.Put(Fixture::base + 0x2a000, Fixture::Address(152));
            assert(!target.OwnsRoot());
            pool.Put(Fixture::base + 0x2a000, Fixture::Address(151));
            assert(target.OwnsRoot());
            pool.Put(Fixture::Address(153) + 0x1a0, uintptr_t{0});
            assert(!session.WidgetImageResource(entries.front(), "Image"));
        }
    }
    {
        Fixture fixture;
        fixture.Object(140, "/Engine/Transient", 14, -1);
        fixture.Object(150, "SecondUIManager", 11, 140);
        fixture.Put(Fixture::Address(150) + 0x68, Fixture::Address(145));
        fixture.Put(Fixture::base + 0x18c, fixture.cursor);
        active = &fixture;
        capture::Session session(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, fixture.data.size(), true);
        for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
        assert(session.Done() && !session.MainWidget());
    }
    for (const int index : {11, 144}) {
        // A derived manager can appear before or after its class metadata.
        Fixture fixture;
        active = &fixture;
        fixture.Object(150, "DerivedManager", 1, 10);
        fixture.Put(Fixture::Address(150) + 0x40, Fixture::Address(11));
        fixture.Put(Fixture::Address(150) + 0x58, int32_t{0x380});
        fixture.Object(144, "UIManager", 150, 140);
        if (index == 11) {
            for (int32_t slot : {11, 144}) {
                const auto address = Fixture::Address(slot == 11 ? 144 : 11);
                fixture.Put(Fixture::base + 0x20000 + slot * sizeof(capture::Slot), address);
                fixture.Put(address + 12, slot);
            }
        }
        fixture.Put(Fixture::base + 0x18c, fixture.cursor);
        capture::Session session(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, fixture.data.size(), true);
        for (unsigned i = 0; i < 1000 && !session.Done(); ++i) session.Step();
        assert(session.MainWidget() && session.MainWidget()->manager.index == index);
    }
    std::cout << "Read-only UI capture: layouts, manager/root links, missing metadata and invalid parent links PASS\n";
}
