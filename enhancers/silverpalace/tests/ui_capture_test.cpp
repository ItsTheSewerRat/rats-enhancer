// SPDX-License-Identifier: MIT
#include "../ui/capture.hpp"
#include "../camera/fade.hpp"
#include "../ui/target.hpp"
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
int main() {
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
        f.Put(reason_flags, uint64_t{0x180}); // A mutable output does not match the request.
        capture::Session mismatch(Read, {{Fixture::base + 0x100, 0x100}}, Fixture::base, f.data.size());
        mismatch.BeginCameraBinding();
        for (unsigned i = 0; i < 1000 && !mismatch.Done(); ++i) mismatch.Step();
        assert(mismatch.CameraCurrent() && !fade.Update(mismatch,true,method) && !fade.active && requests.size() == 2);
        f.Put(reason_flags, uint64_t{0x10000008000182ULL});
        assert(fade.Update(warm,true,method));
        f.Put(Fixture::base + 0x20000 + 154*sizeof(capture::Slot) + offsetof(capture::Slot, serial), int32_t{2});
        assert(!fade.Update(warm,false,method) && !fade.active && requests.size() == 3);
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
        assert(session.NavigationManager() && session.NavigationManager()->address == Fixture::Address(152));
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
        std::unordered_map<uintptr_t, bool> cache;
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
    std::cout << "Read-only UI capture: layouts, manager/root links, missing metadata and invalid parent links PASS\n";
}
