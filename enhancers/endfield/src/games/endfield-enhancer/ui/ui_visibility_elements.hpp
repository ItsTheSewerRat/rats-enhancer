#pragma once
#include <atomic>

// Stable game bindings from MainHudCtrl, BattleActionCtrl, SquadIconCtrl and
// GeneralAbilityCtrl. Resolution never activates a native widget; notification
// reveal may temporarily borrow a collapsed top button's normal row parent.
namespace endfield::ui_visibility {
struct HudElement {
  const char* label;
  const char* id;
  uint32_t group;
  const char* panel;
  const char* path;
  const char* top = "";
  bool notification = false;
  const char* badge = "";
  bool remainder = false;
  ui_auto_hide::Settings settings;
  int hotkey_override = -1;
  std::atomic_int observed = -1;  // -1 unavailable/unknown, 0 shown, 1 hidden.
  renodx::utils::settings::Setting* shortcut = nullptr;
  bool legacy_migrated = false;
};
inline HudElement hud_elements[] = {
    {"Map Button Backgrounds", "MapFrame", 64, "MainHud", "view.topLeftBtns", "", false, "", true},
    {"Menu Button Backgrounds", "MenuFrame", 128, "MainHud", "view.topRightBtns", "", false, "", true},
    {"Combat HUD Backgrounds", "CombatFrame", 4096, "BattleAction|BattleComboSkill", "view.panelCanvas", "", false, "", true},
    {"Team List Backgrounds", "TeamFrame", 8192, "SquadIcon", "view.panelCanvas", "", false, "", true},
    {"Wheel Backgrounds", "WheelFrame", 256, "GeneralAbility", "view.selectorAnim", "", false, "", true},
    {"Explore / AIC Toggle", "switchMode", 64, "MainHud", "", "switchMode", false},
    {"AIC Placeholder", "emptySwitch", 64, "MainHud", "", "emptySwitch", false},
    {"Production Overview", "hubData", 64, "MainHud", "", "hubData", false},
    {"AIC Factory Plan", "techTree", 64, "MainHud", "", "techTree", true},
    {"Regional Development", "domain", 64, "MainHud", "", "domain", true},
    {"AIC Hub", "hub", 64, "MainHud", "", "hub", false},
    {"Control Center", "controlCenter", 64, "MainHud", "", "controlCenter", true},
    {"Mail", "mail", 64, "MainHud", "", "mail", true},
    {"Dungeon Exit", "exitDungeon", 64, "MainHud", "", "exitDungeon", false},
    {"Focus Mode Exit", "exitFocusMode", 64, "MainHud", "", "exitFocusMode", false},
    {"Dungeon Information", "dungeonInfo", 64, "MainHud", "", "dungeonInfo", false},
    {"Contingency Contract Information", "ContingencyContractInfoBtn", 64, "MainHud", "", "ContingencyContractInfoBtn", false},
    {"Weekly Raid Information", "weekRaidTipInfo", 64, "MainHud", "", "weekRaidTipInfo", false},
    {"Racing Rewards", "dungeonRacing", 64, "MainHud", "", "dungeonRacing", false},
    {"Guide", "wikiGuide", 64, "MainHud", "", "wikiGuide", true},
    {"Protocol Synchronizer", "watch", 128, "MainHud", "", "watch", true},
    {"Simple Menu", "simpleMenu", 128, "MainHud", "", "simpleMenu", false},
    {"Restricted Menu", "simpleMenuForForbidden", 128, "MainHud", "", "simpleMenuForForbidden", false},
    {"Backpack", "inventory", 128, "MainHud", "", "inventory", true},
    {"Valuables", "valuableDepot", 128, "MainHud", "", "valuableDepot", true},
    {"Character", "character", 128, "MainHud", "", "character", true},
    {"Team", "formation", 128, "MainHud", "", "formation", false},
    {"Operational Manual", "adventureBook", 128, "MainHud", "", "adventureBook", true},
    {"Headhunting", "gacha", 128, "MainHud", "", "gacha", true},
    {"Weekly Raid", "weekRaid", 64, "MainHud", "", "weekRaid"},
    {"Events", "activityCenter", 128, "MainHud", "", "activityCenter", true},
    {"Protocol Pass", "battlePass", 128, "MainHud", "", "battlePass", true},
    {"Shop", "cashShop", 128, "MainHud", "", "cashShop", true},
    {"Logs (Controller)", "controllerMission", 128, "MainHud", "", "controllerMission", true},
    {"Messages (Controller)", "controllerSNS", 128, "MainHud", "", "controllerSNS", true},
    {"Logs", "QuestButton", 64, "MissionHud", "view.openMissionPanelBtnWrapper"},
    {"Messages", "Messages", 64, "SNSHud", "view.entryBtn", "", true, "view.snsRedDot"},
    {"Skill 1", "Skill1", 4096, "BattleAction", "view.skillButton1.normalCanvasGroup|view.skillButton1.normalKeyHint"},
    {"Ultimate 1", "Ultimate1", 4096, "BattleAction", "view.skillButton1.ultimateCanvasGroup|view.skillButton1.ultKeyHint|view.skillButton1.uspRingSmall"},
    {"Teammate 1", "Teammate1", 8192, "SquadIcon", "m_listItems.1"},
    {"Skill 2", "Skill2", 4096, "BattleAction", "view.skillButton2.normalCanvasGroup|view.skillButton2.normalKeyHint"},
    {"Ultimate 2", "Ultimate2", 4096, "BattleAction", "view.skillButton2.ultimateCanvasGroup|view.skillButton2.ultKeyHint|view.skillButton2.uspRingSmall"},
    {"Teammate 2", "Teammate2", 8192, "SquadIcon", "m_listItems.2"},
    {"Skill 3", "Skill3", 4096, "BattleAction", "view.skillButton3.normalCanvasGroup|view.skillButton3.normalKeyHint"},
    {"Ultimate 3", "Ultimate3", 4096, "BattleAction", "view.skillButton3.ultimateCanvasGroup|view.skillButton3.ultKeyHint|view.skillButton3.uspRingSmall"},
    {"Teammate 3", "Teammate3", 8192, "SquadIcon", "m_listItems.3"},
    {"Skill 4", "Skill4", 4096, "BattleAction", "view.skillButton4.normalCanvasGroup|view.skillButton4.normalKeyHint"},
    {"Ultimate 4", "Ultimate4", 4096, "BattleAction", "view.skillButton4.ultimateCanvasGroup|view.skillButton4.ultKeyHint|view.skillButton4.uspRingSmall"},
    {"Teammate 4", "Teammate4", 8192, "SquadIcon", "m_listItems.4"},
    {"Player Health Bar", "PlayerHealth", 4096, "BattleAction", "view.hpNode"},
    {"Skill Energy", "SkillEnergy", 4096, "BattleAction", "view.atbNode"},
    {"Target Lock", "TargetLock", 4096, "BattleAction", "view.aimBtn"},
    {"Skill Toggle", "SkillToggle", 4096, "BattleAction", "view.skillShowBtn"},
    {"Combo Skills", "ComboSkills", 4096, "BattleComboSkill", "view.comboSkillPanel"},
    {"Attack Button", "Attack", 4096, "MainHud", "view.attackButton"},
    {"Jump Button", "Jump", 4096, "MainHud", "view.jumpBtn"},
    {"Sprint Button", "Sprint", 4096, "MainHud", "view.sprintBtn"},
    {"Character Foot Bar", "FootBar", 4096, "MainHud", "m_characterFootBar"},
    {"Switch Operator Hint", "SwitchOperator", 8192, "SquadIcon", "view.nextBtn|view.activateHint"},
    {"Utility Button", "UtilityButton", 256, "GeneralAbility", "view.selectedCanvasGroup"},
    {"Wheel Center", "WheelCenter", 256, "GeneralAbility", "view.middleAnim"},
    {"Wheel Decorations", "WheelDecorations", 256, "GeneralAbility", "m_decoCells.*"},
    {"Previous Wheel Page", "WheelPrevious", 256, "@UtilityWheel", "wheelArrows.1"},
    {"Next Wheel Page", "WheelNext", 256, "@UtilityWheel", "wheelArrows.2"},
    {"Wheel Page Indicator", "WheelPageIndicator", 256, "@UtilityWheel", "wheelPageLabel"},
    {"Wheel Slot 1", "WheelSlot1", 256, "GeneralAbility", "m_abilityCells.@1"},
    {"Wheel Slot 2", "WheelSlot2", 256, "GeneralAbility", "m_abilityCells.@2"},
    {"Wheel Slot 3", "WheelSlot3", 256, "GeneralAbility", "m_abilityCells.@3"},
    {"Wheel Slot 4", "WheelSlot4", 256, "GeneralAbility", "m_abilityCells.@4"},
    {"Wheel Slot 5", "WheelSlot5", 256, "GeneralAbility", "m_abilityCells.@5"},
    {"Wheel Slot 6", "WheelSlot6", 256, "GeneralAbility", "m_abilityCells.@6"},
    {"Wheel Slot 7", "WheelSlot7", 256, "GeneralAbility", "m_abilityCells.@7"},
    {"Wheel Slot 8", "WheelSlot8", 256, "GeneralAbility", "m_abilityCells.@8"},
    {"UID", "UID", 16384, "UIDPanel", "view.text"},
    {"Latency Bar", "LatencyBar", 16384, "UIDPanel", "view.pingCon"},
    {"Ping", "Ping", 16384, "UIDPanel", "view.pingNubTxt"},
    {"Dialogue Log", "DialogueLog", 2048, "Dialog|DialogTimeline", "view.buttonLog"},
    {"Dialogue Auto", "DialogueAuto", 2048, "Dialog|DialogTimeline", "view.buttonAuto|view.textAuto"},
    {"Dialogue Hide Button", "DialogueHide", 2048, "Dialog|DialogTimeline", "view.buttonHide"},
    {"Dialogue Skip", "DialogueSkip", 2048, "Dialog|DialogTimeline", "view.buttonSkip"},
    {"Dialogue Stop", "DialogueStop", 2048, "Dialog|DialogTimeline", "view.buttonStop"},
};
}  // namespace endfield::ui_visibility
