// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <string>
#include <string_view>
struct NamedHudRule { const char* label; const char* asset; const char* container; };
inline constexpr std::array<NamedHudRule, 18> kNamedHudRules{{
    {"Time / clock", "SP_FightIconTime", "BtnFightEnter3"},
    {"Camera", "SP_FightIconPaizhao", "BtnFightEnter3"},
    {"Guidebook", "SP_FightIconGuide", "BtnFightEnter3"},
    {"Battle pass", "SP_FightIconBP", "BtnFightEnter3"},
    {"Events", "SP_FightIconActivity", "BtnFightEnter3"},
    {"Events", "SP_FightIconActivity1", "BtnFightEnter3"},
    {"Convene", "SP_FightIconDrawcard", "BtnFightEnter3"},
    {"Resonators", "SP_FightIconResonance", "GongmingButton"},
    {"Resonators", "SP_FightIconResonance2", "GongmingButton"},
    {"Main menu", "SP_FightIconHome", "BtnFightEnter3"},
    {"Team", "SP_FightIconTeam", "BtnFightEnter3"},
    {"Inventory", "SP_FightIconBag", "BtnFightEnter3"},
    {"WavesLine", "SP_FightIconPhoneSystem", "BtnFightEnterPhone"},
    {"Quests button", "SP_FightIconQuest", "BtnFightEnter3"},
    {"Tutorials", "SP_FightIconTeachingIcon", "BtnFightEnter3"},
    {"Co-op", "SP_FightIconOnline", "BtnFightEnter3"},
    {"Aim", "SP_IconAim", "TogAim"},
    {"Target lock", "SP_IconLock", "BtnControl"},
}};
inline bool MatchesNamedAsset(const std::string& path, std::string_view asset) {
  const auto slash = path.find_last_of('/');
  if (slash == std::string::npos || !path.starts_with("/Game/Aki/UI/UIResources/")) return false;
  const auto leaf=std::string_view(path).substr(slash+1);
  return leaf.size()==asset.size()*2+1 && leaf[asset.size()]=='.' && leaf.starts_with(asset) && leaf.ends_with(asset);
}

// Observed story hierarchy. Exact leaves exclude dialogue choices and other text.
inline constexpr std::string_view kStoryHudRoot="ScreenSpaceUIRoot/LayerItem/PC_UiView_Plot/UiView_Plot/";
struct StoryHudRule { const char* label; const char* path; const char* type; };
inline constexpr std::array<StoryHudRule,12> kStoryHudRules{{
    {"Skip dialogue","PnlInfo/PnlVideoLayout/BtnSkip","UIItem"},
    {"Dialogue history","PnlInfo/PnlRightTopBtn/BtnReview","UIItem"},
    {"Auto-play dialogue","PnlInfo/PnlRightTopBtn/BtnAuto","UIItem"},
    {"Hide dialogue UI button","PnlInfo/PnlRightTopBtn/BtnHide","UIItem"},
    {"Dialogue background","PnlBg/SprPlotBg","UISprite"},
    {"Dialogue text","PnlBg/PnlPlotText/PnlInfo/DefaultScrollView/Viewport/Content/TxtList","UIText"},
    {"Speaker name","PnlBg/PnlPlotText/PnlInfo/PnlNpc/TxtNpcName","UIText"},
    {"Dialogue divider","PnlBg/PnlPlotText/PnlInfo/PnlLine","UIItem"},
    {"Loading dots","PnlBg/PnlPoint","UIItem"},
    {"Continue indicator","PnlBg/PnlNextAph/SprNext","UISprite"},
    {"Continue indicator","PnlBg/SprNextB","UISprite"},
    {"Continue indicator","PnlBg/UiItem_HotKey/PnlHotkey/SprHotKeyNext","UISprite"},
}};
