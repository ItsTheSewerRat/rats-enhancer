#pragma once

#include <array>
#include <string>

namespace endfield::tracker {
// Complete producer state, split by independent update frequency. Compare only
// against the last acknowledged game-thread packet, never a queued predecessor.
using HudPacket = std::array<std::string, 6>;
inline constexpr char kHudUpdateBegin[] = R"begin(
local render=rawget(_G,'__RenoDXTrackerRenderV2')
local previous=rawget(_G,'__RenoDXTrackerSpec')
if not render or not previous then return false end
local spec={}
for k,v in pairs(previous) do spec[k]=v end
spec.activitiesChanged=false
)begin";
inline constexpr char kHudUpdateEnd[] = R"finish(
local ok,err,action=render(spec)
if ok and (not err or err=='') then _G.__RenoDXTrackerSpec=spec end
return ok,err,action
)finish";
inline std::string HudUpdateScript(const HudPacket& packet, const HudPacket* acknowledged = nullptr) {
  std::string script = kHudUpdateBegin;
  for (size_t i=0;i<packet.size();++i)
    if (!acknowledged || packet[i]!=(*acknowledged)[i]) script+=packet[i];
  return script + kHudUpdateEnd;
}
}
