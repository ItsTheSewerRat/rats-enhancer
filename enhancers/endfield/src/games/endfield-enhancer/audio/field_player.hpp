#pragma once
#include <atomic>
#include <string>
#include <sstream>
#include "../ui/ui_auto_hide.hpp"
#include "../ui/localization/localization.hpp"
#include "../ui/native_menu/unity.hpp"
#include "field_player_model.hpp"
#include "field_player_script.hpp"
#include "field_player_assets.generated.hpp"
namespace endfield::field_player {
inline float enabled = 0.f;
inline float hidden = 0.f;
inline ui_auto_hide::Settings auto_hide_settings{.hide_combat = true};
inline std::atomic_bool requested = false;
inline std::atomic_bool editing = false;
inline std::atomic_int control = 0;
inline std::string saved_preferences;
inline const std::string kInstallScript = std::string("local backdropAsset='") + kBackdropAsset + "'\nlocal controlAsset='" + kControlAsset + "'\n" + renodx::mods::native_menu::unity::kScript + kModelScript + kViewScript;
inline std::string TranslationScript() {
  static bool loaded = false;
  if (!loaded) {
    char value[32768]{};
    size_t size = sizeof(value);
    reshade::get_config_value(nullptr, "endfield-enhancer", "FieldPlayerLibrary", value, &size);
    value[sizeof(value) - 1] = '\0';
    saved_preferences = value;
    loaded = true;
  }
  ui_auto_hide::Load(&auto_hide_settings, "endfield-enhancer", "FieldPlayer");
  std::ostringstream options;
  options << std::boolalpha << "local playerOptions={hidden=" << (hidden >= .5f)
          << ",autoHide=" << auto_hide_settings.auto_hide << ",idleSeconds=" << auto_hide_settings.idle_seconds
          << ",revealHover=" << auto_hide_settings.reveal_hover << ",revealMenus=" << auto_hide_settings.reveal_menus
          << ",hideCombat=" << auto_hide_settings.hide_combat << ",hideAic=" << auto_hide_settings.hide_aic
          << ",hideDijiang=" << auto_hide_settings.hide_dijiang << ",hideOutside=" << auto_hide_settings.hide_outside << "}\n";
  return options.str() + "local playerSaved=('" + localization::HexText(saved_preferences) + "'):gsub('%x%x',function(p)return string.char(tonumber(p,16))end)\nlocal translations=" + localization::LuaTable(localization::lua_player_keys, localization::native_language.load()) + "\n";
}
inline constexpr char kUpdateScript[] = R"lua(
local s=rawget(_G,'__RenoDXFieldPlayer')
if not s then return false,nil end
if not GameInstance or not GameInstance.audioManager or s.music~=GameInstance.audioManager.music then
 local m=s.model
 local transfer={account=m.account,id=(m.playing~=0 and not m.paused and m.selected or m.resumeAfterLoad),position=m.pendingSeek or m.resumePosition or m.position,preferences=m.serialize(),at=CS.UnityEngine.Time.unscaledTime}
 local stopped,why=pcall(s.destroy);if not stopped then return false,tostring(why)end
 _G.__RenoDXFieldPlayerTransfer=transfer;return false,nil
end
if s.error then local err=s.error;pcall(s.destroy);return false,err end
s.updated=CS.UnityEngine.Time.unscaledTime
local function decode(v)return(v:gsub('%x%x',function(p)return string.char(tonumber(p,16))end))end
local dict={};for k,v in pairs(translations)do dict[decode(k)]=decode(v)end
if s.dictionary['FIELD PLAYER MK-I']~=dict['FIELD PLAYER MK-I']then s.rebuild=true end
s.dictionary=dict
local options=playerOptions or {}
if s.options.hidden~=options.hidden or s.options.autoHide~=options.autoHide then s.lastInteraction=CS.UnityEngine.Time.unscaledTime end
s.options=options
return true,nil,s.model.serialize()..'\n'..(s.editing and '1' or '0')..'\n'..(s.model.diagnostic or '')
)lua";
inline constexpr char kControlScript[] = R"lua(
local s=rawget(_G,'__RenoDXFieldPlayer')
if not s or s.editing or s.error or not GameInstance or not GameInstance.audioManager
 or s.music~=GameInstance.audioManager.music then return true end
local ok,err=pcall(function()
 if playerControl==1 then s.model.step(1)
 elseif playerControl==2 then s.model.step(-1)
 elseif playerControl==3 then s.model.toggle()end
 s.lastInteraction=CS.UnityEngine.Time.unscaledTime;s.dirty=true
end)
return ok,not ok and tostring(err)or nil
)lua";
inline constexpr char kStopScript[] = R"lua(
local ok,err=pcall(function()
 _G.__RenoDXFieldPlayerTransfer=nil
 local s=rawget(_G,'__RenoDXFieldPlayer');if s and s.destroy then s.destroy()end
end)
return ok,not ok and tostring(err)or nil
)lua";
}
