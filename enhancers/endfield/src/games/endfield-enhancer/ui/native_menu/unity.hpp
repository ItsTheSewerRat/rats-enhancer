#pragma once
namespace renodx::mods::native_menu::unity {
inline constexpr char kScript[] = R"lua(
RenoDXUnityUI=RenoDXUnityUI or {}
function RenoDXUnityUI.Create(s)
 local U=CS.UnityEngine
 s.buttons=s.buttons or {}
local function rect(name,parent,x,y,w,h)
 local o=U.GameObject(name);o.layer=parent.gameObject.layer
 local r=o:AddComponent(typeof(U.RectTransform));r:SetParent(parent,false)
 r.anchorMin=U.Vector2(0,1);r.anchorMax=U.Vector2(0,1);r.pivot=U.Vector2(0,1)
 r.anchoredPosition=U.Vector2(x,-y);r.sizeDelta=U.Vector2(w,h)
 return o,r
end
local function image(parent,x,y,w,h,color)
 local o,r=rect('Menu Surface',parent,x,y,w,h)
 local c=o:AddComponent(typeof(U.UI.Image));c.color=color;c.raycastTarget=false
 return o,r,c
end
local function text(parent,x,y,w,h,value,size,color)
 local o,r=rect('Menu Label',parent,x,y,w,h)
 local t=o:AddComponent(typeof(CS.TMPro.TextMeshProUGUI));t.font=s.font;t.fontSharedMaterial=s.material
 t.fontSize=size;t.text=value;t.color=color;t.raycastTarget=false;t.richText=false
 return t
end
-- Invisible hit target: only the chevron is drawn and animated.
local function button(parent,x,y,w,h,label,action)
 local o,r,img=image(parent,x,y,w,h,U.Color(1,1,1,0));img.raycastTarget=true
 local b=o:AddComponent(typeof(U.UI.Button));b.targetGraphic=img
 local motion={button=b,scale=1}
 b.onClick:AddListener(function() motion.pressedUntil=U.Time.unscaledTime+.14;action() end)
 table.insert(s.buttons,motion)
 return b
end
local function update()
  local blend=1-math.exp(-24*U.Time.unscaledDeltaTime)
  for i=#s.buttons,1,-1 do
   local v=s.buttons[i];local b=v.button
   if IsNull(b) then table.remove(s.buttons,i)
   elseif b.gameObject.activeInHierarchy then
    local pressed=b.isPointerDown or U.Time.unscaledTime<(v.pressedUntil or 0)
    local hovered=(v.visual and v.hovered==true) or (not v.visual and b.isPointerInside)
    local target=b.interactable~=false and (pressed and (v.pressScale or .97) or hovered and (v.hoverScale or 1.012) or 1) or 1
    if v.graphic then
     v.feedback=v.feedback+((hovered and 1 or 0)-v.feedback)*blend
     v.graphic.color=U.Color(1,1,1,.65+.35*v.feedback)
     for _,part in ipairs(v.parts or {}) do part.color=v.graphic.color end
    end
    if math.abs(v.scale-target)>.0001 then
     v.scale=v.scale+(target-v.scale)*blend
     local transform=v.visual or b.transform
     transform.localScale=U.Vector3((v.flip or 1)*v.scale,v.scale,1)
    end
   end
  end
end
return {rect=rect,image=image,text=text,button=button,update=update}
end
)lua";
}
