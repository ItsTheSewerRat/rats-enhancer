// SPDX-License-Identifier: MIT
#pragma once
#include <rats/widget_visibility.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <string_view>
namespace silverpalace::ui_widgets {
namespace widgets = rats::ui::widgets;
inline constexpr std::array<const char*, 10> groups{"Connection / Account", "Minimap", "Quest Log", "Menu Buttons", "Combat HUD", "Team List", "Chat", "Prompts", "Story", "Welcome Screen"};
struct WidgetPart {
    std::string_view owner, name;
    int suffix = -1; // UE stores the numeric FName suffix plus one separately.
};
struct Definition {
    const char* id; const char* label; int group; const char* owner; const char* child; unsigned capabilities;
    const char* additional_child = nullptr;
    const char* focus_parent = nullptr;
    const char* icon_resource = nullptr;
    const char* legacy_settings = nullptr;
    const char* input_peer = nullptr;
    unsigned quest_sources = 0, quest_watch = 0;
    bool notification_self = false;
    std::span<const WidgetPart> extra_parts{};
};
enum QuestSource : unsigned { MainQuest = 1, PointOfInterest = 2, Dungeon = 4 };
inline constexpr unsigned visual = widgets::Transparency | widgets::AutoHide | widgets::Hover | widgets::GroupHover;
inline constexpr unsigned combat = visual | widgets::Combat;
inline constexpr unsigned basic = visual | widgets::Focus;
inline constexpr char minimap_owner[] = "/Game/UI/Common/UIBP_P/MainModule_BigWorld/SM_BW_SmallMap/UMG_MiniMap.UMG_MiniMap_C";
inline constexpr char radar_owner[] = "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_BattleRadarUI/UMG_BattleRadarUI_MiniMap.UMG_BattleRadarUI_MiniMap_C";
inline constexpr unsigned map_visual = visual | widgets::Quest;
inline constexpr char dialogue_owner[] = "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_Dialogue.UMG_Scenario_Dialogue_C";
inline constexpr char subtitle_owner[] = "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_DialogueB.UMG_Scenario_DialogueB_C";
inline constexpr char call_owner[] = "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_DialogueF1.UMG_Scenario_DialogueF1_C";
inline constexpr char call_alt_owner[] = "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_DialogueF1_2.UMG_Scenario_DialogueF1_2_C";
inline constexpr WidgetPart speaker_parts[]{
    {subtitle_owner, "Name", 1}, {subtitle_owner, "Name", 2},
    {call_owner, "Name"}, {call_alt_owner, "Name"},
};
// Image_276 paints imag_Scenario_BG. Image_3 measures the text, Image_BG
// belongs to the input prompt, and Image_214 is the call decoration.
inline constexpr WidgetPart background_parts[]{
    {dialogue_owner, "Image", 276}, {call_owner, "Image", 276}, {call_alt_owner, "Image", 276},
    {"/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_Subtitles.UMG_Scenario_Subtitles_C", "Img_Deco_Bg"},
    {"/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_Subtitles_Small.UMG_Scenario_Subtitles_Small_C", "Img_BG"},
};
// Asset classes and exact child names from the installed UI JSON, SMC widget
// registrations and Lua controllers. Resolve only below the live manager root.
inline constexpr Definition definitions[]{
    {"uid", "UID", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "Txt_UIDContent", visual, "Txt_UIDDesc"},
    {"uid-ping-separator", "UID / Ping separator", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "Img_Line", visual},
    {"ping", "Ping", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "WidgetSwitcher_Signal", visual},
    {"test-label", "Test build label", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "Txt_TestTips", visual},
    // The map view, tag pools, frame, weather and radar effects are siblings.
    // Keep containers shared with the weather button visible.
    {"minimap", "Minimap", 1, minimap_owner, "", basic | widgets::Quest, nullptr, nullptr, nullptr, nullptr, "Button_MiniMap", MainQuest | PointOfInterest},
    {"minimap-image", "Map image", 1, minimap_owner, "UMG_MapView", map_visual, nullptr, nullptr, nullptr, nullptr, nullptr, MainQuest | PointOfInterest},
    {"minimap-icons", "Map icons", 1, minimap_owner, "CanvasPanel_TagPool", map_visual, nullptr, nullptr, nullptr, nullptr, nullptr, MainQuest | PointOfInterest},
    {"minimap-tracked", "Tracked markers", 1, minimap_owner, "CanvasPanel_TrackTagPool", map_visual, nullptr, nullptr, nullptr, nullptr, nullptr, MainQuest | PointOfInterest},
    {"minimap-player", "Minimap player marker", 1, minimap_owner, "Hero", map_visual, nullptr, nullptr, nullptr, nullptr, nullptr, MainQuest | PointOfInterest},
    {"weather", "Weather button", 1, minimap_owner, "Btn_Weather", basic, "Weather"},
    {"radar", "Battle radar", 1, radar_owner, "", combat},
    {"radar-image", "Battle radar map", 1, radar_owner, "UMG_MapView", combat},
    {"radar-enemies", "Battle radar enemy markers", 1, radar_owner, "CanvasPanel_EnemyPool", combat},
    {"radar-tracked", "Battle radar tracked markers", 1, radar_owner, "CanvasPanel_TagPool", combat},
    {"radar-player", "Battle radar player marker", 1, radar_owner, "Hero", combat},
    {"monster-radar", "Monster radar wave", 1, minimap_owner, "FX_SilverRadar_MainWave", combat},
    {"collection-radar", "Collection radar wave", 1, minimap_owner, "FX_SilverRadar_ViceWave", visual},
    {"quest-button", "Quest button", 2, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_TaskSystem/UMG_TaskDisplay_area_New.UMG_TaskDisplay_area_New_C", "TaskIcon", basic | widgets::Quest | widgets::Notification, nullptr, nullptr, nullptr, nullptr, "Task_Button", MainQuest | PointOfInterest},
    {"quest", "Quest log", 2, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_TaskSystem/UMG_TaskDisplay_area_New.UMG_TaskDisplay_area_New_C", "Task_QuestMain", basic | widgets::Quest, nullptr, nullptr, nullptr, nullptr, nullptr, MainQuest, MainQuest},
    // C_NavTypeTable and C_TrackStyleTable route tasks, tracked pins and POIs
    // through Default. The parent TrackBox also owns combat and grapple cues.
    {.id = "quest-markers", .label = "Quest and objective markers", .group = 2,
     .owner = "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_NavigationTrack/UMG_NavigationTrack_Default.UMG_NavigationTrack_Default_C",
     .child = "", .capabilities = visual | widgets::Quest, .quest_sources = MainQuest | PointOfInterest | Dungeon},
    {"poi", "Point-of-interest objectives", 2, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_TaskSystem/UMG_TaskDisplay_area_New.UMG_TaskDisplay_area_New_C", "Task_POI", basic | widgets::Quest, nullptr, nullptr, nullptr, nullptr, nullptr, PointOfInterest, PointOfInterest},
    {"quest-new", "New quest notice", 2, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_TaskSystem/UMG_TaskDisplay_area_New.UMG_TaskDisplay_area_New_C", "Panel_Task_New", visual | widgets::Quest, nullptr, nullptr, nullptr, nullptr, nullptr, MainQuest, 0},
    {"dungeon-objectives", "Dungeon objectives", 2, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_GameDungeonUI/UMG_Dungeon_Task.UMG_Dungeon_Task_C", "", visual | widgets::Quest, nullptr, nullptr, nullptr, nullptr, nullptr, Dungeon, Dungeon},
    // C_ActivityListTable / C_ActivityListLeftTable and c_UMG_ActivityButtonList
    // assign these Image brushes. Recycled entries use icon identity, not order.
    {"activity-1", "Main menu", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_lukou_caidan.icon_hud_lukou_caidan", "activity-expanded"},
    {"activity-2", "Characters", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_lukou_juese.icon_hud_lukou_juese", "activity-expanded"},
    {"activity-3", "Backpack", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_lukou_beibao.icon_hud_lukou_beibao", "activity-expanded"},
    {"activity-4", "Team setup", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_lukou_biandui.icon_hud_lukou_biandui", "activity-expanded"},
    {"activity-5", "Gacha", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_gacha.icon_hud_gacha", "activity-expanded"},
    {"activity-6", "Detective Guide", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_fuben.icon_hud_fuben", "activity-expanded"},
    {"activity-7", "Events", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_huodong.icon_hud_huodong", "activity-expanded"},
    {"activity-8", "Battle pass", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_battlepass.icon_hud_battlepass", "activity-expanded"},
    {"activity-9", "Beginner objectives", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic | widgets::Notification, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_lukou_Beginner.icon_hud_lukou_Beginner", "activity-expanded"},
    {"activity-10", "Clue board", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_ClueBoard.icon_hud_ClueBoard", "activity"},
    {"activity-11", "Team characters", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_Character.icon_hud_Character", "activity"},
    {"activity-12", "Build browser", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_Build_Browsing.icon_hud_Build_Browsing", "activity"},
    {"activity-13", "Activators", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Activity_Button_2K.UMG_Activity_Button_2K_C", "", basic, nullptr, nullptr, "/Game/UI/Common/Atlas/Sprites/CommonSubModule/UIController/WorldHUD_Icon/icon_hud_Catalyst.icon_hud_Catalyst", "activity"},
    // C_ActivityListLeftTable contains only Tutorials. Its dedicated list
    // owns both the asynchronously loaded icon and the input-device prompt.
    {"activity-left-1", "Tutorials", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_ActivityButtonList_Left.UMG_ActivityButtonList_Left_C", "", basic | widgets::Notification, nullptr, nullptr, nullptr, "activity-left"},
    {"payment-due", "Payment due notice", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_ActivityButtonList_2K.UMG_ActivityButtonList_2K_C", "PaymentDue", basic | widgets::Notification, nullptr, nullptr, nullptr, nullptr, nullptr, 0, 0, true},
    {"menu-toggle", "Expand / collapse menu button", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_ActivityButtonList_2K.UMG_ActivityButtonList_2K_C", "Btn_Toggle", basic | widgets::Notification},
    {"menu-quit", "Main menu button", 3, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Controller_Quit.UMG_Controller_Quit_C", "", basic | 0},
    // NumberPopSystem draws all floating combat numbers through this one
    // scene widget. Its full-screen bounds are not a useful hover target.
    {"damage-counter", "Damage counter (floating numbers)", 4,
     "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_BattleDynamicUI/UMG_BattleDynamicUI_NumberPop.UMG_BattleDynamicUI_NumberPop_C",
     "", combat & ~widgets::Hover},
    {"health", "Health bar", 4, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_HealthBar.UMG_HealthBar_C", "", combat},
    {"buffs", "Buff icons", 4, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_CharacterBuff.UMG_CharacterBuff_C", "", combat},
    {"status", "Character status bar", 4, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_StatusBar.UMG_StatusBar_C", "", combat},
    {"stamina", "Stamina bar", 4, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_CharacterSkillsUI/Common/UMG_Skills_StaminaBar.UMG_Skills_StaminaBar_C", "", combat},
    {"reactor", "Reactor gauge", 4, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_ReactorWidget_Character.UMG_ReactorWidget_Character_C", "", combat},
    {"party-1", "Party member 1", 5, "/Game/UI/PC/UIBP_P/CommonSubModule/SubModule_UIController/UMG_MainHeadList_PC.UMG_MainHeadList_PC_C", "HeadListItem01", combat},
    {"party-2", "Party member 2", 5, "/Game/UI/PC/UIBP_P/CommonSubModule/SubModule_UIController/UMG_MainHeadList_PC.UMG_MainHeadList_PC_C", "HeadListItem02", combat},
    {"party-3", "Party member 3", 5, "/Game/UI/PC/UIBP_P/CommonSubModule/SubModule_UIController/UMG_MainHeadList_PC.UMG_MainHeadList_PC_C", "HeadListItem03", combat},
    {"party-4", "Party member 4", 5, "/Game/UI/PC/UIBP_P/CommonSubModule/SubModule_UIController/UMG_MainHeadList_PC.UMG_MainHeadList_PC_C", "HeadListItem04", combat},
    {"party-activator", "Activator", 5, "/Game/UI/PC/UIBP_P/CommonSubModule/SubModule_UIController/UMG_MainHeadList_PC.UMG_MainHeadList_PC_C", "ActivatorItem", combat},
    {"chat", "Chat entry", 6, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Chat_Entry.UMG_Chat_Entry_C", "", basic | widgets::Notification},
    {"operation-1", "Function wheel (prompt 1)", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Common_Operation.UMG_Common_Operation_C", "UMG_CommonActionEntry_Operation1", visual},
    {"operation-2", "Walk / Run (prompt 2)", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Common_Operation.UMG_Common_Operation_C", "UMG_CommonActionEntry_Operation2", visual},
    {"operation-3", "Operation prompt 3", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Common_Operation.UMG_Common_Operation_C", "UMG_CommonActionEntry_Operation3", visual},
    {"operation-4", "Operation prompt 4", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Common_Operation.UMG_Common_Operation_C", "UMG_CommonActionEntry_Operation4", visual},
    {"operation-5", "Operation prompt 5", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Common_Operation.UMG_Common_Operation_C", "UMG_CommonActionEntry_Operation5", visual},
    {"operation-6", "Operation prompt 6", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Common_Operation.UMG_Common_Operation_C", "UMG_CommonActionEntry_Operation6", visual},
    {"operation-7", "Operation prompt 7", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/UMG_Common_Operation.UMG_Common_Operation_C", "UMG_CommonActionEntry_Operation7", visual},
    {"trace-info", "Navigation hint", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/TraceInfo/UMG_HUDCommon_TraceInfo_New.UMG_HUDCommon_TraceInfo_New_C", "", visual},
    {"countdown", "HUD countdown", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UIController/Countdown/UMG_HUD_Countdown_New.UMG_HUD_Countdown_New_C", "", visual},
    {"story-Btn_AutoPlay", "Dialogue autoplay", 8, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/Scenario_Customize/UMG_Scenario_Skip.UMG_Scenario_Skip_C", "Btn_AutoPlay", basic | 0},
    {"story-Btn_Photo", "Dialogue photo", 8, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/Scenario_Customize/UMG_Scenario_Skip.UMG_Scenario_Skip_C", "Btn_Photo", basic | 0},
    {"story-Btn_Review", "Dialogue history", 8, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/Scenario_Customize/UMG_Scenario_Skip.UMG_Scenario_Skip_C", "Btn_Review", basic | 0},
    {"story-Btn_Skip", "Skip dialogue", 8, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/Scenario_Customize/UMG_Scenario_Skip.UMG_Scenario_Skip_C", "Btn_Skip", basic | 0},
    {"dialogue-SPRichTextBlock_Hypertext", "Dialogue text", 8, dialogue_owner, "SPRichTextBlock_Hypertext", visual},
    {.id = "dialogue-speaker", .label = "Speaker name", .group = 8, .owner = dialogue_owner,
     .child = "Name", .capabilities = visual, .extra_parts = speaker_parts},
    {.id = "dialogue-background", .label = "Subtitle background", .group = 8, .owner = dialogue_owner,
     .child = "Mask", .capabilities = visual, .extra_parts = background_parts},
    {"dialogue-Txt_Operation_Prompt", "Dialogue input prompt", 8, dialogue_owner, "Txt_Operation_Prompt", visual},
    {"dialogue-UMG_Scenario_InteractingObjectList", "Dialogue choices", 8, dialogue_owner, "UMG_Scenario_InteractingObjectList", basic},
    // Visible welcome-screen tools. Keep Button_Start's input-only surface
    // separate from the toolbar's actual visuals.
    {"welcome-Btn_Change", "Switch account", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_Main.UMG_UserLogin_Main_C", "Btn_Change", basic | 0},
    {"welcome-Btn_Exit", "Exit game", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_Main.UMG_UserLogin_Main_C", "Btn_Exit", basic | 0},
    // The controller registers the announcement badge outside Btn_Notice.
    // Panel_Notice owns both visuals; keep the existing setting/shortcut ID.
    {"welcome-Btn_Notice", "Bulletins", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_Main.UMG_UserLogin_Main_C", "Panel_Notice", basic | widgets::Notification},
    {"welcome-Btn_Setting", "Settings", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_Main.UMG_UserLogin_Main_C", "Btn_Setting", basic},
    {"welcome-Btn_ResRestore", "Repair resources", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_Main.UMG_UserLogin_Main_C", "Btn_ResRestore", basic},
    {"welcome-background", "Controller side bar", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_Main.UMG_UserLogin_Main_C", "Overlay_ButtonList/Img_Right_BG", basic, "Overlay_ButtonList/FrameFocus", "Overlay_ButtonList"},
    {"welcome-server", "Server selector", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_login.UMG_UserLogin_login_C", "Panel_Server", basic},
    {"welcome-start-prompt", "Start prompt", 9, "/Game/UI/Common/UIBP_P/MainModule_LoginV1/SM_LV1_UserLogin/UMG_UserLogin_login.UMG_UserLogin_login_C", "TextBlock_Start", visual, "InputPrompt_GameStart"},
    {"controller-action-bar", "Controller action bar", 7, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_UINavigationActionBar/UMG_ActionBar_Gamepad.UMG_ActionBar_Gamepad_C", "", visual},
};

inline constexpr size_t no_control = std::size(definitions);

// Multi-part controls use the nearest blueprint as owner. A nested choice,
// prompt or skip button can have identically named children of its own.
template<class Tree, class Node>
bool MatchesPart(const Tree& tree, const Node& node, const Definition& definition) {
    const auto number = node.binding.header.number;
    const bool primary = node.name == definition.child && !number;
    const auto named = [&](const WidgetPart& part) {
        return number == static_cast<uint32_t>(part.suffix + 1) && node.name == part.name;
    };
    const auto parts = definition.extra_parts;
    if (!primary && std::none_of(parts.begin(), parts.end(), named)) return false;
    auto address = node.parent;
    for (unsigned depth = 0; address && depth < 128; ++depth) {
        const auto parent = tree.find(address);
        if (parent == tree.end()) break;
        const std::string_view owner = parent->second.type_path;
        if (owner.starts_with("/Game/")) {
            if (primary && owner == definition.owner) return true;
            for (const auto& part : parts) if (named(part) && owner == part.owner) return true;
            return false;
        }
        address = parent->second.parent;
    }
    return false;
}

// Index the last path segment. Full path, owner and icon checks still decide
// the match. Preserve catalog priority when a name has multiple owners.
struct CandidateIndex {
    std::unordered_multimap<std::string_view, size_t> children, owners;
    CandidateIndex() {
        for (size_t i = 0; i < no_control; ++i) {
            const auto& d = definitions[i];
            if (d.group == 1) continue; // MapTargets handles the shared map layers.
            if (!*d.child) { owners.emplace(d.owner, i); continue; }
            for (const char* path : {d.child, d.additional_child}) {
                if (!path) continue;
                const std::string_view name(path);
                children.emplace(name.substr(name.rfind('/') + 1), i);
            }
            for (const auto& part : d.extra_parts) {
                const auto [first, last] = children.equal_range(part.name);
                if (std::none_of(first, last, [i](const auto& entry) { return entry.second == i; }))
                    children.emplace(part.name, i);
            }
        }
    }
    void Find(std::string_view name, std::string_view type, size_t map, std::vector<size_t>* result) const {
        result->clear();
        if (map != no_control) result->push_back(map);
        const auto append = [&](const auto& index, std::string_view key) {
            const auto [begin, end] = index.equal_range(key);
            for (auto it = begin; it != end; ++it) result->push_back(it->second);
        };
        append(children, name);
        append(owners, type);
        if (result->size() > 1) {
            std::sort(result->begin(), result->end());
            result->erase(std::unique(result->begin(), result->end()), result->end());
        }
    }
};
inline constexpr size_t MapOwner(std::string_view type) {
    if (type != minimap_owner && type != radar_owner) return no_control;
    for (size_t i = 0; i < no_control; ++i)
        if (!*definitions[i].child && type == definitions[i].owner) return i;
    return no_control;
}
inline constexpr size_t minimap_index = MapOwner(minimap_owner);
inline constexpr size_t radar_index = MapOwner(radar_owner);
static_assert(minimap_index != no_control && radar_index != no_control);

// Weather and the two wave effects have their own rules even when the map is hidden.
inline constexpr size_t MapParent(const Definition& entry) {
    const std::string_view id(entry.id);
    if (id.starts_with("minimap-")) return minimap_index;
    if (id.starts_with("radar-")) return radar_index;
    return no_control;
}

// Split at shared containers so opacity is applied once and an independently
// visible button never sits inside a hidden map. Both maps reuse child names.
template<class Tree>
std::unordered_map<uintptr_t, size_t> MapTargets(const Tree& tree) {
    static const auto layers = [] {
        std::unordered_multimap<std::string_view, size_t> names;
        for (size_t i = 0; i < no_control; ++i) {
            const auto& d = definitions[i];
            if (!*d.child || MapOwner(d.owner) == no_control) continue;
            names.emplace(d.child, i);
            if (std::string_view(d.id) == "weather") names.emplace("Img_TimePointer", i);
            if (d.additional_child) names.emplace(d.additional_child, i);
        }
        return names;
    }();
    std::unordered_map<uintptr_t, size_t> containers, targets;
    // Bind the entire clock panel, including artwork painted by the panel
    // itself. Never promote Weather to an ancestor shared with other controls.
    std::unordered_set<uintptr_t> shared, weather_panels;
    std::vector<std::pair<uintptr_t, std::vector<uintptr_t>>> weather_paths;
    std::vector<uintptr_t> path;
    for (const auto& [address, node] : tree) {
        const auto root = MapOwner(node.type_path);
        const auto [first, last] = layers.equal_range(node.name);
        const bool map_button = node.name == "Button_MiniMap";
        if (root != no_control) targets[address] = root;
        else if (first == last && !map_button) continue;
        path.clear();
        auto parent = node.parent;
        while (parent && path.size() < 128) {
            const auto it = tree.find(parent);
            if (it == tree.end()) break;
            path.push_back(parent);
            const auto owner = MapOwner(it->second.type_path);
            if (owner != no_control) {
                if (root == no_control && !map_button) {
                    for (auto layer = first; layer != last; ++layer) {
                        if (it->second.type_path == definitions[layer->second].owner) {
                            targets[address] = layer->second;
                            break;
                        }
                    }
                    if (!targets.contains(address)) break;
                }
                if (owner == minimap_index && !map_button && root == no_control
                    && std::string_view(definitions[targets.at(address)].id) == "weather") {
                    if (node.name != "Img_TimePointer") weather_panels.insert(path.begin(), path.end());
                    weather_paths.emplace_back(address, path);
                } else {
                    if (!map_button) for (auto part : path) containers[part] = owner;
                    shared.insert(path.begin(), path.end());
                }
                break;
            }
            if ((node.name == "Weather" || node.name == "Img_TimePointer") && it->second.name == "Btn_Weather") break;
            parent = it->second.parent;
        }
    }
    std::unordered_set<uintptr_t> clocks;
    for (const auto& [address, ancestors] : weather_paths) {
        if (tree.at(address).name != "Img_TimePointer") continue;
        for (auto panel : ancestors) {
            if (panel == ancestors.back() || shared.contains(panel)) break;
            if (weather_panels.contains(panel)) {
                clocks.insert(panel);
                break;
            }
        }
    }
    for (const auto& [address, ancestors] : weather_paths) {
        auto target = address;
        for (auto it = ancestors.rbegin(); it != ancestors.rend(); ++it) {
            if (clocks.contains(*it)) { target = *it; break; }
            containers[*it] = minimap_index;
        }
        if (target != address) {
            targets[target] = targets.at(address);
            targets.erase(address);
        }
    }
    for (const auto& [address, node] : tree) {
        if (containers.contains(address)) targets.erase(address);
        else if (auto parent = containers.find(node.parent); parent != containers.end())
            targets.try_emplace(address, parent->second);
    }
    return targets;
}
}
