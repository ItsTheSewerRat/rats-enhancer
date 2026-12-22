// SPDX-License-Identifier: MIT
#include "../menu/controller.hpp"
#include "../ui/dpad.hpp"
#include "../ui/widgets/override.hpp"
#include "../ui/widgets/bool_call.hpp"
#include "../ui/widgets/events.hpp"
#include "../ui/widgets/geometry.hpp"
#include <rats/widget_visibility.hpp>
#include <cassert>
#include <iostream>
#include <set>
#include <vector>
#include <unordered_map>

namespace ui = silverpalace::ui_hide;
namespace policy = rats::ui::widgets;
struct Widget {
    ui::State state{4, .625f};
    ui::Access access = ui::Access::Live;
    bool owner = true, reject_opacity = false, reject_visibility = false, unreadable_after_write = false, notify_opacity = false;
    unsigned writes = 0, reads = 0;
    bool OwnsRoot() const { return owner; }
    ui::Access Read(ui::State* output) { ++reads; if (access == ui::Access::Live) *output = state; return access; }
    bool SetOpacity(float value) {
        if (reject_opacity) return false;
        ++writes; state.opacity = value;
        if (unreadable_after_write) { unreadable_after_write = false; access = ui::Access::Unreadable; }
        return true;
    }
    bool SetVisibility(uint8_t value) {
        if (reject_visibility) return false;
        ++writes; state.visibility = value;
        if (notify_opacity) state.opacity = .3f;
        return true;
    }
};
int main() {
    {
        silverpalace::dpad::MenuInput menu;
        const auto sample = [](WORD buttons) {
            XINPUT_STATE state{};
            state.dwPacketNumber = 17;
            state.Gamepad.wButtons = buttons;
            state.Gamepad.sThumbRX = 16000;
            state.Gamepad.bLeftTrigger = 51;
            return state;
        };
        auto state = sample(XINPUT_GAMEPAD_DPAD_UP);
        assert(!menu.Apply(0, 1000, true, &state));
        menu.Publish(1200, 0);
        // An already-held native press must not generate a second event.
        assert(!menu.Apply(0, 1001, true, &state) && state.Gamepad.wButtons == XINPUT_GAMEPAD_DPAD_UP);
        assert(menu.Apply(1, 1001, true, &state) && state.Gamepad.sThumbLY == 32767);
        state = sample(0);
        assert(!menu.Apply(0, 1002, true, &state));
        for (WORD button : {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN,
                 XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT}) {
            state = sample(button | XINPUT_GAMEPAD_A);
            assert(menu.Apply(0, 1010, true, &state));
            const auto& pad = state.Gamepad;
            assert(pad.wButtons == XINPUT_GAMEPAD_A);
            assert(pad.sThumbLX == (button == XINPUT_GAMEPAD_DPAD_LEFT ? -32767 : button == XINPUT_GAMEPAD_DPAD_RIGHT ? 32767 : 0));
            assert(pad.sThumbLY == (button == XINPUT_GAMEPAD_DPAD_UP ? 32767 : button == XINPUT_GAMEPAD_DPAD_DOWN ? -32767 : 0));
            assert(pad.bLeftTrigger == 51 && pad.sThumbRX == 16000 && state.dwPacketNumber != 17);
            for (unsigned i = 1; i < 10; ++i) {
                auto held = sample(button | XINPUT_GAMEPAD_A);
                menu.Publish(1210 + i, 0);
                assert(menu.Apply(0, 1010 + i, true, &held));
                assert(held.dwPacketNumber == state.dwPacketNumber && held.Gamepad.wButtons == XINPUT_GAMEPAD_A);
                assert(held.Gamepad.sThumbLX == pad.sThumbLX && held.Gamepad.sThumbLY == pad.sThumbLY);
            }
            state = sample(0);
            assert(!menu.Apply(0, 1020, true, &state) && !state.Gamepad.sThumbLX && !state.Gamepad.sThumbLY);
        }
        for (WORD buttons : {XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_UP,
                 XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT,
                 XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_BACK}) {
            state = sample(buttons);
            assert(!menu.Apply(0, 1020, true, &state) && state.Gamepad.wButtons == buttons && state.dwPacketNumber == 17);
        }
        state = sample(XINPUT_GAMEPAD_DPAD_LEFT);
        state.Gamepad.sThumbLY = -30000;
        assert(!menu.Apply(0, 1020, true, &state) && state.Gamepad.sThumbLY == -30000);
        state = sample(XINPUT_GAMEPAD_DPAD_UP);
        assert(!menu.Apply(0, 1021, false, &state) && !menu.Apply(0, 1022, true, &state));
        state = sample(XINPUT_GAMEPAD_DPAD_DOWN);
        assert(!menu.Apply(0, 1220, true, &state));
        menu.Reset();
        assert(!menu.Apply(0, 1221, true, &state));
    }
    {
        silverpalace::dpad::MenuInput menu;
        // A panel can appear or disappear between button down and up.
        // Neither transition should send the held press to a new handler.
        for (WORD key : {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN,
                 XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT}) {
            XINPUT_STATE state{};
            state.Gamepad.wButtons = key;
            menu.Publish(2000, key);
            assert(!menu.Apply(0, 1820, true, &state));
            assert(state.Gamepad.wButtons == key && !state.Gamepad.sThumbLX && !state.Gamepad.sThumbLY);
            menu.Publish(2000, 0);
            assert(!menu.Apply(0, 1840, true, &state));
            state.Gamepad.wButtons = 0;
            assert(!menu.Apply(0, 1860, true, &state));
            state.Gamepad.wButtons = key;
            assert(menu.Apply(0, 1880, true, &state));
            menu.Publish(2000, key);
            state = {};
            state.Gamepad.wButtons = key;
            assert(menu.Apply(0, 1900, true, &state) && !state.Gamepad.wButtons);
            state = {};
            assert(!menu.Apply(0, 1920, true, &state));
        }
        menu.Publish(2000, XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_RIGHT);
        XINPUT_STATE state{};
        state.Gamepad.wButtons = XINPUT_GAMEPAD_DPAD_DOWN;
        assert(!menu.Apply(0, 1940, true, &state));
        state.Gamepad.wButtons = XINPUT_GAMEPAD_DPAD_LEFT;
        assert(menu.Apply(0, 1960, true, &state) && state.Gamepad.sThumbLX == -32767);
    }
    {
        // City Property must send exactly one of stick Left and native Left.
        // Changing LT or opening another panel cannot reroute a held press.
        silverpalace::dpad::MenuInput menu;
        constexpr WORD left = XINPUT_GAMEPAD_DPAD_LEFT;
        const auto read = [&](WORD key, BYTE trigger) {
            XINPUT_STATE state{};
            state.Gamepad.wButtons = key;
            state.Gamepad.bLeftTrigger = trigger;
            menu.Apply(0, 1000, true, &state);
            assert(state.Gamepad.bLeftTrigger == trigger);
            return state.Gamepad;
        };
        menu.Publish(1200, silverpalace::dpad::MenuInput::city_property);
        auto pad = read(left, 255);
        assert(pad.wButtons == left && !pad.sThumbLX);
        assert(read(left, 0).wButtons == left);
        menu.Publish(1200, 0);
        assert(read(left, 0).wButtons == left);
        read(0, 0);
        assert(read(left, 255).sThumbLX == -32767);
        read(0, 0);
        menu.Publish(1200, silverpalace::dpad::MenuInput::city_property | left);
        pad = read(left, XINPUT_GAMEPAD_TRIGGER_THRESHOLD);
        assert(!pad.wButtons && pad.sThumbLX == -32767);
        assert(read(left, 255).sThumbLX == -32767);
        read(0, 255);
        assert(read(left, 255).wButtons == left);
        read(0, 0);
        assert(read(XINPUT_GAMEPAD_DPAD_RIGHT, 255).sThumbLX == 32767);
    }
    {
        silverpalace::ControllerInput pads;
        unsigned calls = 0;
        WORD buttons = 1;
        DWORD result = ERROR_SUCCESS;
        auto sample = [&](unsigned now, bool allowed = true) {
            pads.Sample(now, allowed, [&](DWORD i, XINPUT_STATE* state) -> DWORD {
                ++calls;
                state->Gamepad.wButtons = buttons;
                return i == 2 ? result : ERROR_DEVICE_NOT_CONNECTED;
            });
        };
        sample(0);
        assert(calls == 4 && !pads.Matches(1));
        buttons = 3;
        sample(1);
        assert(calls == 5 && pads.Matches(3) && pads.Matches(2) && !pads.Matches(1));
        for (unsigned i = 2; i < 120; ++i) sample(i);
        assert(calls == 123 && !pads.Matches(3));
        sample(1000);
        assert(calls == 127);
        result = ERROR_GEN_FAILURE;
        sample(1001);
        result = ERROR_SUCCESS;
        sample(1002);
        assert(calls == 129 && !pads.Matches(3));
        buttons = 7;
        sample(1003, false);
        assert(!pads.Matches(4));
        sample(1004);
        assert(!pads.Matches(4));
        result = ERROR_DEVICE_NOT_CONNECTED;
        sample(1005);
        result = ERROR_SUCCESS;
        buttons = 4;
        sample(2005);
        assert(!pads.Matches(4));
    }
    {
        namespace model = silverpalace::ui_widgets;
        model::CandidateIndex index;
        std::vector<size_t> candidates;
        for (size_t i = 0; i < model::no_control; ++i) {
            const auto& d = model::definitions[i];
            for (const char* path : {d.child, d.additional_child}) {
                if (!path) continue;
                const std::string_view full(path);
                index.Find(full.substr(full.rfind('/') + 1), d.owner, d.group == 1 ? i : model::no_control, &candidates);
                assert(std::is_sorted(candidates.begin(), candidates.end()));
                assert(std::count(candidates.begin(), candidates.end(), i) == 1);
            }
        }
        index.Find("Unrelated", "Unrelated", model::no_control, &candidates);
        assert(candidates.empty());

        constexpr std::string_view number_pop =
            "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_BattleDynamicUI/UMG_BattleDynamicUI_NumberPop.UMG_BattleDynamicUI_NumberPop_C";
        index.Find("UMG_BattleDynamicUI_NumberPop", number_pop, model::no_control, &candidates);
        assert(candidates.size() == 1);
        const auto& damage = model::definitions[candidates.front()];
        assert(std::string_view(damage.id) == "damage-counter" && damage.group == 4 && !*damage.child);
        assert((damage.capabilities & policy::Combat) && !(damage.capabilities & policy::Hover));
        for (auto type : {"/Script/SPGameFramework.BattleNumericWidget",
                          "/Game/UI/Common/UIBP_P/CommonUI/UMG_ExecutionMark.UMG_ExecutionMark_C",
                          "/Game/UI/Test/UMG_BattleDynamicUI_NumberPop.UMG_BattleDynamicUI_NumberPop_C"}) {
            index.Find("UMG_BattleDynamicUI_NumberPop", type, model::no_control, &candidates);
            assert(candidates.empty());
        }
        Widget numbers;
        ui::WidgetOverride visibility;
        const auto normal = numbers.state;
        policy::Timer timer;
        policy::Rule rule;
        rule.mode = 1;
        assert(timer.Hidden(rule, 0, {.combat = true}));
        assert(visibility.Apply(&numbers, true, 0.f));
        assert(numbers.state.visibility == 2 && numbers.state.opacity == 0.f);
        assert(visibility.Restore(&numbers) && numbers.state == normal);

        // DescribeWidget keeps the FName number separate from the base name.
        std::unordered_map<uintptr_t, silverpalace::ui_capture::WidgetNode> tree;
        tree[2].parent = 1;
        tree[2].type_path = "/Script/UMG.Overlay";
        const auto part = [&](const char* owner, const char* name, uint32_t number = 0) -> std::string_view {
            tree[1].type_path = owner;
            auto& node = tree[3];
            node.parent = 2;
            node.name = name;
            node.binding.header.number = number;
            index.Find(name, node.type_path, model::no_control, &candidates);
            for (const auto i : candidates) {
                const auto& d = model::definitions[i];
                if (!d.extra_parts.empty() && model::MatchesPart(tree, node, d)) {
                    assert(d.group == 8);
                    return d.id;
                }
            }
            return {};
        };
        for (const char* owner : {model::dialogue_owner, model::call_owner, model::call_alt_owner}) {
            assert(part(owner, "Name") == "dialogue-speaker");
            assert(part(owner, "Image", 277) == "dialogue-background");
            assert(part(owner, "SPRichTextBlock_Hypertext").empty());
            assert(part(owner, "Image", 215).empty());
        }
        assert(part(model::subtitle_owner, "Name", 2) == "dialogue-speaker");
        assert(part(model::subtitle_owner, "Name", 3) == "dialogue-speaker");
        assert(part(model::subtitle_owner, "Name", 4).empty());
        assert(part(model::dialogue_owner, "Mask") == "dialogue-background");
        assert(part(model::dialogue_owner, "Name_SizeSupport").empty());
        assert(part(model::dialogue_owner, "Image", 4).empty());
        assert(part(model::dialogue_owner, "Image_BG").empty());
        assert(part(model::background_parts[3].owner.data(), "Img_Deco_Bg") == "dialogue-background");
        assert(part(model::background_parts[4].owner.data(), "Img_BG") == "dialogue-background");
        tree[2].type_path = "/Game/UI/Choices.Choices_C";
        assert(part(model::dialogue_owner, "Name").empty());
        assert(part(model::dialogue_owner, "Image", 277).empty());

        constexpr std::string_view nav = "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_NavigationTrack/";
        for (const std::string type : {"UMG_NavigationTrack_Default", "UMG_NavigationTrack_HookPoint",
                                      "UMG_NavigationTrack_EnemyMark", "UMG_Navigation_TrackPanel"}) {
            index.Find(type, std::string(nav) + type + "." + type + "_C", model::no_control, &candidates);
            if (type != "UMG_NavigationTrack_Default") { assert(candidates.empty()); continue; }
            assert(candidates.size() == 1);
            const auto& markers = model::definitions[candidates.front()];
            assert(std::string_view(markers.id) == "quest-markers" && markers.group == 2 && !*markers.child);
        }
    }
    {
        namespace model = silverpalace::ui_widgets;
        std::set<std::string_view> ids, icons;
        for (const auto& definition : model::definitions) {
            assert(ids.insert(definition.id).second);
            const std::string_view id = definition.id;
            const auto expected = id == "damage-counter" ? model::visual & ~policy::Hover : model::visual;
            assert((definition.capabilities & model::visual) == expected);
            assert(bool(definition.capabilities & policy::Combat) ==
                   (definition.group == 4 || definition.group == 5 || id == "radar" || id.starts_with("radar-") || id == "monster-radar"));
            if (id == "activity-left-1") {
                assert(definition.group == 3 && !*definition.child && !definition.icon_resource);
                assert(std::string_view(definition.owner).ends_with("/UMG_ActivityButtonList_Left.UMG_ActivityButtonList_Left_C"));
                assert(std::string_view(definition.legacy_settings) == "activity-left");
                assert(definition.capabilities & policy::Notification);
            }
            if (id == "quest-button") {
                assert(std::string_view(definition.child) == "TaskIcon");
                assert(std::string_view(definition.input_peer) == "Task_Button");
            }
            if (std::string_view(definition.id) == "uid") {
                assert(std::string_view(definition.child) == "Txt_UIDContent");
                assert(definition.additional_child && std::string_view(definition.additional_child) == "Txt_UIDDesc");
            }
            if (std::string_view(definition.id) == "uid-ping-separator") {
                assert(definition.group == 0 && definition.capabilities == model::visual);
                assert(std::string_view(definition.owner).ends_with(".UMG_Common_BottomPlayerInfo_C"));
                assert(std::string_view(definition.child) == "Img_Line" && !definition.additional_child);
            }
            if (definition.icon_resource) assert(icons.insert(definition.icon_resource).second);
            assert(std::string_view(definition.child) != "Next_Button");
            assert(std::string_view(definition.child) != "SPRichTextBlock_Hypertext_SizeSupport");
            if (definition.quest_watch) assert(definition.capabilities & policy::Quest);
            if (definition.capabilities & (policy::Hover | policy::Focus | policy::Quest | policy::Notification))
                assert(definition.capabilities & policy::AutoHide);
        }
        assert(ids.contains("uid") && ids.contains("uid-ping-separator") && ids.contains("ping"));
        assert(ids.contains("quest-button"));
        const auto& map = model::definitions[model::minimap_index];
        assert(!*map.child && std::string_view(map.owner).ends_with("/UMG_MiniMap.UMG_MiniMap_C"));
        assert(std::string_view(map.input_peer) == "Button_MiniMap");
        assert(ids.contains("minimap-image") && ids.contains("minimap-icons") && ids.contains("minimap-tracked"));
        for (const auto& entry : model::definitions) {
            const std::string_view id = entry.id;
            assert((model::MapParent(entry) == model::minimap_index) == id.starts_with("minimap-"));
            assert((model::MapParent(entry) == model::radar_index) == id.starts_with("radar-"));
            if (model::MapParent(entry) != model::no_control) assert(!entry.input_peer);
            if (id == "weather") {
                assert(model::MapParent(entry) == model::no_control);
                assert(std::string_view(entry.additional_child) == "Weather");
            }
            if (id == "minimap-icons") assert(std::string_view(entry.child) == "CanvasPanel_TagPool");
            if (id == "minimap-tracked") assert(std::string_view(entry.child) == "CanvasPanel_TrackTagPool");
        }
        struct Node { std::string_view name, type_path; uintptr_t parent; };
        std::unordered_map<uintptr_t, Node> tree{
            {1, {"Map",model::minimap_owner,0}}, {2, {"Canvas","",1}},
            {3, {"Frame","",2}}, {4, {"Btn_Weather","",2}}, {5, {"Weather","",4}},
            {6, {"UMG_MapView","",2}}, {7, {"Hero","",8}}, {8, {"Other","",0}}};
        tree[10] = {"Battle",model::radar_owner,2};
        tree[11] = {"Canvas","",10};
        tree[12] = {"UMG_MapView","",11};
        tree[13] = {"CanvasPanel_EnemyPool","",11};
        tree[14] = {"CanvasPanel_TagPool","",11};
        tree[15] = {"Hero","",11};
        tree[16] = {"Frame","",11};
        tree[17] = {"CanvasPanel_TagPool","",2};
        tree[18] = {"Hero","",2};
        tree[19] = {"FX_SilverRadar_MainWave","",2};
        tree[20] = {"FX_SilverRadar_ViceWave","",2};
        auto targets = model::MapTargets(tree);
        auto id_at = [&](uintptr_t address) { return std::string_view(model::definitions[targets.at(address)].id); };
        assert(!targets.contains(1) && !targets.contains(2) && !targets.contains(10) && !targets.contains(11));
        assert(id_at(3) == "minimap" && id_at(4) == "weather" && !targets.contains(5));
        assert(id_at(6) == "minimap-image" && !targets.contains(7));
        assert(id_at(12) == "radar-image" && id_at(13) == "radar-enemies");
        assert(id_at(14) == "radar-tracked" && id_at(15) == "radar-player" && id_at(16) == "radar");
        assert(id_at(17) == "minimap-icons" && id_at(18) == "minimap-player");
        assert(id_at(19) == "monster-radar" && id_at(20) == "collection-radar");
        tree[5] = {"Weather","",9}; tree[9] = {"WeatherWrapper","",2};
        targets = model::MapTargets(tree);
        assert(!targets.contains(9) && id_at(4) == "weather" && id_at(5) == "weather");
        tree[21] = {"Clock","",2};
        tree[22] = {"Face","",21};
        tree[23] = {"Ring","",21};
        tree[24] = {"Hands","",21};
        tree[25] = {"Img_TimePointer","",24};
        tree[26] = {"Button_MiniMap","",2};
        tree[4].parent = tree[9].parent = 21;
        targets = model::MapTargets(tree);
        assert(id_at(21) == "weather" && !targets.contains(4) && !targets.contains(5));
        assert(!targets.contains(22) && !targets.contains(23) && !targets.contains(25) && id_at(3) == "minimap");
        assert(id_at(26) == "minimap" && id_at(12) == "radar-image");
        tree[25].parent = 2;
        targets = model::MapTargets(tree);
        assert(id_at(25) == "weather" && id_at(3) == "minimap");
        model::PaintGeometry rect{20,10,1,0,0,0,0,2,0,0,2,100,50};
        assert(rect.Contains(100,50) && rect.Contains(139,69));
        assert(!rect.Contains(140,50) && !rect.Contains(99,60));
        rect.xx = rect.yy = 0;
        assert(!rect.Contains(100,50));
        rect.xy = 1; rect.yx = -1;
        assert(rect.Contains(91,69) && !rect.Contains(90,69));

        policy::Timer button{}, log{};
        policy::Rule hover_rule{};
        hover_rule.mode = 2; hover_rule.delay_seconds = 3; hover_rule.reveal_hover = true;
        assert(!button.Hidden(hover_rule, 0, {}) && !log.Hidden(hover_rule, 0, {}));
        assert(!button.Hidden(hover_rule, 4000, {.hover = true, .group_hover = true}));
        assert(log.Hidden(hover_rule, 4000, {.group_hover = true}));
        assert(button.Hidden(hover_rule, 7100, {.group_hover = true}));
        assert(!log.Hidden(hover_rule, 7100, {.hover = true, .group_hover = true}));
        hover_rule.reveal_group_hover = true;
        assert(!button.Hidden(hover_rule, 7200, {.group_hover = true}));

        policy::Timer timer{};
        policy::Rule rule{};
        rule.mode = 2; rule.delay_seconds = 3; rule.reveal_combat = true;
        assert(!timer.Hidden(rule, 0, {}) && timer.Hidden(rule, 3000, {}));
        assert(!timer.Hidden(rule, 4000, {.combat = true}));
        assert(!timer.Hidden(rule, 10000, {.combat = true}));
        assert(!timer.Hidden(rule, 12999, {}) && timer.Hidden(rule, 13000, {}));
        rule.mode = 1;
        assert(timer.Hidden(rule, 14000, {.combat = true}));
        assert(ids.contains("activity-left-1") && icons.size() == 13);
        assert(model::QuestText(model::MainQuest, "Text_ActionName"));
        assert(model::QuestText(model::PointOfInterest, "RichText_Operation"));
        assert(model::QuestText(model::Dungeon, "SPRichTextBlock_Tip"));
        assert(model::QuestText(model::Dungeon, "Txt_Requirement"));
        assert(!model::QuestText(model::MainQuest, "SPRichTextBlock_Tip"));
        assert(!model::QuestText(model::Dungeon, "Text_ActionName"));
        assert(!model::QuestText(model::MainQuest | model::PointOfInterest, "Text_Distance"));
        model::ContentEvent main, poi, dungeon;
        assert(main.Observe({1,2}, true));
        assert(!main.Observe({1,2}, true)); // Discovery/tick does not restart reveal.
        assert(!poi.Observe({3,4}, false)); // Hidden objectives don't reveal another panel.
        assert(poi.Observe({3,4}, true));
        assert(!main.Observe({1,2}, true));
        assert(dungeon.Observe({5,6}, true));
        assert(dungeon.Observe({7,8}, true)); // Progress update while auto-hidden.
        assert(!main.Observe({9,10}, false));
        assert(main.Observe({9,10}, true)); // The updated panel becomes active.
        const auto copied = main;
        assert(!main.Observe(copied.previous, true));
    }
    {
        // A named bool thunk preserves this in RBX and the result pointer in
        // RDI, calls a this-only method, and stores AL to the result pointer.
        const std::array<unsigned char, 19> direct{0x48,0x8b,0xd9,0x49,0x8b,0xf8,0x48,0x8b,0xcb,
            0xe8,0x10,0,0,0,0x88,0x07,0x5f,0x5b,0xc3};
        const auto call = silverpalace::ui_widgets::FindBoolCall(direct, 0x10000);
        assert(call && call->address == 0x1001e && !call->slot);
        const std::array<unsigned char, 23> indirect{0x48,0x8b,0xd9,0x49,0x8b,0xf8,0x48,0x8b,0xcb,
            0x48,0x8b,0x03,0xff,0x90,0xc0,2,0,0,0x88,0x07,0x5f,0x5b,0xc3};
        const auto virtual_call = silverpalace::ui_widgets::FindBoolCall(indirect, 0x10000);
        assert(virtual_call && !virtual_call->address && virtual_call->slot == 0x2c0);
        auto wrong = direct; wrong[3] = 0x48;
        assert(!silverpalace::ui_widgets::FindBoolCall(wrong, 0x10000));
        assert(!silverpalace::ui_widgets::FindBoolCall(std::span(direct.data(), 14), 0x10000));
        std::vector<unsigned char> ambiguous(direct.begin(), direct.end());
        ambiguous.insert(ambiguous.end(), direct.begin(), direct.end());
        assert(!silverpalace::ui_widgets::FindBoolCall(ambiguous, 0x10000));
    }
    {
        // Named Lua bool wrapper contract, independent of protected exec thunks.
        constexpr uintptr_t image = 0x140000000, wrapper = image + 0x6756850;
        std::array<unsigned char, 160> code{};
        const auto bytes = [&](size_t at, std::initializer_list<unsigned char> data) {
            std::copy(data.begin(), data.end(), code.begin() + at);
        };
        const auto call = [&](size_t at, uintptr_t target) {
            code[at] = 0xe8;
            const auto displacement = static_cast<int32_t>(target - (wrapper + at + 5));
            std::memcpy(code.data() + at + 1, &displacement, 4);
        };
        bytes(0, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9}); call(9, image + 0x8d62b00);
        bytes(0x39, {0x41,0xb0,0x01,0x48,0x89,0x7c,0x24,0x30,0xba,0x01,0,0,0}); call(0x46, image + 0x4a01790);
        bytes(0x4b, {0x48,0x8b,0xf8,0x48,0x85,0xc0,0x74}); call(0x53, image + 0x36db740);
        bytes(0x58, {0x48,0x8b,0x4f,0x10,0x48,0x83,0xc0,0x30,0x48,0x63,0x50,0x08,0x3b,0x51,0x38,0x7f});
        bytes(0x69, {0x48,0x8b,0x49,0x30,0x48,0x39,0x04,0xd1,0x75});
        bytes(0x73, {0x8b,0x4f,0x08,0xc1,0xe9,0x1e,0xf6,0xd1,0xf6,0xc1,0x01,0x74});
        bytes(0x80, {0x48,0x8b,0x17,0x48,0x8b,0xcf,0xff,0x92,0xd0,0x02,0,0,0x0f,0xb6,0xd0,0x48,0x8b,0xcb});
        call(0x92, image + 0x8d62f70);
        auto peer = code;
        for (size_t i : {9, 0x46, 0x53}) {
            int32_t delta = 0;
            std::memcpy(&delta, peer.data()+i+1, 4);
            delta -= 0x1000;
            std::memcpy(peer.data()+i+1, &delta, 4);
        }
        const auto decode = [&](std::span<const unsigned char> bytes) {
            return silverpalace::ui_widgets::FindLuaBoolCall(bytes, wrapper, peer, wrapper+0x1000, image, image+0x10000000);
        };
        const auto hover = decode(code);
        assert(hover && hover->slot == 0x2d0 && !hover->address);
        std::vector<unsigned char> shifted(code.begin(), code.end());
        shifted.insert(shifted.begin()+20, 7, 0x90);
        for (size_t i : {0x46, 0x53, 0x92}) {
            int32_t delta = 0;
            std::memcpy(&delta, shifted.data()+i+8, 4);
            delta -= 7;
            std::memcpy(shifted.data()+i+8, &delta, 4);
        }
        const auto moved = decode(shifted);
        assert(moved && moved->slot == hover->slot);
        auto wrong = code; wrong[0x8e] = 0xc8; // Return register is not AL -> EDX.
        assert(!decode(wrong));
        wrong = code; wrong[0x54] ^= 0x10; // Wrong declaring UObject class.
        assert(!decode(wrong));
        assert(!decode(std::span(code.data(), 0x8c)));
        bytes(0x80, {0x48,0x8b,0xcf}); call(0x83, image + 0x36de4d0);
        bytes(0x88, {0x0f,0xb6,0xd0,0x48,0x8b,0xcb}); call(0x8e, image + 0x8d62f70);
        const auto focus = decode(code);
        assert(focus && !focus->slot && focus->address == image + 0x36de4d0);
    }
    for (uint8_t visibility = 0; visibility < 5; ++visibility) for (float opacity : {0.f, .625f, 1.f}) {
        Widget widget; widget.state = {visibility, opacity}; const auto original = widget.state;
        ui::WidgetOverride control;
        // Auto-hide keeps native visibility/hit testing and never makes a
        // game-hidden/collapsed element visible when focus/hover reveals it.
        assert(control.Apply(&widget, false, 0.f));
        assert(widget.state.visibility == visibility && widget.state.opacity == 0.f);
        assert(control.GameState(widget.state) == original);
        assert(control.Apply(&widget, false, .5f));
        assert(widget.state.visibility == visibility && widget.state.opacity == opacity * .5f);
        assert(control.Apply(&widget, true, 0.f));
        assert(widget.state.visibility == (visibility == 1 ? 1 : 2));
        assert(control.Apply(&widget, false, 1.f) && widget.state == original);
        assert(control.Restore(&widget) && control.restored && widget.state == original);
        assert(control.Apply(&widget, false, 0.f) && !control.restored);
        assert(control.Restore(&widget) && control.restored && widget.state == original);
    }
    {
        Widget widget; ui::WidgetOverride control;
        for (int i = 0; i < 200; ++i) assert(control.Apply(&widget, false, 1.f));
        assert(widget.reads == 0 && widget.writes == 0);
        widget.state.opacity = .85f;
        assert(control.Apply(&widget, false, 0.f) && control.AutoHidden());
        assert(control.Apply(&widget, false, 1.f) && widget.state.opacity == .85f);
        assert(!control.AutoHidden());
        assert(control.Apply(&widget, false, 0.f)); const auto writes = widget.writes;
        for (int i = 0; i < 200; ++i) assert(control.Apply(&widget, false, 0.f));
        assert(widget.writes == writes);
        widget.state = {1, .375f}; // Cutscene changes both fields while hidden.
        assert(control.current != widget.state);
        assert((control.GameState(widget.state) == ui::State{1, .375f}));
        assert(control.Apply(&widget, false, 0.f));
        assert(control.Restore(&widget) && (widget.state == ui::State{1, .375f}));
    }
    {
        Widget widget; ui::WidgetOverride control;
        assert(control.Apply(&widget, true, 0.f));
        widget.state = {3, .25f}; // A newer game change wins on disable.
        assert(control.Restore(&widget) && (widget.state == ui::State{3, .25f}) && !control.restored);
    }
    {
        Widget widget; ui::WidgetOverride control;
        assert(control.Apply(&widget, true, 0.f)); widget.owner = false;
        assert(!control.Apply(&widget, false, .4f));
        assert(control.Restore(&widget) && (widget.state == ui::State{4, .625f}));
    }
    for (bool visibility_failure : {false, true}) {
        Widget widget; ui::WidgetOverride control;
        widget.reject_visibility = visibility_failure; widget.reject_opacity = !visibility_failure;
        assert(!control.Apply(&widget, true, 0.f));
        widget.reject_visibility = widget.reject_opacity = false;
        assert(control.Restore(&widget) && (widget.state == ui::State{4, .625f}));
    }
    {
        Widget widget; ui::WidgetOverride control; widget.unreadable_after_write = true;
        assert(!control.Apply(&widget, false, 0.f) && control.PendingRestore());
        assert(!control.Restore(&widget)); widget.access = ui::Access::Live;
        assert(control.Restore(&widget) && control.restored && widget.state.opacity == .625f);
    }
    {
        Widget widget; ui::WidgetOverride control;
        assert(control.Apply(&widget, true, 0.f)); widget.notify_opacity = true;
        assert(control.Restore(&widget) && widget.state.opacity == .3f && widget.state.visibility == 4);
    }
    {
        Widget widget; ui::WidgetOverride control;
        assert(control.Apply(&widget, true, 0.f)); widget.access = ui::Access::Retired;
        const auto writes = widget.writes;
        assert(control.Restore(&widget) && !control.PendingRestore() && widget.writes == writes);
    }
    {
        policy::Rule rule; rule.mode = 2; rule.delay_seconds = 3;
        assert(!rule.reveal_focus); // Navigation reveal is opt-in.
        rule.reveal_hover = rule.reveal_notification = rule.reveal_quest = rule.reveal_group_hover = true;
        policy::Timer first, second;
        assert(!first.Hidden(rule, 0, {}) && !second.Hidden(rule, 0, {}));
        assert(first.Hidden(rule, 3000, {}) && second.Hidden(rule, 3000, {}));
        policy::Signals signal; signal.hover = true;
        assert(!first.Hidden(rule, 3100, signal) && second.Hidden(rule, 3100, {}));
        signal = {}; signal.focus = true; // Slate and game navigation feed the same per-element policy.
        assert(first.Hidden(rule, 8000, signal) && second.Hidden(rule, 8000, signal));
        rule.reveal_focus = true;
        assert(!first.Hidden(rule, 8000, signal));
        assert(second.Hidden(rule, 8000, {})); // Focus does not reveal siblings.
        signal = {}; signal.notification = true;
        assert(!first.Hidden(rule, 12000, signal));
        assert(!first.Hidden(rule, 50000, signal)); // Pending badge keeps revealing.
        assert(first.Hidden(rule, 53000, {}));
        signal = {}; signal.quest = true;
        assert(!first.Hidden(rule, 54000, signal) && first.Hidden(rule, 57000, {}));
        rule.mode = 1; assert(first.Hidden(rule, 58000, signal));
        rule.mode = 0; assert(!first.Hidden(rule, 59000, {}));
        rule.mode = 2; assert(!first.Hidden(rule, 60000, {}));
    }
    {
        // Live editing keeps the original reveal time: transparency/option
        // edits don't reveal hidden widgets, and a shorter delay applies now.
        policy::Rule rule; rule.mode = 2; rule.delay_seconds = 15;
        policy::Timer timer;
        assert(!timer.Hidden(rule, 1000, {}));
        rule.delay_seconds = 3;
        assert(timer.Hidden(rule, 4000, {}));
        rule.transparency = 40;
        rule.reveal_focus = true;
        assert(timer.Hidden(rule, 4001, {}));
        policy::Signals signal; signal.focus = true;
        assert(!timer.Hidden(rule, 4017, signal));
        assert(timer.Hidden(rule, 7017, {}));
        rule.delay_seconds = 10;
        assert(!timer.Hidden(rule, 7018, {}));
        assert(timer.Hidden(rule, 14017, {}));
        rule.mode = 1;
        assert(timer.Hidden(rule, 14018, {}));
        rule.mode = 0;
        assert(!timer.Hidden(rule, 14019, {}));
    }
    {
        policy::Rule rule; rule.mode = 2; rule.delay_seconds = 3;
        rule.reveal_hover = rule.reveal_focus = true;
        policy::Timer timer;
        // Missing observations are false, not a command to restore all widgets.
        assert(!timer.Hidden(rule, 0, {}) && timer.Hidden(rule, 3000, {}));
        policy::Signals group; group.group_hover = true;
        assert(timer.Hidden(rule, 4000, group));
        rule.reveal_group_hover = true;
        assert(!timer.Hidden(rule, 4000, group));
    }
    std::cout << "Widget restoration, replacement, partial writes, auto-hide, hover, focus and event timers PASS\n";
}
