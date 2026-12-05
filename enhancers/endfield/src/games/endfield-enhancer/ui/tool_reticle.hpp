#pragma once
#include <atomic>

namespace endfield::tool_reticle {
inline std::atomic<ULONGLONG> heartbeat{0};
inline bool Wanted() { const auto t=heartbeat.load(); return t && GetTickCount64()-t<250; }
inline constexpr char kStop[] = "local s=rawget(_G,'__RenoDXToolReticle'); if s then s.stop() end return true";
inline constexpr char kScript[] = R"lua(
if not LuaUpdate or not UIManager or not PanelId then return false end
local key='__RenoDXToolReticle'
local s=rawget(_G,key)
if s then s.expires=Time.realtimeSinceStartup+0.5;return true end
s={saved={},expires=Time.realtimeSinceStartup+0.5}
local function restore(keep)
    for t,v in pairs(s.saved) do
        if t~=keep then
            if not IsNull(t) then
                local p=t.localPosition
                if v.applied and p.x==v.applied.x and p.y==v.applied.y and p.z==v.applied.z then t.localPosition=v.original end
            end
            s.saved[t]=nil
        end
    end
end
function s.stop()
    restore(nil)
    if s.callback then LuaUpdate:Remove(s.callback);s.callback=nil end
    rawset(_G,key,nil)
end
local function apply()
    if Time.realtimeSinceStartup>s.expires then s.stop();return end
    local panel=UIManager.m_openedPanels[PanelId.WaterDroneAim]
    local aim=panel and panel.m_curActiveAim
    if IsNull(aim) or not aim.activeInHierarchy then restore(nil);return end
    local t=aim.transform
    if IsNull(t) or IsNull(t.parent) then restore(nil);return end
    restore(t)
    if not s.saved[t] then s.saved[t]={original=t.localPosition} end
    local mouse=InputManager.mousePosition
    local p=UIUtils.screenPointToUI(Vector2(mouse.x,mouse.y),panel.uiCamera,t.parent)
    s.saved[t].applied=Vector3(p.x,p.y,s.saved[t].original.z)
    t.localPosition=s.saved[t].applied
end
s.callback=LuaUpdate:Add('TailTick',function()
    local ok=pcall(apply)
    if not ok then s.stop() end
end)
rawset(_G,key,s)
return true
)lua";
}
