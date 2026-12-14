// SPDX-License-Identifier: MIT
#pragma once
#include <rats/widget_visibility.hpp>
#include <array>
#include <string_view>
namespace silverpalace::ui_widgets {
namespace widgets = rats::ui::widgets;
inline constexpr std::array<const char*, 10> groups{"Connection / Account", "Minimap", "Quest Log", "Menu Buttons", "Combat HUD", "Team List", "Chat", "Prompts", "Story", "Welcome Screen"};
struct Definition {
    const char* id; const char* label; int group; const char* owner; const char* child; unsigned capabilities;
    const char* additional_child = nullptr;
    const char* focus_parent = nullptr;
    const char* icon_resource = nullptr;
    const char* legacy_settings = nullptr;
    const char* input_peer = nullptr;
    unsigned quest_sources = 0, quest_watch = 0;
    bool notification_self = false;
};
enum QuestSource : unsigned { MainQuest = 1, PointOfInterest = 2, Dungeon = 4 };
inline constexpr unsigned visual = widgets::Transparency | widgets::AutoHide | widgets::Hover | widgets::GroupHover;
inline constexpr unsigned combat = visual | widgets::Combat;
inline constexpr unsigned basic = visual | widgets::Focus;
inline constexpr char minimap_owner[] = "/Game/UI/Common/UIBP_P/MainModule_BigWorld/SM_BW_SmallMap/UMG_MiniMap.UMG_MiniMap_C";
inline constexpr unsigned map_visual = visual | widgets::Quest;
// Asset classes and exact child names from the installed UI JSON, SMC widget
// registrations and Lua controllers. Resolve only below the live manager root.
inline constexpr Definition definitions[]{
    {"uid", "UID", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "Txt_UIDContent", visual, "Txt_UIDDesc"},
    {"uid-ping-separator", "UID / Ping separator", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "Img_Line", visual},
    {"ping", "Ping", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "WidgetSwitcher_Signal", visual},
    {"test-label", "Test build label", 0, "/Game/StartUpDev/UI/UIBP_P/CommonUI/UMG_Common_BottomPlayerInfo.UMG_Common_BottomPlayerInfo_C", "Txt_TestTips", visual},
    // The map view, tag pools, frame, weather and radar effects are siblings.
    // The existing minimap key controls their common owner, including late spawns.
    {"minimap", "Minimap", 1, minimap_owner, "", basic | widgets::Quest, nullptr, nullptr, nullptr, nullptr, "Button_MiniMap", MainQuest | PointOfInterest},
    {"minimap-image", "Map image", 1, minimap_owner, "UMG_MapView", map_visual, nullptr, nullptr, nullptr, nullptr, "Button_MiniMap", MainQuest | PointOfInterest},
    {"minimap-icons", "Map icons", 1, minimap_owner, "CanvasPanel_TagPool", map_visual, nullptr, nullptr, nullptr, nullptr, "Button_MiniMap", MainQuest | PointOfInterest},
    {"minimap-tracked", "Tracked markers", 1, minimap_owner, "CanvasPanel_TrackTagPool", map_visual, nullptr, nullptr, nullptr, nullptr, "Button_MiniMap", MainQuest | PointOfInterest},
    {"minimap-player", "Minimap player marker", 1, minimap_owner, "Hero", map_visual, nullptr, nullptr, nullptr, nullptr, "Button_MiniMap", MainQuest | PointOfInterest},
    {"weather", "Weather button", 1, minimap_owner, "Btn_Weather", basic},
    {"radar", "Battle radar", 1, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_BattleRadarUI/UMG_BattleRadarUI_MiniMap.UMG_BattleRadarUI_MiniMap_C", "", combat},
    {"quest-button", "Quest button", 2, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_TaskSystem/UMG_TaskDisplay_area_New.UMG_TaskDisplay_area_New_C", "TaskIcon", basic | widgets::Quest | widgets::Notification, nullptr, nullptr, nullptr, nullptr, "Task_Button", MainQuest | PointOfInterest},
    {"quest", "Quest log", 2, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_TaskSystem/UMG_TaskDisplay_area_New.UMG_TaskDisplay_area_New_C", "Task_QuestMain", basic | widgets::Quest, nullptr, nullptr, nullptr, nullptr, nullptr, MainQuest, MainQuest},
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
    {"dialogue-SPRichTextBlock_Hypertext", "Dialogue text", 8, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_Dialogue.UMG_Scenario_Dialogue_C", "SPRichTextBlock_Hypertext", visual},
    {"dialogue-Txt_Operation_Prompt", "Dialogue input prompt", 8, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_Dialogue.UMG_Scenario_Dialogue_C", "Txt_Operation_Prompt", visual},
    {"dialogue-UMG_Scenario_InteractingObjectList", "Dialogue choices", 8, "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_Scenario/UMG_Scenario_Dialogue.UMG_Scenario_Dialogue_C", "UMG_Scenario_InteractingObjectList", basic | 0},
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

// Inherited opacity and timers belong on the parent once. A second 50%
// opacity on each child would leave its effective opacity at 25%.
inline constexpr size_t minimap_index = [] {
    for (size_t i = 0; i < std::size(definitions); ++i)
        if (std::string_view(definitions[i].id) == "minimap") return i;
    return std::size(definitions);
}();
static_assert(minimap_index < std::size(definitions));
inline constexpr bool InheritsMinimap(const Definition& entry, bool independent, bool owner_independent, bool owner_bound) {
    return owner_bound && !independent && !owner_independent && *entry.child
        && std::string_view(entry.owner) == minimap_owner;
}
}
