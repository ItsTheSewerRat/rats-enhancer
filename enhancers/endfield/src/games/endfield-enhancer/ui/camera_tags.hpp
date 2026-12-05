#pragma once
#include <atomic>
#include <string>
#include <string_view>
namespace endfield::camera_tags {
inline std::atomic_int state{0}; // Idle, requested, processing, ready, failed.
inline bool relative = false;
inline std::string name;
inline constexpr const char* kScript = R"lua(
local ok,result=pcall(function()
  assert(GameWorld and GameWorld.isInited,'World unavailable')
  local name
  if relative then
    local character=GameInstance.playerController.mainCharacter
    assert(character and character.templateData,'Character unavailable')
    name=Tables.characterTable[character.templateData.id].name
  else
    name=Tables.levelDescTable[GameWorld.worldInfo.curLevelId].showName
  end
  assert(type(name)=='string' and #name>0 and #name<=127,'Display name unavailable')
  return (name:gsub('.',function(c)return string.format('%02x',string.byte(c))end))
end)
return ok,ok and '' or tostring(result),ok and result or ''
)lua";
}
