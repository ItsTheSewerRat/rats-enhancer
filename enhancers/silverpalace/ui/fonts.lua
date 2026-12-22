-- SPDX-License-Identifier: MIT
local request = ...
local ticker = _SP and _SP.LuaCoreTicker
if not ticker or not ticker.FastTickProxy then return 0 end
if rawget(ticker, "__silverPalaceFonts") == ticker.FastTickProxy then return 1 end

local owned, stack, seen = {}, {}, {}
local listeners, views, menuRows = {}, {}, {}
local menuNames = setmetatable({}, {__mode="k"})
local liveCaptions = setmetatable({}, {__mode="k"})
local actionOwners = setmetatable({}, {__mode="kv"})
local questPrompts = setmetatable({}, {__mode="k"})
local nativeSizeLabels = setmetatable({}, {__mode="k"})
local nativeSizeFields = {
  UMG_Common_BottomPlayerInfo_C={"Txt_UIDDesc","Txt_UIDContent","Text_Signal_Green","Text_Signal_Yellow","Text_Signal_Red"},
  UMG_UserLogin_Main_C={"Txt_Version"},
  UMG_VersionUpdate_MainWidget_C={"Txt_Version"}
}
local opened, entryReady, openingMenu, topId, topOwner, pendingLabels, switching
local last, revision, wait, failed = 0, nil, math.huge, false
local fonts, missing, styles, lineFactors = {}, false, {}, {}
local lastError
local function report(stage, err)
  local message = (stage .. ": " .. tostring(err)):sub(1,160)
  if message == lastError then return end
  lastError = message
  request(-5, string.byte(message,1,#message))
end
local function valid(obj)
  return obj and UE.UKismetSystemLibrary.IsValid(obj)
end

-- UTextBlock only exposes Font and SetFont in this build. SPTextBlock
-- also has GetFont. Keep the widget's materials, tracking and style.
local function current(w)
  return w.GetFont and w:GetFont() or w.Font
end

-- Keep the full authored size for restoration. The fitted size used by
-- the slider is captured separately when the user leaves 100%.
local function localFontInfo(w,rich)
  if rich then return w.DefaultTextStyleOverride.Font end
  local authored = w.Font
  if authored and (authored.Size or 0) > 0 then return authored end
  return current(w)
end

local function fontSize(w,rich,f)
  if rich then
    if w.bOverrideFontSize then return w.OverrideFontSize end
    if not w.bOverrideDefaultStyle then
      -- DefaultTextStyleOverride is dormant on inherited widgets.
      local base = w.DefaultTextStyle
      f = base and base.Font
    end
  end
  return f and f.Size
end

-- Save scalar values, never a reference to a mutable Slate font. A face
-- can be replaced long before the first edit to one of its style sliders.
local function originalStyle(w,rich)
  local f = localFontInfo(w,rich)
  local base = {size=fontSize(w,rich,f),height=w.LineHeightPercentage,bottom=w.ApplyLineHeightToBottomLine}
  if f and (not rich or w.bOverrideDefaultStyle) then
    if rich and w.bOverrideFontSize then base.localSize = f.Size end
    base.spacing = f.LetterSpacing
    local o = f.OutlineSettings
    if o and not o.OutlineMaterial then base.stroke = o.OutlineSize end
  end
  return base
end

-- GetFont is reflected as a const reference. Property reads can also
-- alias the live struct. Never pre-edit the value a setter compares against.
local function editable(font)
  return font.Copy and font:Copy() or font
end

local function applied(w, old)
  if not old.custom then return w[old.key] == old.applied end
  if old.policy and w.FontLocalizationPolicy ~= UE.ESPFontLocalizationPolicy.KeepLocalFont then return false end
  if old.rich then
    return w.bOverrideFontFamily and w.OverrideFontFamily == old.custom
        and (not old.style or w.DefaultTextStyleOverride.Font.FontObject == old.custom)
  end
  return current(w).FontObject == old.custom
end

-- UMG_InputPrompt represents keyboard and controller art as <img .../>.
-- Rebuilding those runs recalculates the brush size from font metrics.
local function richContent(w,excludeMixed)
  if not w.GetText then return false,true end
  local text = tostring(w:GetText())
  if text == "" then return true,false,true end
  if not text:find("<",1,true) then return false,false,false,text end
  local content, images = text:gsub("<[iI][mM][gG]%s[^>]*>", "")
  return images > 0 and (excludeMixed or not content:gsub("<[^>]*>", ""):find("%S")),
      content:find("<",1,true) ~= nil,false,text,images > 0
end

-- UnLua keeps UObject references in userdata. Pass the two holders only
-- for the duration of this synchronous call. The native side validates
-- the live widget, its actual outer, and the requested UMG property.
local layoutReady, waitingLayout = false, false
local function handle(obj)
  return tonumber(string.format("%p",obj):gsub("^0[xX]",""),16)
end

local function nativeLayout(w,operation,bits)
  local outer = w.GetOuter and w:GetOuter()
  return valid(outer) and request(-6,handle(w),handle(outer),operation,bits) == 1
end

-- Both localization and SetFont can freeze the previous face's breaks
-- into the new text. Thaw for the setter as well as the final prepass.
local function thawed(w,set,...)
  if not w.bWrapFrozen then return set(w,...) end
  w.bWrapFrozen = false
  local ok,err = pcall(set,w,...)
  w.bWrapFrozen = true
  if not ok then error(err) end
end

local fitFields = {OverFlowStrategy=true,OverrideMinSize=true,bOverride_MinSize=true}
local keepLines
local function setLayoutField(w,field,value,sync)
  if field == "MinDesiredWidth" then
    w:SetMinDesiredWidth(value)
    return
  end
  if field == "WrapTextAt" then
    local bits = string.pack("f",value)
    return layoutReady and nativeLayout(w,sync and 7 or 6,string.unpack("I4",bits)) == true
        and w.WrapTextAt == string.unpack("f",bits)
  end
  if field == "ShrinkWrapWidth" then
    local height,bottom = w.LineHeightPercentage,w.ApplyLineHeightToBottomLine
    thawed(w,w.SetShrinkWrapWidth,value)
    keepLines(w,height,bottom)
    return
  end
  if field == "PixelSnapping" then
    -- Assigning the reflected enum alone can leave a constructed Slate
    -- label inheriting its panel's disabled snapping. The generated setter
    -- also supports restoring Inherit, unlike the game's boolean helper.
    if layoutReady and nativeLayout(w,sync and 5 or 4,value) then return end
    if not w.SetPixelSnapping or not pcall(w.SetPixelSnapping,w,value) then
      pcall(function() w.PixelSnapping = value end)
    end
    return
  end
  if field ~= "LineHeightPercentage" and field ~= "ApplyLineHeightToBottomLine" then
    w[field] = value
    -- These SP fields lack live setters. Invalidate the cached fit after
    -- the final font and its rich runs are ready.
    local old = owned[w]
    if fitFields[field] and old and (old.match or old.fitMinimum) and (old.fitWidth or 0) > 0 and w.SetShrinkWrapWidth then
      old.syncFit = true
    end
    return
  end
  local height = field == "LineHeightPercentage"
  local bits = height and string.unpack("I4",string.pack("f",value)) or (value and 1 or 0)
  local operation = (height and 0 or 1) + (sync and 2 or 0)
  if not nativeLayout(w,operation,bits) then
    report("Line spacing","Could not validate the text widget")
  elseif (height and math.abs(w[field]-value) > .00001) or (not height and w[field] ~= value) then
    report("Line spacing","The native setter rejected the change")
  end
end

local function editLayout(w,old,field,value)
  local before = w[field]
  local wrap = field == "WrapTextAt"
  if before == nil or (not wrap and before == value) then return end
  if field == "LineHeightPercentage" and math.abs(before-value) < .00001 then return end
  if setLayoutField(w,field,value) == false then return end
  local after = w[field]
  if wrap then old.liveWrap = after end
  if before == after and not wrap then return end
  old.layout = old.layout or {}
  -- The rich size and minimum can change repeatedly while the override
  -- is active. Keep one restoration point, not a chain of slider values.
  for _,edit in ipairs(old.layout) do
    if edit.field == field then
      edit.after = after
      return true
    end
  end
  old.layout[#old.layout+1] = {field=field,before=before,after=after}
  return true
end

-- SPTextBlock caches its width fit separately from Font. Switching
-- fitting policies with the same size can leave SetFont with no change
-- to propagate. Ask SP to re-evaluate the existing width in that case.
local function needsRefit(old)
  local saved = old.format
  if old.rich or not old.layout or not saved or not saved.size or saved.size ~= saved.appliedSize then return end
  for _,edit in ipairs(old.layout) do
    if edit.field == "OverFlowStrategy" then return true end
  end
end

local function shrinks(mode)
  local modes = UE.EOverFlowStrategy
  return modes and mode and (mode == modes.ShrinkOnly or mode == modes.ShrinkThenWrap or mode == modes.WrapThenShrink)
end

-- A fitted caption can still have the full point size in Font. SetFont
-- publishes the entire struct, even for an outline-only change. Record
-- whether SP was fitting it before that call discards the smaller size.
local function gameFitsText(w,old)
  if old.scale then return old.nativeFit end
  if not old.rich and w.bWrapFrozen then return true end
  if shrinks(w.OverFlowStrategy) and (w.ShrinkWrapWidth or 0) > 0 then
    -- Some blocks fit entirely inside Slate. Both Lua getters can
    -- still report the full size even while the label is drawn smaller.
    return true
  end
  if old.rich or not w.GetFont or not old.base.size then return false end
  local font = w:GetFont()
  return font and (font.Size or 0) > 0 and font.Size < old.base.size
end

local function updateLayout(w,old,reset)
  local changed,refitted = false,false
  for _,edit in ipairs(old.layout) do
    local currentValue = w[edit.field]
    local mirrored = edit.field == "WrapTextAt" and old.appliedWidth and currentValue == old.appliedWidth
    local cleared = old.promptBreak and edit.field == "WrapTextAt" and currentValue == 0
    if reset and (currentValue == edit.after or mirrored) then
      setLayoutField(w,edit.field,edit.before)
      changed = true
    elseif not reset and (currentValue == edit.before or mirrored or cleared) and currentValue ~= edit.after then
      setLayoutField(w,edit.field,edit.after)
      changed = true
      -- Slate caches both the strategy and the minimum at the last
      -- width calculation. Reused entries can reset either one alone.
      if fitFields[edit.field] then refitted = true end
    end
    if edit.field == "WrapTextAt" then old.liveWrap = reset and w.WrapTextAt or edit.after end
  end
  return changed,refitted
end

-- A page can finish styling a row after the entry delegate ran. Keep its
-- final values if they differ from our last write. That height already
-- belongs to the displayed face, so it needs no second face conversion.
local function captureLiveLines(w,old)
  local base = old.base
  local height,bottom = w.LineHeightPercentage,w.ApplyLineHeightToBottomLine
  local expected,lastBottom = base.height,base.bottom
  if old.layout then
    for i=#old.layout,1,-1 do
      local edit = old.layout[i]
      if edit.field == "LineHeightPercentage" then
        expected = edit.after
        if height ~= expected then table.remove(old.layout,i) end
      elseif edit.field == "ApplyLineHeightToBottomLine" then
        lastBottom = edit.after
        if bottom ~= lastBottom then table.remove(old.layout,i) end
      end
    end
    if #old.layout == 0 then old.layout = nil end
  end
  if height and height > 0 and height ~= expected then
    base.height,base.advance = height,height
  end
  if bottom ~= nil and bottom ~= lastBottom then base.bottom = bottom end
end

-- LineHeightPercentage multiplies the current face's line advance, not a
-- fixed number of pixels. Preserve the author's bottom-line and wrapping
-- policy when only changing faces. Never adjust glyph size or tracking here.
local function adjustLines(w,old,percent,factor)
  local reset = old.spec and old.spec.lineSpacing ~= 100 and percent == 100
  if not reset and percent == 100 and not factor and not old.match and not (old.spec and old.spec.ratio) then return end
  local height = old.base.height or w.LineHeightPercentage
  if not height or height <= 0 then return end
  old.base.height = height
  if not layoutReady then
    if waitingLayout then old.pendingLines = {percent=percent,factor=factor} end
    return
  end
  old.base.advance = old.base.advance or height*(factor or 1)
  -- The matched point size already scales line advance. Only the user's
  -- Size slider should enlarge the original distance between baselines.
  local target = old.base.advance*percent/100/(old.match or 1)
  if target <= 0 or target > 16 then return end
  if percent ~= 100 then editLayout(w,old,"ApplyLineHeightToBottomLine",false)
  elseif reset and old.base.bottom ~= nil then editLayout(w,old,"ApplyLineHeightToBottomLine",old.base.bottom) end
  editLayout(w,old,"LineHeightPercentage",target)
end

-- Align replacement glyphs at paint time without rounding font metrics
-- or changing the parent layout. Restore the exact policy on reset.
local function snapText(w,old,enabled)
  local pixels = UE.EWidgetPixelSnapping
  old.pendingSnap = enabled and waitingLayout and old.pendingSnap
  if pixels and pixels.SnapToPixel ~= nil then
    if enabled then
      if w.PixelSnapping == pixels.Inherit or w.PixelSnapping == pixels.Disabled then
        old.pendingSnap = waitingLayout
        editLayout(w,old,"PixelSnapping",pixels.SnapToPixel)
      end
    elseif old.layout then
      for i,edit in ipairs(old.layout) do
        if edit.field == "PixelSnapping" then
          if w.PixelSnapping == edit.after then setLayoutField(w,edit.field,edit.before) end
          table.remove(old.layout,i)
          break
        end
      end
    end
  end
end

-- Reconstruct SP's width fit using only the original face. SP stores its
-- width and minimum in Slate units, while Font.Size is in points at 96 dpi.
-- Replacement advances can affect wrapping but never the point size.
local replacements,measureCanvas = {},nil
local function measureOriginalFit(w,old)
  local slot = replacements[old.role]
  local text = old.caption
  if not slot or not valid(slot.original) or not valid(slot.font) or not UE.UCanvas
      or not UE.FVector2D or not valid(_SP.OwningGameInstance) then return end
  if not text or not text:find("%S") or text:find("[\r\n]") or (old.rich and text:find("<",1,true)) then return end
  if not valid(measureCanvas) then measureCanvas = UE.NewObject(UE.UCanvas,_SP.OwningGameInstance) end
  if not valid(measureCanvas) or not measureCanvas.K2_TextSize then return end
  local scale = UE.FVector2D(1,1)
  local modes,mode = UE.EOverFlowStrategy,w.OverFlowStrategy
  local multi = mode ~= modes.ShrinkOnly and text:find("%S%s+%S")
  local original,targetFont = slot.measureOriginal or slot.original,slot.measureTarget or slot.font
  local a,b = original.LegacyFontSize or 0,targetFont.LegacyFontSize or 0
  -- Without a reference size there is no evidence the original wrapped.
  if a <= 0 then return end
  local function measure(font,s)
    local width = measureCanvas:K2_TextSize(font,s,scale).X
    if width and width > 0 then return width end
    -- A newly loaded face can return zero until its metrics are ready.
    -- Reuse the normal widget checks instead of polling every frame.
    if width == 0 and (old.fitAttempts or 0) < 3 then
      old.fitAttempts = (old.fitAttempts or 0)+1
      old.retryFit = true
    end
  end
  local source = measure(original,text)
  if not source then return end
  local function tracking(s)
    return math.max(0,(utf8 and utf8.len(s) or #s)-1)*96/72/1000
  end
  local spacing = old.base.spacing or 0
  local advance = source/a + spacing*tracking(text)
  if advance <= 0 then return end
  local points = old.base.size
  -- The operation row measures the keycap and its label together. Its
  -- cached width can still belong to the previous action. A one-word
  -- prompt has no break to infer, so retain the row's authored size.
  local actionWord = actionOwners[w] and text:match("^%S+$") ~= nil
  old.actionWord = actionWord
  local limit = advance
  if advance*points > old.fitWidth and multi and mode == modes.WrapThenShrink then
    limit = 0
    for word in text:gmatch("%S+") do
      local width = measure(original,word)
      if not width then return end
      limit = math.max(limit,width/a+spacing*tracking(word))
    end
  end
  if not actionWord and limit*points > old.fitWidth then
    local minimum = w.bOverride_MinSize and w.OverrideMinSize or w.DefaultMinSize
    if not minimum or minimum < 0 then return end
    points = math.min(points,math.max(minimum*72/96,old.fitWidth/limit))
  end
  -- Carry the original line decision through the final layout. Even if
  -- the original needed shrinking it can still have fit on one line.
  local single = actionWord or mode == modes.ShrinkOnly or advance*points <= old.fitWidth+.01
  if (single and not actionWord and w.WrapTextAt == nil) or (not single and not multi)
      or not w.SetShrinkWrapWidth or b <= 0 then return points,nil,single end
  local target = measure(targetFont,text)
  if not target then return points,nil,single end
  local wrap = {source=advance*points,target=target*points/b,tracking=tracking(text)*points}
  if single then return points,wrap,true end
  local longest,wordTracking = 0,0
  for word in text:gmatch("%S+") do
    local width = measure(targetFont,word)
    if not width then return points end
    if width > longest then longest,wordTracking = width,tracking(word) end
  end
  wrap.word = longest*points/b
  wrap.wordTracking = wordTracking*points
  return points,wrap
end

-- SP can fit a whole phrase before Slate processes WrapTextAt. For a
-- confirmed two-word, two-line caption the break is unambiguous. Keep
-- the original value for reset and never replace a new localized caption.
local writingCaption
local function writeCaption(w,text)
  local previous = writingCaption
  writingCaption = w
  local ok,err = pcall(thawed,w,w.SetText,text)
  writingCaption = previous
  if not ok then report("Updating caption",err) end
  return ok
end

local function captionBreak(w,old,reset)
  if reset then
    if old.broken and tostring(w:GetText()) == old.broken then
      writeCaption(w,old.originalText)
    end
    old.broken,old.originalText = nil,nil
    return
  end
  if not old.wrap or not old.wrap.word or not w.SetText or old.broken then return end
  local first,last = old.caption:match("^([^%s<>]+) +([^%s<>]+)$")
  if not first then return end
  local delegate = w.TextDelegate
  if delegate then
    local ok,bound = pcall(function() return delegate:IsBound() end)
    if not ok or bound then return end
  end
  local text = w:GetText()
  if tostring(text) ~= old.caption then return end
  local lines = first.."\n"..last
  if writeCaption(w,lines) and tostring(w:GetText()) == lines then
    old.broken,old.originalText = lines,text
    liveCaptions[w] = true
  end
end

local function prepareLayout(w,old,requested)
  -- Measure the new font at its own width after a size or tracking edit.
  if old.promptBreak and old.layout then
    for i,edit in ipairs(old.layout) do
      if edit.field == "MinDesiredWidth" then
        if w.MinDesiredWidth == edit.after then w:SetMinDesiredWidth(edit.before) end
        table.remove(old.layout,i)
        break
      end
    end
  end
  if w.bWrapFrozen and not old.nativeFit then
    old.frozen = true
    w.bWrapFrozen = false
  end
  if old.styleOnly then snapText(w,old,requested > old.fittedSize) end
  -- If Slate conceals its fit, preserve native fitting. A multiword
  -- caption uses this same budget for breaking lines, so don't widen it.
  local modes, mode = UE.EOverFlowStrategy, w.OverFlowStrategy
  -- Set the policy first. SetShrinkWrapWidth immediately caches the fit.
  if not old.nativeFit and modes and mode ~= nil then
    if old.singleLine or mode == modes.ShrinkOnly then
      editLayout(w,old,"OverFlowStrategy",modes.None)
    elseif mode == modes.ShrinkThenWrap or mode == modes.WrapThenShrink then
      editLayout(w,old,"OverFlowStrategy",modes.WrapOnly)
    end
  end
  -- SP can reapply its cached minimum when it rebuilds a rich text run.
  -- Keep it in the same units as the width, even on a wrapped caption.
  if old.match and old.fitWidth and not old.nativeFit and w.bOverride_MinSize ~= nil then
    editLayout(w,old,"OverrideMinSize",requested*96/72)
    editLayout(w,old,"bOverride_MinSize",true)
  end
  if old.wrap then
    captionBreak(w,old,false)
    old.promptBreak = old.broken and actionOwners[w] ~= nil
    -- Only narrow the wrap budget when the new face would merge lines.
    -- Leave room for the longest word and restore the slot's own width
    -- as soon as the lettering would wrap there without help.
    local wrap, width = old.wrap,old.fitWidth
    local scale = requested/old.fittedSize
    local spacing = (old.base.spacing or 0)+old.scale.spacing
    local advance = (wrap.target + spacing*wrap.tracking)*scale
    if not old.singleLine and advance > 0 then
      -- At large sizes even one word can exceed the old line width.
      -- Reserve that word's width without admitting the entire caption.
      if advance <= width then width = width*advance/wrap.source end
      local word = (wrap.word+(old.promptBreak and spacing*wrap.wordTracking or 0))*scale
      width = math.max(1,math.min(advance-1,math.max(word+1,width)))
      if old.promptBreak then
        -- A HUD update can remove the newline between FastTick and paint.
        -- Leave room for either line but not the joined words, even if
        -- the game also puts the authored size back for that frame.
        local joined = advance*math.min(1,old.base.size/requested)
        width = math.max(word+1,math.min(width,(word+joined)/2))
      end
    end
    -- SP's constructed text block can keep shrinking to its original
    -- minimum even after changing OverFlowStrategy. Give the shrink test
    -- room for the unbroken run and let Slate wrap at the original slot.
    -- Never relax the shrink limit without a working live wrap setter.
    if old.promptBreak then
      -- Keep SP and Slate at the same line width while the explicit
      -- newline is in place. SP can draw before Slate sees a rewrite.
      if w.WrapTextAt ~= nil then
        old.pendingWrap = waitingLayout
        editLayout(w,old,"WrapTextAt",width)
      end
    elseif old.actionWord and advance > width then
      -- No second line can be lost when the caption is a single word.
      if (w.WrapTextAt or 0) > 0 then editLayout(w,old,"WrapTextAt",0) end
      width = math.ceil(advance+requested*96/72)
    elseif w.WrapTextAt ~= nil and advance > 0 and (not old.singleLine or advance > width or w.WrapTextAt > 0) then
      old.pendingWrap = waitingLayout
      -- A bound menu caption cannot accept an explicit break. SP uses
      -- ShrinkWrapWidth for its own line decision before Slate sees it.
      local constrained = (menuNames[w] or w.SetText) and not old.singleLine and not old.broken
      if editLayout(w,old,"WrapTextAt",old.singleLine and 0 or width) and not constrained then
        width = math.max(old.fitWidth,math.ceil(advance+requested*96/72))
      else
        width = math.min(old.fitWidth,width)
      end
    else
      width = math.min(old.fitWidth,width)
    end
    editLayout(w,old,"ShrinkWrapWidth",width)
    old.appliedWidth = w.ShrinkWrapWidth
  end
  if old.nativeFit then
    -- Matching the face must not enlarge the game's width budget. Only
    -- an explicit Size edit can move a hidden single-line fit limit.
    local size = (old.scale.source or old.scale).size
    local scale = size == 0 and 1 or size/100
    if old.fitWidth > 0 and w.SetShrinkWrapWidth and
        (mode == modes.ShrinkOnly or not old.caption or not old.caption:find("%s")) then
      editLayout(w,old,"ShrinkWrapWidth",old.fitWidth*scale)
      old.appliedWidth = w.ShrinkWrapWidth
    end
    if old.fitMinimum then
      -- ShrinkThenWrap draws a long caption at the floor, even if the
      -- authored point size increased. Scale both ends of that range.
      editLayout(w,old,"OverrideMinSize",old.fitMinimum*old.scale.size/100)
      editLayout(w,old,"bOverride_MinSize",true)
    end
  end
  if not old.match and not old.fitMinimum and w.bOverride_MinSize ~= nil then
    local minimum = w.bOverride_MinSize and w.OverrideMinSize or w.DefaultMinSize
    if minimum and minimum > requested then
      editLayout(w,old,"OverrideMinSize",requested)
      editLayout(w,old,"bOverride_MinSize",true)
    end
  end
  if old.richSize then
    editLayout(w,old,"OverrideFontSize",old.richSize)
    editLayout(w,old,"bOverrideFontSize",true)
  end
end

-- Some text setters rebuild the line layout. Repair a reset immediately,
-- before the widget is drawn, without invalidating unchanged settings.
keepLines = function(w,height,bottom,sync)
  if not layoutReady then return end
  if bottom ~= nil then
    local unchanged = bottom == w.ApplyLineHeightToBottomLine
    if sync or not unchanged then setLayoutField(w,"ApplyLineHeightToBottomLine",bottom,unchanged) end
  end
  if height and height > 0 then
    local unchanged = height == w.LineHeightPercentage
    if sync or not unchanged then setLayoutField(w,"LineHeightPercentage",height,unchanged) end
  end
end

-- SetFont and RefreshTextLayout can replace the live text layout without
-- changing its UMG properties. After the last setter, push the authored
-- line settings to Slate even when UMG already reads back the right value.
-- Recalculate cached breaks at the game's width only on affected edits.
local function refitLabel(w,height,bottom,rewrap,live,syncWidth,wrapAt)
  if rewrap and w.SetShrinkWrapWidth and (w.ShrinkWrapWidth or 0) > 0 then
    -- Wrapped captions often keep the same width. An equal-value setter
    -- can otherwise leave Slate using the old shrink floor. Publish the
    -- exact final width before any desired-size calculation or paint.
    local width = w.ShrinkWrapWidth
    if syncWidth then w:SetShrinkWrapWidth(width+1/64) end
    w:SetShrinkWrapWidth(width)
  end
  if wrapAt then setLayoutField(w,"WrapTextAt",wrapAt,true) end
  keepLines(w,height,bottom,true)
  if w.InvalidateLayoutAndVolatility then w:InvalidateLayoutAndVolatility() end
  if not live then return end
  -- The width setter can defer the fit until the next desired-size
  -- calculation. Finish it before the game freezes the line breaks again.
  if w.ForceLayoutPrepass then
    -- Let the native row measure a label together with its keycap. A
    -- prepass on only the text can leave its parent at the old width.
    local quest = questPrompts[w]
    -- Action rows are repopulated in sequence on jump and landing.
    -- Measure the text for fitting, but leave the keycap and list to
    -- Slate's normal layout after the controller finishes its writes.
    local parent = not actionOwners[w] and w.GetParent and w:GetParent()
    local children = valid(parent) and parent.GetChildrenCount and parent:GetChildrenCount()
    if quest and valid(quest.row) and quest.row.ForceLayoutPrepass then
      -- The quest link's underline is measured outside the text block.
      if quest.row.InvalidateLayoutAndVolatility then quest.row:InvalidateLayoutAndVolatility() end
      quest.row:ForceLayoutPrepass()
    elseif (children == 1 or (children == 2 and UE.UHorizontalBox and parent:IsA(UE.UHorizontalBox.StaticClass())))
        and parent.ForceLayoutPrepass then
      parent:ForceLayoutPrepass()
    else
      w:ForceLayoutPrepass()
    end
    -- A prepass can reconstruct Slate without changing the UMG fields.
    -- SP may also copy its expanded shrink limit back into WrapTextAt.
    -- Publish the line budget last, even if the reflected width survived.
    if wrapAt then setLayoutField(w,"WrapTextAt",wrapAt,true) end
    keepLines(w,height,bottom,true)
  end
end

local function syncLiveLayout(w,rich,rewrap,live)
  local height,bottom = w.LineHeightPercentage,w.ApplyLineHeightToBottomLine
  local old = owned[w]
  local syncWidth = old and old.syncFit and w.ShrinkWrapWidth
  if syncWidth then rewrap = true end
  if not rewrap and not live then return refitLabel(w,height,bottom,false,false) end
  local policy = live and old and old.layout and layoutReady and w.PixelSnapping
  local frozen = not rich and w.bWrapFrozen
  if frozen then w.bWrapFrozen = false end
  local ok,err = pcall(refitLabel,w,height,bottom,rewrap,live,syncWidth,old and old.liveWrap)
  if syncWidth then
    old.syncFit = nil
    if not ok and w.ShrinkWrapWidth ~= syncWidth then pcall(w.SetShrinkWrapWidth,w,syncWidth) end
  end
  if frozen then w.bWrapFrozen = true end
  -- Font, rich-run and prepass rebuilds can discard only the Slate copy.
  -- Republish the enum on layout work, never on a regular polling tick.
  if policy then
    for _,edit in ipairs(old.layout) do
      if edit.field == "PixelSnapping" then
        local currentValue = w.PixelSnapping
        if (policy == edit.after or policy == edit.before) and
            (currentValue == edit.after or currentValue == edit.before) then
          setLayoutField(w,edit.field,policy,currentValue == policy)
        end
        break
      end
    end
  end
  if not ok then
    keepLines(w,height,bottom)
    report("Refreshing text width",err)
  end
end

local function setLocalFont(w,rich,f,refit)
  local height,bottom = w.LineHeightPercentage,w.ApplyLineHeightToBottomLine
  if rich then w:SetDefaultFont(f)
  elseif refit then thawed(w,w.SetFont,f)
  else w:SetFont(f) end
  keepLines(w,height,bottom)
end

local function rebuildRuns(w)
  if not w.RefreshTextLayout then return end
  local height,bottom = w.LineHeightPercentage,w.ApplyLineHeightToBottomLine
  w:RefreshTextLayout()
  keepLines(w,height,bottom)
end

-- Record the setter's actual result separately from the requested size.
-- A widget can enforce a minimum synchronously and return another value.
local function writeStyle(w,old,f)
  local refit = gameFitsText(w,old)
  setLocalFont(w,old.rich,f,refit)
  -- Width can stay constant across a style edit. Invalidate the stored
  -- run after the new font is in place, including recycled captions.
  if old.wrap and old.appliedWidth then old.syncFit = true end
  if old.format.size then
    old.format.appliedSize = localFontInfo(w,old.rich).Size
    old.format.observedSize = old.format.appliedSize
  end
  return refit
end

local function strokeWidth(original,size,percent)
  if percent < 0 then return math.max(0,original-math.ceil(original*(-percent)/100)) end
  local limit = math.max(1,math.min(4,math.floor(size/5+0.5)))
  return original+math.ceil(limit*percent/100)
end

local function restoreWeight(f,saved)
  if saved.lighter and f.TypefaceFontName == saved.lighter then f.TypefaceFontName = saved.face end
  local outline = f.OutlineSettings
  if not saved.stroke or not outline or outline.OutlineMaterial then return end
  if outline.OutlineSize == saved.thickness then outline.OutlineSize = saved.stroke end
  if not saved.tint then return end
  if not outline.bSeparateFillAlpha then outline.bSeparateFillAlpha = saved.separate end
  if not outline.bApplyOutlineToDropShadows then outline.bApplyOutlineToDropShadows = saved.shadow end
  local c,t = outline.OutlineColor,saved.tint
  if c.R==t[1] and c.G==t[2] and c.B==t[3] and c.A==t[4] then
    c.R,c.G,c.B,c.A = table.unpack(saved.color)
  end
end

-- A pooled row may repopulate just one field or replace the entire font.
-- Reapply only fields that went back to their original values. Do this
-- in one SetFont, without adding spacing to an already styled value.
local function replayStyle(w,old,f,resized)
  local saved = old.format
  if not saved then return false end
  local resize = saved.size and (resized or (saved.size ~= saved.appliedSize and f.Size == saved.size))
  local track = saved.spacing and f.LetterSpacing == saved.spacing
  local lighten = saved.lighter and f.TypefaceFontName == saved.face
  local o = saved.stroke and f.OutlineSettings
  local width,fill,shadow,tint
  if o and not o.OutlineMaterial then
    width = saved.stroke ~= saved.thickness and o.OutlineSize == saved.stroke
    if resized and (width or o.OutlineSize == saved.thickness) then
      local thickness = strokeWidth(saved.stroke,old.richSize or saved.requestedSize,old.scale.thickness)
      width = o.OutlineSize ~= thickness
      saved.thickness = thickness
    end
    fill = saved.separate and o.bSeparateFillAlpha
    shadow = saved.shadow and o.bApplyOutlineToDropShadows
    local c,b,t = o.OutlineColor,saved.color,saved.tint
    tint = t and c.R==b[1] and c.G==b[2] and c.B==b[3] and c.A==b[4]
        and (c.R~=t[1] or c.G~=t[2] or c.B~=t[3] or c.A~=t[4])
  end
  if not (resize or track or lighten or width or fill or shadow or tint) then return false end
  f = editable(f)
  if resize then f.Size = saved.requestedSize end
  if track then f.LetterSpacing = saved.appliedSpacing end
  if lighten then f.TypefaceFontName = saved.lighter end
  o = f.OutlineSettings
  if width then o.OutlineSize = saved.thickness end
  if fill then o.bSeparateFillAlpha = false end
  if shadow then o.bApplyOutlineToDropShadows = false end
  if tint then
    local c = o.OutlineColor
    c.R,c.G,c.B,c.A = table.unpack(saved.tint)
  end
  return true,writeStyle(w,old,f)
end

-- Equal desired sizes with and without fitting can describe either full-size
-- text or a fixed container. Check that the measurement follows the glyphs
-- before removing a cap. Restore the authored size inside the same prepass.
local function probeHeight(w,rich,points)
  local override = rich and w.bOverrideFontSize ~= nil and w.OverrideFontSize ~= nil
  local f = not override and localFontInfo(w,rich)
  if not override and (not f or not f.Size or (rich and not w.bOverrideDefaultStyle)) then return end
  local original = override and w.OverrideFontSize or f.Size
  local enabled = override and w.bOverrideFontSize
  local function measure()
    if override then
      w.OverrideFontSize,w.bOverrideFontSize = math.max(1,math.floor(points+.5)),true
      rebuildRuns(w)
    else
      local probe = editable(f)
      probe.Size = math.max(1,points)
      setLocalFont(w,rich,probe,true)
    end
    syncLiveLayout(w,rich,true,true)
    local desired = w:GetDesiredSize()
    return desired and desired.Y
  end
  local ok,height = pcall(measure)
  if override then
    w.OverrideFontSize,w.bOverrideFontSize = original,enabled
    rebuildRuns(w)
  else
    local restored = editable(f)
    restored.Size = original
    setLocalFont(w,rich,restored,true)
  end
  if ok and height and height > 0 then return height end
end

-- Read the game's fit before changing any width or minimum-size policy.
-- Some SP blocks expose the fitted size through GetFont. Others only fit
-- in Slate, so compare desired dimensions at the same authored size with
-- and without the cap. This runs once when leaving native sizing.
local function fittedSize(w,old)
  local size = old.base.size
  local modes,mode = UE.EOverFlowStrategy,w.OverFlowStrategy
  if modes and mode and not shrinks(mode) then return size end
  local function resolvedSize()
    local font = not old.rich and w.GetFont and w:GetFont()
    if font and (font.Size or 0) > 0 and font.Size < size then return font.Size end
  end
  local resolved = resolvedSize()
  if resolved then return resolved end
  if not mode or not modes or not w.ForceLayoutPrepass then return size end
  -- During menu creation the localized getter can still have the raw
  -- size until the first width calculation runs with wrapping unlocked.
  syncLiveLayout(w,old.rich,true,true)
  resolved = resolvedSize()
  if resolved then return resolved end
  if not w.GetDesiredSize then return size end
  local before = w:GetDesiredSize()
  if not before then return size end
  local x,y = before.X,before.Y
  if x <= 0 or y <= 0 then return size end
  -- Keep the wrap budget fixed while comparing fit policies.
  w.OverFlowStrategy = mode == modes.ShrinkOnly and modes.None or modes.WrapOnly
  syncLiveLayout(w,old.rich,true,true)
  local ok,after = pcall(w.GetDesiredSize,w)
  w.OverFlowStrategy = mode
  if ok and after and after.X == x and after.Y == y then
    local height = probeHeight(w,old.rich,size*.75)
    return size,height and height < y*.9
  end
  if not ok or not after or after.Y <= y or after.X <= 0 then return size end
  local ratio = y/after.Y
  -- A different line count also changes height. Reject a wrap change
  -- unless both axes agree. ShrinkOnly never introduces a new line.
  if ratio >= .25 and (mode == modes.ShrinkOnly or math.abs(x-after.X*ratio) <= math.max(1,x*.04)) then
    return size*ratio
  end
  -- Fixed-width slots expose only the text height. Verify the inferred
  -- size with wrapping enabled and shrinking disabled. If uncapping just
  -- added a line, this probe will be too short to match the native layout.
  if after.X == x then
    for lines=1,2 do
      local points = size*ratio*lines
      if points > size then break end
      if points >= size*.25 then
        w.OverFlowStrategy = modes.WrapOnly
        local measured,height = pcall(probeHeight,w,old.rich,points)
        w.OverFlowStrategy = mode
        if not measured then error(height) end
        if height and math.abs(height-y) <= math.max(1,y*.04) then return points,true end
        -- One native line may have become two. Retry only when the
        -- first probe actually measured half the original height.
        if not height or math.abs(2*height-y) > math.max(1,y*.04) then break end
      end
    end
  end
  return size
end

-- A typeface name is not evidence that the font contains another weight.
-- Several packs alias Bold and Default to the very same face. Inspect the
-- current composite once and only select distinct, named weights.
local faceWeights = {thin=100,extralight=200,ultralight=200,light=300,semilight=350,book=350,
    default=400,normal=400,regular=400,medium=500,semibold=600,demibold=600,bold=700,
    extrabold=800,ultrabold=800,black=900,heavy=900}
local faceSets = {}
local function readFaces(font)
  local composite = font.CompositeFont
  local entries = composite and composite.DefaultTypeface and composite.DefaultTypeface.Fonts
  if not entries or entries:Length() < 2 then return false end
  local faces = {}
  for i=1,entries:Length() do
    local entry = entries:Get(i)
    local data,name = entry.Font,tostring(entry.Name)
    local key = name:lower():gsub("[ _%-]","")
    local style = key:match("italic$") or key:match("oblique$") or ""
    local weight = faceWeights[key:sub(1,#key-#style)]
    local source = data.FontFaceAsset or data.FontFilename
    if weight and source and source ~= "" then
      faces[name:lower()] = {name=name,style=style,weight=weight,source=source,index=data.SubFaceIndex or 0}
    end
  end
  return faces
end
local function lighterFace(font,name,reduction)
  if not font then return end
  if faceSets[font] == nil then
    local ok,faces = pcall(readFaces,font)
    faceSets[font] = ok and faces or false
  end
  local faces = faceSets[font]
  if not faces then return end
  local key = tostring(name):lower()
  local base = faces[key] or ((key == "" or key == "none") and faces.default)
  if not base then return end
  local lightest = base.weight
  local function matches(face)
    return face.style == base.style and face.weight < base.weight
        and (face.source ~= base.source or face.index ~= base.index)
  end
  for _,face in pairs(faces) do
    if matches(face) then lightest = math.min(lightest,face.weight) end
  end
  if lightest == base.weight then return end
  local target = base.weight-(base.weight-lightest)*reduction/100
  local best
  for _,face in pairs(faces) do
    if matches(face) and (not best or math.abs(face.weight-target) < math.abs(best.weight-target)
        or (math.abs(face.weight-target) == math.abs(best.weight-target) and face.weight < best.weight)) then
      best = face
    end
  end
  return best.name
end

-- Slate uses floating point sizes. Only SP's explicit rich-text override
-- takes integer points, both on first application and on live edits.
local function scaledSize(old,integer)
  local size = math.max(1,old.fittedSize*old.scale.size/100)
  if integer then
    size = math.floor(size+0.5)
    old.richSize = size
  end
  return size
end

-- Only touch explicitly requested fields. Never install a default style
-- over an inherited rich-text block or edit a shared font asset.
local function formatText(w,old,spec)
  local originalSize = old.base.size
  local localFont = not old.rich or w.bOverrideDefaultStyle
  local requested
  -- A zero size byte means 100%, including with other styles active.
  if spec.size > 0 and (not originalSize or originalSize <= 0) then
    old.pendingSize = true
  elseif spec.size > 0 then
    if not old.scale then
      if shrinks(w.OverFlowStrategy) then
        old.fitWidth = w.ShrinkWrapWidth or 0
        old.caption = w.GetText and tostring(w:GetText())
      end
      -- GetFont may already reflect the replacement's fit. Once the source
      -- fit is known, prevent a second shrink during the final prepass.
      local fitted,knownFit = originalSize,false
      if not old.match then
        fitted,knownFit = fittedSize(w,old)
      elseif (old.fitWidth or 0) > 0 then
        local ok,points,wrap,single = pcall(measureOriginalFit,w,old)
        if ok then
          old.wrap,old.singleLine = wrap,single
          if points then fitted,knownFit = points,true end
        end
      end
      old.fittedSize = fitted
      old.nativeFit = old.fitWidth ~= nil and fitted == originalSize and not knownFit
      if old.nativeFit and w.bOverride_MinSize ~= nil then
        local minimum = w.bOverride_MinSize and w.OverrideMinSize or w.DefaultMinSize
        if minimum and minimum > 0 then old.fitMinimum = minimum end
      end
    end
    old.scale,old.percent = spec,spec.size
    -- SP's explicit size wins over the base style. Inherited text must
    -- keep its style row, tint, materials and font family.
    requested = scaledSize(old,old.rich and (w.bOverrideFontSize or not localFont) and w.OverrideFontSize ~= nil)
  end
  if requested then prepareLayout(w,old,requested) end
  if old.richSize then
    old.observedSize = w.bOverrideFontSize and w.OverrideFontSize
    -- The SP override has no live setter. Publish the same size to the
    -- existing local run, without installing a style on inherited text.
    if not localFont then requested = nil end
  end
  local base = old.rich and w.DefaultTextStyleOverride
  local f = localFontInfo(w,old.rich)
  if not localFont or not f or not f.Size or f.Size <= 0 then return end
  local previous = old.format
  if not previous and not requested and spec.spacing == 0 and spec.thickness == 0 then return end
  f = editable(f)
  -- Undo only our previous edits in the private copy. Publish the new
  -- style once, without refitting or refreshing the original face first.
  if previous then
    if previous.spacing and f.LetterSpacing == previous.appliedSpacing then f.LetterSpacing = previous.spacing end
    restoreWeight(f,previous)
  end
  local saved = {}
  if requested then
    saved.size = old.base.localSize or originalSize or f.Size
    saved.requestedSize = requested
    f.Size = saved.requestedSize
  end
  if spec.spacing ~= 0 then
    saved.spacing = old.base.spacing or f.LetterSpacing or 0
    saved.appliedSpacing = saved.spacing + spec.spacing
    f.LetterSpacing = saved.appliedSpacing
  end
  if spec.thickness < 0 then
    local face = old.custom or (old.rich and w.bOverrideFontFamily and w.OverrideFontFamily)
        or (not old.rich and (current(w) or f).FontObject) or f.FontObject
    local lighter = lighterFace(face,f.TypefaceFontName,-spec.thickness)
    if lighter then
      saved.face,saved.lighter = f.TypefaceFontName,lighter
      f.TypefaceFontName = lighter
    end
  end
  if spec.thickness ~= 0 then
    local outline = f.OutlineSettings
    local tint = (base or w).ColorAndOpacity
    local color = tint and tint.SpecifiedColor
    if outline and not outline.OutlineMaterial and ((spec.thickness>0 and color) or (old.base.stroke or 0)>0) then
      saved.stroke = old.base.stroke or outline.OutlineSize
      saved.thickness = strokeWidth(saved.stroke,old.richSize or requested or originalSize or f.Size,spec.thickness)
      outline.OutlineSize = saved.thickness
      -- Keep an existing outline's own tint, fill and shadow policy.
      -- Only synthesize a matching stroke on previously unoutlined text.
      if saved.stroke == 0 then
        local c = outline.OutlineColor
        saved.color = {c.R,c.G,c.B,c.A}
        saved.separate = outline.bSeparateFillAlpha
        saved.shadow = outline.bApplyOutlineToDropShadows
        c.R,c.G,c.B,c.A = color.R,color.G,color.B,color.A*spec.thickness/100
        saved.tint = {c.R,c.G,c.B,c.A}
        outline.bSeparateFillAlpha = false
        outline.bApplyOutlineToDropShadows = false
      end
    end
  end
  if not next(saved) and not previous then return end
  old.format = saved
  local refit = writeStyle(w,old,f)
  if not next(saved) then old.format = nil end
  return refit or (not (previous and previous.size) and needsRefit(old))
end

-- These labels already match the original size. Keep manual styling.
local function labelStyle(w,theme)
  local spec = styles[theme]
  return spec and not nativeSizeLabels[w] and spec.matched or spec
end

-- Match the baseline without changing the layout, keycap position or
-- line advance. A widget animation that takes over Y owns it from then on.
local function alignBaseline(w,old,reset)
  local spec = not reset and old.scale
  local shift = old.shift
  if shift == false or (not shift and not (spec and spec.offset)) then return end
  if not w.SetRenderTranslation or not UE.FVector2D then return end
  local transform = w.RenderTransform
  local pos = transform and transform.Translation
  if not pos then return end
  if shift and pos.Y ~= shift.after and pos.Y ~= shift.before then old.shift = false return end
  local y = shift and shift.before or pos.Y
  local dy = 0
  if spec and spec.offset and not (old.rich and w.GetText and tostring(w:GetText()):find("<[iI][mM][gG]%s")) then
    local manual = spec.source.size
    local points = old.fittedSize*(manual == 0 and 100 or manual)/100
    local em = points*96/72
    dy = spec.offset*em
    -- Centered labels move when Slate applies a shortened advance to
    -- the last line too. Correct its half-height difference once, even
    -- for a multiline block. Keep explicit line spacing edits intact.
    local slot = replacements[old.role]
    if slot and slot.lineHeight and old.base.advance then
      local source = old.base.bottom and old.base.height or 1
      local target = w.ApplyLineHeightToBottomLine and w.LineHeightPercentage or 1
      local size = old.richSize or (old.format and old.format.appliedSize) or points*spec.ratio
      dy = dy+((1-source)*points*slot.lineHeight-(1-target)*size*slot.targetHeight)/2
    end
    dy = math.floor(math.max(-em*.25,math.min(em*.25,dy))+.5)
  end
  if pos.Y ~= y+dy then
    w:SetRenderTranslation(UE.FVector2D(pos.X,y+dy))
    old.shift = dy ~= 0 and {before=y,after=w.RenderTransform.Translation.Y} or nil
  end
end

-- SP can count the space at a soft break in the desired width, while
-- a newline removes it. In a centered prompt that difference moves
-- both the text and the keycap. Compare both layouts synchronously
-- when fitting the caption, never when the same words are republished.
local function preferNativeWrap(w,old)
  if not old.promptBreak or not old.broken or not w.GetDesiredSize or not w.ForceLayoutPrepass
      or tostring(w:GetText()) ~= old.broken then return end
  local ok,size = pcall(w.GetDesiredSize,w)
  if not ok or not size or size.X <= 0 or size.Y <= 0 then return end
  local width,height = size.X,size.Y
  local lines,bottom = w.LineHeightPercentage,w.ApplyLineHeightToBottomLine
  if not writeCaption(w,old.originalText) then return end
  keepLines(w,lines,bottom)
  alignBaseline(w,old)
  syncLiveLayout(w,old.rich,false,true)
  ok,size = pcall(w.GetDesiredSize,w)
  if tostring(w:GetText()) ~= old.caption then
    old.broken,old.originalText = nil,nil
    return
  end
  if ok and size and math.abs(size.Y-height) <= 1 and size.X >= width-1 and size.X <= old.appliedWidth+1 then
    width = size.X
    old.broken,old.originalText = nil,nil
  elseif writeCaption(w,old.broken) then
    keepLines(w,lines,bottom)
    alignBaseline(w,old)
    syncLiveLayout(w,old.rich,false,true)
  else
    return
  end
  -- Preserve the measured row through transient clears or a late font
  -- assignment. The next caption and reset both release this minimum.
  if w.SetMinDesiredWidth and w.MinDesiredWidth and width > w.MinDesiredWidth then
    editLayout(w,old,"MinDesiredWidth",width)
  end
end

local function setStyle(w,old,theme,base,spec,ready,rewrap,preparing)
  local live = old.base ~= nil
  old.role,old.base = theme,base
  old.match = base.size and base.size > 0 and spec and spec.ratio
  if old.custom or old.applied or (old.native and old.font) then snapText(w,old,true) end
  adjustLines(w,old,spec and spec.lineSpacing or 100,lineFactors[theme])
  old.spec = spec
  if ready and not spec then
    if old.layout then syncLiveLayout(w,old.rich,false,preparing) end
    return
  end
  local firstFit = old.match and not old.scale
  local refit = spec and formatText(w,old,spec)
  if firstFit and old.fitWidth and not old.nativeFit then refit = true end
  -- Rebuild named runs only once, after localization, line metrics and
  -- the local font have all been applied. Earlier runs cache stale sizes.
  if old.rich and (not old.styleOnly or old.layout or old.frozen or old.format or old.richSize) then
    rebuildRuns(w)
  end
  local faceChanged = not live and not old.styleOnly and not ready
  if faceChanged or live or old.format or old.layout or old.frozen or old.richSize then
    -- Rich runs can reset translation. Position the action label before
    -- its parent measures the row, then check again after reconstruction.
    if actionOwners[w] then alignBaseline(w,old) end
    local widthChanged = faceChanged and w.ForceLayoutPrepass and gameFitsText(w,old)
    if widthChanged and shrinks(w.OverFlowStrategy) then old.syncFit = true end
    syncLiveLayout(w,old.rich,refit or rewrap or widthChanged or (not live and spec and spec.spacing ~= 0),
        live or preparing or faceChanged or old.scale)
    preferNativeWrap(w,old)
  end
  alignBaseline(w,old)
end

-- A live localization pass can write its previous fit back to the font.
-- Snapshot scalars before the call, including during profile restoration,
-- so a refresh uses the same authored basis as a fresh widget.
local function refresh(w,rich)
  local height,bottom = w.LineHeightPercentage,w.ApplyLineHeightToBottomLine
  local localFont = not rich or w.bOverrideDefaultStyle
  local before = localFont and localFontInfo(w,rich)
  local spacing = before and before.LetterSpacing
  local size = before and before.Size
  local enabled,override = rich and w.bOverrideFontSize,rich and w.OverrideFontSize
  if rich then w:RefreshLocalizedResources() else thawed(w,w.RefreshLocalizedResources) end
  local f = localFontInfo(w,rich)
  if f and (not rich or w.bOverrideDefaultStyle) and
      ((spacing and spacing ~= f.LetterSpacing) or (size and size > 0 and size ~= f.Size)) then
    f = editable(f)
    if spacing then f.LetterSpacing = spacing end
    if size and size > 0 then f.Size = size end
    if rich then w:SetDefaultFont(f) else thawed(w,w.SetFont,f) end
  end
  if enabled ~= nil and override and (not enabled or override > 0) then
    if w.OverrideFontSize ~= override then w.OverrideFontSize = override end
    if w.bOverrideFontSize ~= enabled then w.bOverrideFontSize = enabled end
  end
  keepLines(w,height,bottom)
  return rich or current(w)
end

-- A later UMG sync can quantize a fractional point size. Recognize its
-- nearest integer so it is never scaled again as a new authored baseline.
local function ownsSize(saved,size)
  return size == saved.appliedSize or (saved.appliedSize and size ~= saved.size and size == math.floor(saved.appliedSize+.5))
end

local function restoreStyle(w,old,image)
  if old.broken then captionBreak(w,old,true) end
  if old.shift then alignBaseline(w,old,true) end
  local saved = old.format
  local refit = saved and not image and gameFitsText(w,old)
  -- Restoring layout can itself change Size. Check ownership first.
  local restoreSize = saved and saved.size and not image and
      ownsSize(saved,localFontInfo(w,old.rich).Size)
  local layoutChanged = old.layout and updateLayout(w,old,true)
  if saved and not image then
    local f = editable(localFontInfo(w,old.rich))
    if restoreSize then f.Size = saved.size end
    if saved.spacing and f.LetterSpacing == saved.appliedSpacing then f.LetterSpacing = saved.spacing end
    restoreWeight(f,saved)
    setLocalFont(w,old.rich,f,refit)
  end
  if (layoutChanged or saved) and old.rich and not old.native and not image then rebuildRuns(w) end
  -- Restore the original text and layout before re-freezing.
  if old.frozen and w.bWrapFrozen == false then w.bWrapFrozen = true end
  if (restoreSize or layoutChanged or old.frozen) and w.InvalidateLayoutAndVolatility then
    w:InvalidateLayoutAndVolatility()
  end
  return refit or (layoutChanged and (restoreSize or old.richSize) and (old.frozen or shrinks(w.OverFlowStrategy)))
end

local function restore(w,old,switchFace)
  if not valid(w) then return end
  local image = old.rich and richContent(w)
  -- The restoration prepass can write a fitted size back into Font
  -- after localization. Carry the authored size across this rebind only
  -- when the label still has our edit. Respect new sizes from the game.
  local saved = old.format
  local authored
  if switchFace and not image and saved and saved.size then
    local size = localFontInfo(w,old.rich).Size
    authored = ownsSize(saved,size) and saved.size or size
  end
  local rewrap = restoreStyle(w,old,image) or (old.format and old.format.spacing)
      or (not image and not old.styleOnly and w.ForceLayoutPrepass and gameFitsText(w,old))
  if old.styleOnly then
    if not image and (old.format or old.layout or old.frozen) then syncLiveLayout(w,old.rich,rewrap,true) end
    return authored
  end
  if rewrap and shrinks(w.OverFlowStrategy) then old.syncFit = true end
  if old.native then
    if image then return end
    refresh(w,old.rich)
    if old.rich then rebuildRuns(w) end
    if rewrap or old.layout or old.format then syncLiveLayout(w,old.rich,rewrap,true) end
    return authored
  end
  if not applied(w,old) then return end
  if old.custom then
    if old.policy then w.FontLocalizationPolicy = old.policy end
    if old.rich then
      w.bOverrideFontFamily, w.OverrideFontFamily = old.override, old.family
      if old.style then
        local f = image and w.DefaultTextStyleOverride.Font or editable(w.DefaultTextStyleOverride.Font)
        f.FontObject, f.TypefaceFontName = old.font, old.face
        if not image then setLocalFont(w,true,f) end
      end
    else
      local f = editable(localFontInfo(w,false))
      f.FontObject, f.TypefaceFontName = old.font, old.face
      setLocalFont(w,false,f,true)
    end
  else
    w[old.key] = old.theme
  end
  if image then return end
  if w.RefreshLocalizedResources then refresh(w,old.rich)
  elseif not old.custom and w.SetFont then w:SetFont(w:GetFont()) end
  if rewrap or old.layout or old.format then syncLiveLayout(w,old.rich,rewrap,true) end
  return authored
end

local folders = {EN="en", KO="ko", ZH="ZH", JA="JA", TH="TH", RU="RU"}
local roles = {"Default", "Serif", "Art", "Numeric"}
local choices = {}
local packs, language = {}, nil
local latin = {DE=true, ES=true, FR=true, ID=true, PT=true, VI=true}
local function gameAsset(code,choice,prefix)
  if choice == 3 or choice == 4 then code = "Common" end
  if choice <= 2 and not folders[code] then return end
  -- Martian has a standalone UFont outside the four language themes.
  local name = prefix .. (choice == 6 and "Martian" or code .. "_" .. roles[choice])
  local dir = choice == 6 and "Common/Martian" or "Packs/" .. (folders[code] or code)
  return name,"/Game/Font/" .. dir .. "/" .. name .. "." .. name
end
local function bundled(code, choice)
  if not UE.LoadObject then return end
  local name,path = gameAsset(code,choice,"SPUIFont_")
  if not name then return end
  -- Never retry a missing pack on every label. A new selection, Refresh
  -- or a profile change starts a fresh lookup.
  if packs[name] == nil or (packs[name] and not valid(packs[name])) then
    packs[name] = false
    packs[name] = UE.LoadObject(path) or false
  end
  return packs[name]
end

-- The manager resolves named rich-text runs and new widgets before they
-- have a panel or an open event. Prefer this path over repainting labels.
local manager, originalRoles = nil, {}
local runtimeFonts = {}

-- A UFont is part of Slate's character-list key. Give each replacement
-- its own runtime composite, including when switching between game faces.
-- Copy the entire typeface so script ranges, fallback faces and weights
-- remain intact. Never edit the game's font or flush the global atlas.
local function runtimeFont(source,points)
  if not valid(source) or source.FontCacheType ~= UE.EFontCacheType.Runtime then return end
  local composite = source.CompositeFont
  local entries = composite and composite.DefaultTypeface.Fonts
  if not entries or entries:Length() == 0 then return end
  local font = UE.NewObject(UE.UFont,_SP.OwningGameInstance)
  if not valid(font) or font == source then return end
  font.FontCacheType = UE.EFontCacheType.Runtime
  font.CompositeFont = composite.Copy and composite:Copy() or composite
  if font.CompositeFont.DefaultTypeface.Fonts:Length() ~= entries:Length() then return end
  local size = points or source.LegacyFontSize
  if size and font.LegacyFontSize ~= size then
    font.LegacyFontSize = size
  end
  return font
end

-- A transient composite can have a zero Canvas size. Only a separate
-- measurement copy gets a reference size, never the active game font.
local function measurementCopy(font)
  if font.LegacyFontSize ~= 0 then return end
  local ok,copy = pcall(runtimeFont,font,36)
  if ok and copy and copy.LegacyFontSize == 36 then
    runtimeFonts[copy] = UnLua.Ref(copy)
    if runtimeFonts[copy] then return copy end
  end
end
local owner, profileVersion, martianMode
local function resolved(fm, theme, font)
  local info = fm:ResolveFontInfo(UE.FSlateFontInfo(),UE.ESPFontLocalizationPolicy.UseLanguageTheme,theme)
  return info and info.FontObject == font
end

local function restoreSlot(theme,slot)
  if not valid(manager) then return end
  local map = manager.ActiveProfile and manager.ActiveProfile.CompositeFonts
  if map and map:Find(theme) == slot.font and valid(slot.original) then
    map:Add(theme,slot.original)
  end
end

local function releaseProfile()
  for theme,slot in pairs(replacements) do
    local ok, err = pcall(restoreSlot,theme,slot)
    if not ok then report("Font restore",err) end
    if UnLua and UnLua.Unref then pcall(UnLua.Unref,slot.ref) end
  end
  manager, replacements, originalRoles = nil, {}, {}
  measureCanvas = nil
end

local function bindProfile(fm)
  if not fm or not fm.ResolveFontInfo or not UE.FSlateFontInfo or fm.DebugOverrideFont then return end
  manager = fm
  -- Snapshot before writing so reciprocal substitutions are independent.
  -- Keep the original transient composite alive for exact restoration.
  local map = fm.ActiveProfile and fm.ActiveProfile.CompositeFonts
  if not map or not map.Find then return end
  local originals = {}
  for _,role in ipairs(roles) do
    local theme = UE.ESPFontTheme[role]
    local font = map:Find(theme)
    originals[theme] = font
    -- Plain labels can carry anonymous composites (Font_19, etc.).
    -- Only infer a category if exactly one original theme uses this object.
    if font then
      if originalRoles[font] == nil then originalRoles[font] = theme
      else originalRoles[font] = false end
    end
  end
  if not map.Add or not UnLua or not UnLua.Ref or not UnLua.Unref then return end
  for theme,original in pairs(originals) do
    local choice = choices[theme]
    local target = fonts[theme] or (roles[choice] and originals[UE.ESPFontTheme[roles[choice]]])
    if original ~= target and valid(original) and valid(target) then
      local ref = UnLua.Ref(original)
      if ref then
        replacements[theme] = {font=target,original=original,ref=ref}
        map:Add(theme,target)
        if not resolved(fm,theme,target) then
          if map:Find(theme) == target then map:Add(theme,original) end
          replacements[theme] = nil
          UnLua.Unref(ref)
          elseif styles[theme] and styles[theme].matched then
            replacements[theme].measureOriginal = measurementCopy(original)
            replacements[theme].measureTarget = measurementCopy(target)
        end
      end
    end
  end
end

-- Measure once per distinct font at profile binding. Prefer baseline
-- distance. If Canvas ignores newlines, compare normalized single-line
-- heights for BOTH faces rather than mixing two kinds of measurement.
local retryLines
local function measureLines(retry)
  if not UE.UCanvas or not UE.FVector2D or not valid(_SP.OwningGameInstance) then return end
  local canvas = UE.NewObject(UE.UCanvas,_SP.OwningGameInstance)
  if not valid(canvas) or not canvas.K2_TextSize then return "Font measurement canvas unavailable" end
  measureCanvas = canvas
  local scale,cache = UE.FVector2D(1,1),{}
  local function metrics(font)
    if cache[font] ~= nil then return cache[font] end
    cache[font] = false
    local size = font.LegacyFontSize or 0
    if size <= 0 then size = 1 end
    local one = canvas:K2_TextSize(font,"0",scale).Y
    local two = canvas:K2_TextSize(font,"0\n0",scale).Y
    if one > 0 and two >= one then
      cache[font] = {height=one/size,advance=two>one and (two-one)/size or nil}
    end
    return cache[font]
  end
  local function compare(theme,original,target)
    if not valid(original) then return "original unavailable" end
    local a,b = metrics(original),metrics(target)
    if not a or not b then return not a and "no source height" or "no target height" end
    local factor = a.advance and b.advance and a.advance/b.advance or a.height/b.height
    if not (factor >= .5 and factor <= 2) then return "incompatible heights" end
    local slot = replacements[theme]
    if slot and (original.LegacyFontSize or 0) > 0 and (target.LegacyFontSize or 0) > 0 then
      slot.lineHeight,slot.targetHeight = a.height,b.height
    end
    if math.abs(factor-1) <= .001 then return end
    if retry and not lineFactors[theme] then
      -- A lazy face returned no usable metrics on the first frame.
      -- Repair just its labels, including pooled entries outside the tree.
      for w,old in pairs(owned) do
        if old.role == theme then
          old.base.advance = nil
          old.pendingLines = {percent=old.spec and old.spec.lineSpacing or 100,factor=factor}
          seen[w],wait = nil,0
          stack[#stack+1] = w
        end
      end
    end
    lineFactors[theme] = factor
  end
  local failures = {}
  for i=1,5 do
    local role = roles[i] or "Martian"
    local theme = i == 5 and role or UE.ESPFontTheme[role]
    local slot = replacements[theme]
    if not lineFactors[theme] and (slot or (i == 5 and valid(fonts.Martian))) then
      local _,reason = pcall(compare,theme,slot and (slot.measureOriginal or slot.original) or bundled(language,6),
                                          slot and (slot.measureTarget or slot.font) or fonts.Martian)
      if reason then
        local target = choices[theme]
        failures[#failures+1] = role.." to "..(roles[target] or (target==6 and "Martian" or "file")).." ("..tostring(reason)..")"
      end
    end
  end
  if #failures > 0 then return table.concat(failures,", ") end
end

local function needsCaptionFit(w,old,caption,preparing,styleChanged)
  if not old.fitWidth then return false end
  if old.retryFit or (old.pendingWrap and layoutReady) or preparing == "constructed" then return true end
  -- Replaying the original width on a recycled prompt is handled
  -- by updateLayout. Only a new width budget needs a new fit.
  local width = w.ShrinkWrapWidth or 0
  if (old.appliedWidth or old.fitWidth) ~= width and not (old.promptBreak and old.fitWidth == width) then return true end
  if actionOwners[w] then
    if old.broken and not old.promptBreak then return true end
    if old.match and not old.nativeFit and not old.actionWord and old.caption and old.caption:match("^%S+$") then return true end
  end
  return (preparing or old.match or styleChanged) and old.caption
      and (caption or tostring(w:GetText())) ~= (old.broken or old.caption)
end

local function updateLabel(w,old,f,caption,preparing,refreshQuest)
  local rich,saved = old.rich,old.format
  local spec = labelStyle(w,old.role)
  local resized = old.scale and old.percent ~= old.scale.size
  -- Repeated assignment of the same words only removes our break.
  -- Reinsert it without publishing a vanilla font and prepass.
  local repaired = old.broken and caption == old.caption and old.spec == spec
      and writeCaption(w,old.broken) and tostring(w:GetText()) == old.broken
  if repaired then caption = old.broken end
  local refitCaption = needsCaptionFit(w,old,caption,preparing,old.spec ~= spec)
  if old.spec ~= spec or resized then
    captureLiveLines(w,old)
    -- A page may finish assigning the actual size after construction.
    -- Never adopt our own scaled size as the new baseline.
    if not old.scale then
      local size = fontSize(w,rich,f)
      if size and size > 0 then old.base.size = size end
    end
  end
  if old.spec ~= spec or refitCaption then
    local rewrap = (old.spec and old.spec.spacing or 0) ~= (spec and spec.spacing or 0)
    old.pendingLines,old.pendingSize = nil,nil
    -- Only returning to game fitting needs the original width policy.
    -- A tracking, weight or line edit keeps the live face and layout.
    if not spec or (old.scale and spec.size == 0) or refitCaption then
      rewrap = restoreStyle(w,old,false) or rewrap
      old.layout,old.frozen,old.format,old.richSize = nil,nil,nil,nil
      old.scale,old.percent,old.spec,old.fittedSize = nil,nil,nil,nil
      if not old.retryFit or (caption and old.caption ~= caption) then old.fitAttempts = nil end
      old.retryFit = nil
      old.caption,old.fitWidth,old.wrap,old.singleLine,old.actionWord = nil,nil,nil,nil,nil
      old.promptBreak = nil
      old.nativeFit,old.fitMinimum,old.appliedWidth = nil,nil,nil
      if refitCaption and spec and spec.size > 0 then
        syncLiveLayout(w,rich,true,true)
        rewrap = false
      end
      old.pendingWrap,old.liveWrap = nil,nil
    end
    if old.styleOnly and not spec then
      owned[w] = nil
      syncLiveLayout(w,rich,rewrap,true)
    else
      setStyle(w,old,old.role,old.base,spec,false,rewrap)
    end
    return
  end
  -- Recycled entries may get their authored policy or size back
  -- without changing the face. Leave unrelated game edits alone.
  local thaw = old.frozen and w.bWrapFrozen
  if thaw then w.bWrapFrozen = false end
  local changed,refitted
  if old.layout then changed,refitted = updateLayout(w,old,false) end
  changed = changed or thaw or refreshQuest
  local pendingSnap = old.pendingSnap and layoutReady
  if pendingSnap then
    snapText(w,old,true)
    changed = true
  end
  local pending = old.pendingLines
  if pending and layoutReady then
    old.pendingLines = nil
    adjustLines(w,old,pending.percent,pending.factor)
    changed = true
  end
  if resized then
    local target = scaledSize(old,old.richSize ~= nil)
    if saved and saved.size then saved.requestedSize = target end
    -- The other edits are still active, including line spacing.
    prepareLayout(w,old,target)
    changed = true
  end
  if old.richSize then old.observedSize = w.bOverrideFontSize and w.OverrideFontSize end
  local rewritten,refit = replayStyle(w,old,f,resized)
  if resized then old.percent = old.scale.size end
  -- SetText already refreshed a restored newline. Rebuilding the
  -- same rich runs again briefly drops their translation.
  if (changed or rewritten or (repaired and not old.promptBreak)) and rich then rebuildRuns(w) end
  if changed or rewritten or repaired then
    if actionOwners[w] then alignBaseline(w,old) end
    syncLiveLayout(w,rich,refit or refitted or (changed and not resized and needsRefit(old)),
        old.scale or preparing or pending or pendingSnap or refreshQuest)
    if resized then preferNativeWrap(w,old) end
  elseif preparing and preparing ~= "check" and old.base.advance
      and (not actionOwners[w] or preparing == "constructed") then
    -- List reuse can replace only Slate's layout. Matching UMG
    -- values alone cannot tell us whether the live copy survived.
    syncLiveLayout(w,rich,preparing == "constructed" and gameFitsText(w,old),true)
  end
  if changed or rewritten or repaired or preparing then alignBaseline(w,old) end
  if not rewritten and saved and saved.size then saved.observedSize = f.Size end
end

local function applyLabel(w, rich, plain, preparing)
  if actionOwners[w] and w.GetText then liveCaptions[w] = true end
  local old = owned[w]
  local replacing = switching and switching[w]
  if replacing then
    switching[w] = nil
    preparing = true
  end
  local skip,hasRuns,empty,caption,mixed
  if rich then
    skip,hasRuns,empty,caption,mixed = richContent(w,menuNames[w])
  elseif (preparing or actionOwners[w]) and w.GetText then
    caption = tostring(w:GetText())
    empty = caption == ""
    skip = empty
  end
  -- A clear between two assignments isn't a newly constructed label.
  -- Don't schedule a zero-width prepass or replace its pending layout.
  if empty and old and actionOwners[w] then
    old.empty = true
    return
  end
  local quest = rich and questPrompts[w]
  if rich and not quest and not old and w.GetText and w.GetName
      and tostring(w:GetName()) == "RichText_Operation" then
    -- Some task widgets only expose the rich block through their tree.
    quest = {row=w.GetParent and w:GetParent() or w}
    questPrompts[w] = quest
  end
  local refreshQuest = quest and (quest.caption ~= (caption or "") or preparing == "constructed")
  if quest then quest.caption = caption or "" end
  if refreshQuest and not preparing then preparing = true end
  -- Generation can precede the caption, its width or even the Slate
  -- widget. Follow just these entries, independently of the HUD scan.
  if preparing == true and (empty or (not skip and (quest or menuNames[w] or shrinks(w.OverFlowStrategy)
      or (replacing and w.GetDesiredSize and w.ForceLayoutPrepass and w.LineHeightPercentage)
      or (old and old.fitWidth)))) then
    pendingLabels = pendingLabels or {}
    pendingLabels[w] = {rich=rich,plain=plain,empty=empty,age=0,width=w.ShrinkWrapWidth}
    if quest and not empty and w.GetDesiredSize and w.ForceLayoutPrepass then
      local size = w:GetDesiredSize()
      if not size or size.X <= 0 or size.Y <= 0 then pendingLabels[w].height = 0 end
    end
  elseif preparing and pendingLabels and pendingLabels[w] then
    pendingLabels[w].empty = empty
  end
  if skip then
    if old then
      restore(w,old)
      owned[w] = nil
    end
    return
  end
  local key = not plain and w.bOverrideFontTheme and "OverrideFontTheme" or "FontTheme"
  if type(replacing) == "number" and (not rich or w.bOverrideDefaultStyle) then
    local font = localFontInfo(w,rich)
    if font and font.Size < replacing then
      font = editable(font)
      font.Size = replacing
      setLocalFont(w,rich,font,true)
    end
  end
  if old then
    old.empty = nil
    -- The same quest widget can get a different action and inline key
    -- without changing its theme, width or reported font object.
    if refreshQuest and old.native then refresh(w,true) end
    -- A pooled label can switch category or get a new authored size
    -- while keeping its font object. Rebase once on the new size.
    local f = localFontInfo(w,rich)
    local saved = old.format
    if (not plain and (old.native or old.custom or old.styleOnly) and old.declared ~= w[key])
        or (saved and saved.size and f.Size ~= saved.size and not ownsSize(saved,f.Size))
        or (old.pendingSize and (fontSize(w,rich,f) or 0) > 0) then
      restore(w,old)
    else
      local direct = old.styleOnly or old.native
      -- Discovery uses the localized getter. The serialized Font can
      -- still point at the source family while the active one is correct.
      if (direct and (rich or f.FontObject == old.font or current(w).FontObject == old.font))
          or (not direct and applied(w,old)) then
        updateLabel(w,old,f,caption,preparing,refreshQuest)
        return
      end
      if old.format or old.layout or old.frozen then restore(w,old) end
    end
    owned[w] = nil
  end
  local policy = not plain and w.FontLocalizationPolicy
  local theme = not plain and w[key]
  local themes = UE.ESPFontTheme
  local themed = policy == UE.ESPFontLocalizationPolicy.UseLanguageTheme
  local slot = replacements[theme]
  local f = rich and w.DefaultTextStyleOverride.Font or current(w)
  local base
  local object = rich and w.bOverrideFontFamily and w.OverrideFontFamily or (f and f.FontObject)
  -- Martian is a separate UFont. Do not reinterpret a language theme
  -- that the user deliberately redirected to that same UFont.
  local name
  if object and (not themed or not slot or slot.font ~= object) and object.GetName then
    name = tostring(object:GetName())
  end
  local standalone = (martianMode and themed) or name == "SPUIFont_Martian" or name == "SPUIFace_Martian"
  -- Each named style can select its own theme within a single block.
  -- Rebuild the layout without forcing all its spans to the base theme.
  local inheritedRuns = rich and (hasRuns or not theme) and (choices[theme] or 0) == 0
  if not standalone and themed and w.RefreshLocalizedResources and (slot or (inheritedRuns and next(replacements))) then
    base = originalStyle(w,rich)
    -- A newly constructed widget may already have the resolved face.
    -- A second localization pass during discovery can change its layout.
    local ok, result = true, f
    local active = object
    if rich and not w.bOverrideFontFamily and not w.bOverrideDefaultStyle then
      local base = w.DefaultTextStyle
      active = base and base.Font and base.Font.FontObject
    end
    local ready = not replacing and not hasRuns and not mixed and not quest and slot and active == slot.font
    if not ready then ok, result = pcall(refresh,w,rich) end
    if ok and (rich or (result and result.FontObject == slot.font)) then
      owned[w] = {native=true,rich=rich,font=slot and slot.font,declared=theme}
      setStyle(w,owned[w],theme,base,labelStyle(w,theme),ready,false,preparing)
      return
    end
    if not rich then f = current(w) end
  end
  if not f then return end
  local code, family
  if standalone then
    theme = "Martian"
  elseif originalRoles[object] and (plain or not themed) then
    theme = originalRoles[object]
    object = nil
  elseif name then
    code, family = name:match("^SPUIFont_(%a+)_(%a+)")
    if name == "SPUISerif-Regular_Font_New" then code, family = "ZH", "Serif" end
    -- Runtime composites and engine text labels lack a pack suffix.
    if name == "Roboto" or name == "Font" or name:match("^Font_%d+$") then
      theme = theme or themes.Default
      object = nil
    end
  end
  -- Plain and fixed-policy labels can still use the game's font families.
  -- Leave icons and locally authored faces alone.
  if not standalone and (not themed or not theme) then
    if family and (folders[code] or code == "Common") then
      theme = themes[family]
    elseif not object then
      theme = theme or themes.Default
    else
      return
    end
  end
  local choice = choices[theme]
  if not choice or choice == 0 then
    if styles[theme] then
      local saved = {styleOnly=true,rich=rich,font=f.FontObject,declared=not plain and w[key]}
      owned[w] = saved
      setStyle(w,saved,theme,originalStyle(w,rich),styles[theme],false,false,preparing)
      if not saved.format and not saved.layout and not saved.frozen and not saved.richSize
          and not saved.pendingLines then owned[w] = nil end
    end
    return
  end
  local custom = fonts[theme]
  if not standalone and not custom and roles[choice] then
    -- A theme redirect can resolve to another replacement. Prefer the
    -- original destination even for reciprocal and chained selections.
    local source = replacements[themes[roles[choice]]]
    custom = source and source.original or (replacements[theme] and replacements[theme].font)
    if not custom and (language or plain or policy ~= UE.ESPFontLocalizationPolicy.UseLanguageTheme) then
      custom = bundled(language or code, choice)
    end
  end
  base = base or originalStyle(w,rich)
  if valid(custom) then
    local saved = {custom=custom, policy=policy, rich=rich, font=f.FontObject, face=f.TypefaceFontName,
                   declared=not plain and w[key]}
    if rich then saved.override, saved.family = w.bOverrideFontFamily, w.OverrideFontFamily end
    owned[w] = saved
    if rich then
      -- Inherited prompts need localization to build their base style.
      -- Only update the local font when a style override already exists.
      saved.style = w.bOverrideDefaultStyle and f.Size > 0
      if not saved.style then saved.policy = nil end
    end
    if saved.policy then w.FontLocalizationPolicy = UE.ESPFontLocalizationPolicy.KeepLocalFont end
    if rich then w.bOverrideFontFamily, w.OverrideFontFamily = true, custom end
    if not rich or saved.style then
      f = editable(localFontInfo(w,rich))
      f.FontObject, f.TypefaceFontName = custom, "Default"
      setLocalFont(w,rich,f,true)
    end
  elseif standalone or not roles[choice] or plain or not themed then
    return
  else
    local target = themes[roles[choice]]
    if target == theme then return end
    owned[w] = {theme=theme, applied=target, key=key, rich=rich}
    w[key] = target
  end
  if w.RefreshLocalizedResources then refresh(w,rich)
  elseif not custom and w.SetFont then w:SetFont(w:GetFont()) end
  setStyle(w,owned[w],theme,base,labelStyle(w,theme),false,false,preparing)
end

local promptBindings = {}
local function apply(w,rich,plain,preparing)
  local binding = promptBindings[w]
  if not binding then return applyLabel(w,rich,plain,preparing) end
  if binding.busy then return end
  binding.busy = true
  local ok,err = pcall(applyLabel,w,rich,plain,preparing)
  binding.busy = false
  if not ok then error(err) end
end

-- Prefer the game's typed delegate bridge. The native multicast interface
-- also exposes events without a corresponding bridge (entry generation).
local function listen(w,binding,key,register,callback)
  local event = w[key]
  if not event then return end
  if register then
    local ok,id = pcall(register,binding.owner,event,listeners,callback)
    if ok and id then binding.id = id return end
  end
  if not valid(binding.instance) or not event.Add or not event.Remove then return end
  -- Each view type can have a different signature for the same field.
  local fn = function(...) callback(...) end
  local ok,result = pcall(event.Add,event,binding.instance,fn)
  if ok and result ~= false then binding[key] = fn end
end

local function bindView(w,prepared)
  local delegates, instance = _SP.DelegateEntry, _SP.OwningGameInstance
  local binding = {owner=delegates,instance=instance,manager=prepared~=nil}
  views[w] = binding
  if prepared then
    listen(w,binding,"OnUserWidgetClassReady",delegates and delegates.RegisterWidgetClassReadyDelegate,prepared)
  else
    -- A list can populate a recycled row between these two events.
    listen(w,binding,"BP_OnEntryInitialized",delegates and delegates.RegisterEntryInitializedDelegate,entryReady)
    listen(w,binding,"BP_OnEntryGenerated",nil,entryReady)
  end
end

local function entries(w, queue)
  if not views[w] and (w.BP_OnEntryInitialized or w.BP_OnEntryGenerated) then bindView(w) end
  -- The game iterates CustomView by key. A sparse UE map can also expose
  -- Length/Get, but its keys are item indices, not one-based array positions.
  local items = w.GetDisplayedEntryWidgets and w:GetDisplayedEntryWidgets()
  local before = #queue
  if items then
    for _,item in pairs(items) do
      if type(item) == "userdata" or type(item) == "table" then queue[#queue+1] = item end
    end
    if #queue == before and items.Length and items.Get then
      for i=1,items:Length() do queue[#queue+1] = items:Get(i) end
    end
  end
  if #queue == before and w.GetEntryWidgetFromItem and w.GetListItems then
    local n = w:GetListItems()
    if type(n) == "number" then
      for i=0,math.min(n,128)-1 do queue[#queue+1] = w:GetEntryWidgetFromItem(i) end
    end
  end
end

-- Only force a group measurement on initial discovery, profile changes
-- and reset. Per-field updates can arrive mid-refresh with empty siblings.
local actions = setmetatable({}, {__mode="k"})
local function arrangeActions(reset)
  for panel,dirty in pairs(actions) do
    if not valid(panel) then actions[panel] = nil
    elseif dirty or reset then
      actions[panel] = false
      for i=1,7 do
        local row = panel["UMG_CommonActionEntry_Operation"..i]
        if valid(row) and row.InvalidateLayoutAndVolatility then row:InvalidateLayoutAndVolatility() end
      end
      if panel.InvalidateLayoutAndVolatility then panel:InvalidateLayoutAndVolatility() end
      if panel.ForceLayoutPrepass then panel:ForceLayoutPrepass() end
      if reset then actions[panel] = nil end
    end
  end
end

-- A controller can change a prompt after FastTick but before paint.
-- Observe just the prompt text fields. Some SP variants do not broadcast
-- changes, so keep the existing readback for those and for style resets.
local function observePrompt(w)
  if promptBindings[w] or not w.K2_AddFieldValueChangedDelegate
      or not w.K2_RemoveFieldValueChangedDelegate or not UE.FFieldNotificationId then return end
  local binding = {}
  local rich = w:IsA(UE.USPRichTextBlock.StaticClass())
  local plain = not rich and not w:IsA(UE.USPTextBlock.StaticClass())
  local busy = false
  local function changed()
    if busy or binding.busy or writingCaption == w or last == 0 or promptBindings[w] ~= binding then return end
    local panel,quest = actionOwners[w],questPrompts[w]
    if not valid(w) or not (valid(panel) or (quest and valid(quest.row))) then return end
    busy = true
    local ok,err = pcall(apply,w,rich,plain,true)
    busy = false
    if not ok then report("HUD prompt",err) end
  end
  for _,name in ipairs({"Text","Font"}) do
    local field = UE.FFieldNotificationId()
    field.FieldName = name
    local handler = {w,changed}
    local ok,result = pcall(w.K2_AddFieldValueChangedDelegate,w,field,handler)
    if ok and result ~= false then
      binding[#binding+1] = {field=field,handler=handler}
      promptBindings[w] = binding
    end
  end
end

local function visit(w, stack, seen, preparing)
  if not valid(w) or seen[w] then return end
  seen[w] = true
  if w:IsA(UE.USPTextBlock.StaticClass()) then apply(w,false,false,preparing)
  elseif w:IsA(UE.USPRichTextBlock.StaticClass()) then apply(w,true,false,preparing)
  elseif w:IsA(UE.UTextBlock.StaticClass()) then apply(w,false,true,preparing)
  else
    local start = #stack
    if w.BP_OnEntryInitialized or w.BP_OnEntryGenerated or w.GetDisplayedEntryWidgets or w.GetEntryWidgetFromItem then
      local ok, err = pcall(entries,w,stack)
      if not ok then failed = err end
    end
    if w:IsA(UE.UUserWidget.StaticClass()) then
      local class = w.GetClass and w:GetClass()
      local name = class and class.GetName and tostring(class:GetName())
      if name == "UMG_InputPrompt_C" then return end
      -- Some labels are only accessible through their owner's tree.
      local fields = nativeSizeFields[name]
      if fields then
        for _,field in ipairs(fields) do
          local label = w[field] or (w.GetWidgetFromName and w:GetWidgetFromName(field))
          if label then nativeSizeLabels[label] = true end
        end
      end
      if name == "UMG_Common_Operation_C" and (actions[w] == nil or preparing) then
        if actions[w] == nil then actions[w] = true end
        for i=1,7 do
          local row = w["UMG_CommonActionEntry_Operation"..i]
          if row then
            actionOwners[row] = w
            stack[#stack+1] = row
          end
        end
      end
      if name and name:find("UMG_MainMenu_CoreFuncEntry",1,true) then
        menuRows[w] = true
      end
      local tree = w.WidgetTree
      if tree then stack[#stack+1] = tree.RootWidget end
      if w.CustomView_CoreFunc then stack[#stack+1] = w.CustomView_CoreFunc end
      -- Bound labels on pooled entries can sit outside their panel tree.
      local first,second = w.Text_Name,w.TextBlock_Name
      if menuRows[w] then
        if first then menuNames[first] = true end
        if second then menuNames[second] = true end
      end
      if first then stack[#stack+1] = first end
      if second then stack[#stack+1] = second end
      local link = w.RichText_Operation
      if valid(link) and link:IsA(UE.USPRichTextBlock.StaticClass()) and link.GetText then
        if not questPrompts[link] or questPrompts[link].row ~= w then questPrompts[link] = {row=w} end
        stack[#stack+1] = link
      end
    elseif w:IsA(UE.UPanelWidget.StaticClass()) then
      for i=0,w:GetChildrenCount()-1 do stack[#stack+1] = w:GetChildAt(i) end
    end
    local panel = actionOwners[w]
    if panel then
      for i=start+1,#stack do actionOwners[stack[i]] = panel end
    end
  end
  if (questPrompts[w] or (actionOwners[w] and liveCaptions[w])) and not promptBindings[w] then
    pcall(observePrompt,w)
  end
end

local function queueColumns(pending,controller,known)
  local columns = controller and controller.ListBtnList
  if type(columns) ~= "table" then return end
  -- Pages and button slots can be zero-based or sparse. Some slots
  -- contain controllers, others contain the widget directly.
  for _,side in ipairs({"Left","Right"}) do
    for _,list in pairs(columns[side] or {}) do
      if type(list) == "table" or type(list) == "userdata" then
        local panel = list.WidgetBP
        if panel and not (known and known[panel]) then
          if known then known[panel] = true end
          pending[#pending+1] = panel
        end
        for _,button in pairs(list.BtnList or {}) do
          local row = (type(button) == "table" or type(button) == "userdata") and button.WidgetBP or button
          if (type(row) == "userdata" or type(row) == "table") and not (known and known[row]) then
            menuRows[row] = true
            if known then known[row] = true end
            pending[#pending+1] = row
          end
        end
      end
    end
  end
end

-- Run before first paint, independent of the suspended background traversal.
local function paint(root,controller,known)
  if last == 0 then return end
  local pending, visited = {root}, {}
  if controller and controller.ListBtnList and not (known and known.started) then
    if known then known.started = true end
    for row in pairs(menuRows) do pending[#pending+1] = row end
  end
  queueColumns(pending,controller,known)
  while #pending > 0 do
    local ok, err = pcall(visit,table.remove(pending),pending,visited,true)
    if not ok then failed = err end
  end
  arrangeActions(false)
end
-- Standard lists pass Item,Widget, custom grids Index,Class,Widget,
-- and generated-entry delegates Widget or Index,Widget.
entryReady = function(...)
  if select("#",...) == 0 then return end
  local widget = select(-1,...)
  if type(widget)=="userdata" or type(widget)=="table" then paint(widget) end
end

-- Class readiness can precede the open animation. Only touch an actual
-- prepared/registered instance of the reported class, never its template.
local function preparePage(native,id,class)
  local root = native.GetUserWidget and native:GetUserWidget(id)
  if not valid(root) or not root:IsA(class) then
    local pending = native.WidgetPreparationOutUserWidgetByMarkID
    root = pending and pending.Find and pending:Find(id)
  end
  if valid(root) and root:IsA(class) then paint(root) end
end

local function classReady(...)
  if last == 0 or select("#",...) < 2 then return end
  local id,class = select(-2,...)
  local native = _SP.UIManager and _SP.UIManager.UIManager
  if not native or type(id) ~= "number" or not class then return end
  local ok,err = pcall(preparePage,native,id,class)
  if not ok then report("Preparing fonts",err) end
end

local function paintPage(page)
  local ui,id = page.owner,page.id
  local controller
  if ui.FindControllerByID then
    local ok,result = pcall(ui.FindControllerByID,ui,id)
    if ok then controller = result end
  end
  -- The native page can be ready before either its Lua controller or
  -- its columns. Bind the lists now, while they are still empty.
  local native = ui.UIManager
  local root = controller and controller.WidgetBP
  if not root and native and native.GetUserWidget then
    local ok,result = pcall(native.GetUserWidget,native,id)
    if ok then root = result end
  end
  if not valid(root) then root = nil end
  local columns = controller and controller.ListBtnList
  local tree = root and root.WidgetTree
  local panel = tree and tree.RootWidget
  if root and (page.root ~= root or page.panel ~= panel or (controller and not page.bound)) then
    page.root,page.panel = root,panel
    paint(root,controller,columns and page.rows)
  elseif columns then
    paint(nil,controller,page.rows)
  end
  page.bound = controller and (panel or columns)
  return root or columns
end

local function openPage(ui,id)
  local page = {owner=ui,id=id,rows={},timeout=1}
  openingMenu = page
  if paintPage(page) then return end
  if ui.GetMainWidget then
    local ready, root = pcall(ui.GetMainWidget,ui)
    if ready and root then paint(root) end
  end
  wait = 0
end

local function onOpen(sender,id)
  local ui = _SP.UIManager
  if not ui or last == 0 then return end
  local ok,err = pcall(openPage,ui,id or sender)
  if not ok then report("Page fonts",err) end
end

-- Cached UMG properties survive destruction of the underlying Slate
-- widget. A zero desired size means the prepared label has no usable
-- layout yet. Re-publish its line metrics when that layout first exists.
local function checkPrepared(w,entry)
  local width = w.ShrinkWrapWidth
  if entry.next and entry.age < entry.next and width == entry.width and not entry.empty and entry.height ~= 0 then return end
  local old = owned[w]
  if old and old.empty then return end
  local stage = (not entry.next or entry.age >= .5) and "settled" or "check"
  if old and (questPrompts[w] or old.base.advance or old.fitWidth) and w.GetDesiredSize and w.ForceLayoutPrepass then
    local desired = w:GetDesiredSize()
    local height = desired and desired.X > 0 and desired.Y or 0
    if height <= 0 then
      entry.height = 0
      return
    end
    if entry.height == 0 then stage = "constructed"
    elseif entry.height and math.abs(entry.height-height) > .5 then stage = "settled" end
    entry.height = height
  end
  entry.next,entry.width = math.min(.5,entry.age+.05),width
  apply(w,entry.rich,entry.plain,stage)
end

-- Don't tie page discovery to the 250 ms idle interval or the budget
-- for walking existing HUD widgets. Only look up the page on transition.
local function watchCaptions()
  -- The HUD can republish a prompt without generating a list event.
  -- Check the action labels and explicit breaks without a tree walk.
  for w in pairs(liveCaptions) do
    local old = owned[w]
    local panel = actionOwners[w]
    if not old or not (old.broken or panel) or not valid(w) then
      liveCaptions[w] = nil
    else
      local expected = old.empty and "" or old.broken or old.caption
      local saved = old.format
      local font = saved and localFontInfo(w,old.rich)
      if (expected and tostring(w:GetText()) ~= expected)
          or (old.promptBreak and not old.empty and (w.ShrinkWrapWidth ~= old.appliedWidth
              or (old.liveWrap and old.liveWrap > 0 and w.WrapTextAt == 0)))
          or (font and saved.size and saved.size ~= saved.appliedSize and font.Size == saved.size)
          or (font and saved.spacing and font.LetterSpacing == saved.spacing)
          or (old.richSize and (not w.bOverrideFontSize or w.OverrideFontSize ~= old.richSize)) then
        local plain = not old.rich and not w:IsA(UE.USPTextBlock.StaticClass())
        local ok,err = pcall(apply,w,old.rich,plain,true)
        if not ok then failed = err end
      elseif panel and old.shift then
        -- A HUD refresh can restore just the authored Y. Never chase
        -- animation offsets or force a layout pass for a translation.
        local transform = w.RenderTransform
        local pos = transform and transform.Translation
        if pos and pos.Y ~= old.shift.after then alignBaseline(w,old) end
      end
    end
  end
end

local function checkPendingLabels(dt)
  for w,entry in pairs(pendingLabels) do
    entry.age = entry.age+dt
    if not valid(w) then pendingLabels[w] = nil
    else
      local ok,err = pcall(checkPrepared,w,entry)
      if not ok then failed = err end
      -- Wait longer only for unloaded labels. Hidden templates may
      -- never receive a caption or geometry.
      if not ok or entry.age >= 5 or (entry.age >= .5 and not entry.empty and entry.height ~= 0) then
        pendingLabels[w] = nil
      end
    end
  end
  if not next(pendingLabels) then pendingLabels = nil end
end

local function watchPage(ui,dt)
  -- A pooled quest can be populated after the page event. Some SP
  -- rich text variants don't publish field notifications for SetText.
  for w,quest in pairs(questPrompts) do
    if not valid(w) or not valid(quest.row) then
      questPrompts[w] = nil
    elseif quest.caption ~= tostring(w:GetText()) then
      local ok,err = pcall(apply,w,true,false,true)
      if not ok then failed = err end
    end
  end
  watchCaptions()
  if pendingLabels then checkPendingLabels(dt) end
  local native = ui.UIManager
  if native and native.GetTopControllerID then
    local ok,id = pcall(native.GetTopControllerID,native)
    if ok and (native ~= topOwner or id ~= topId) then
      topOwner,topId = native,id
      if type(id)=="number" and id > 0 and not (openingMenu and openingMenu.owner==ui and openingMenu.id==id) then
        openPage(ui,id)
        return
      end
    end
  end
  local page = openingMenu
  if not page then return end
  if page.owner ~= ui then openingMenu = nil return end
  paintPage(page)
  -- The controller may exist several frames before its columns fill.
  -- During opening only visit newly registered rows.
  page.timeout = page.timeout-dt
  if page.timeout <= 0 then openingMenu = nil end
end

-- Use a new transient runtime font. Never modify a shared game family.
local function fromFile(path,generated)
  if not path or not path:lower():match("%.[to]tf$") then return end
  local font = UE.NewObject(UE.UFont, _SP.OwningGameInstance)
  if not valid(font) then return end
  font.FontCacheType = UE.EFontCacheType.Runtime
  local entry = UE.FTypefaceEntry()
  entry.Name = "Default"
  entry.Font.FontFilename = path
  entry.Font.LoadingPolicy = UE.EFontLoadingPolicy.LazyLoad
  -- The old hint instructions no longer refer to the new contours.
  -- Keep the face's own hinting on every unmodified file.
  if generated and UE.EFontHinting and UE.EFontHinting.AutoLight then
    entry.Font.Hinting = UE.EFontHinting.AutoLight
  end
  local faces = font.CompositeFont.DefaultTypeface.Fonts
  if faces:Length() > 0 then faces:Clear() end
  faces:Add(entry)
  if font.FontCacheType == UE.EFontCacheType.Runtime and faces:Length() == 1
      and tostring(faces:Get(1).Font.FontFilename) == path then return font end
end

local function profile()
  local nativeUI = _SP.UIManager and _SP.UIManager.UIManager
  local fm = nativeUI and nativeUI.FontManager
  if not fm then return end
  local code = tostring(fm:GetActiveLanguageCode()):upper():gsub("^C_", ""):match("^%a%a")
  if latin[code] then code = "EN" end
  return fm, folders[code] and code or nil, fm.GetFontVersion and tonumber(fm:GetFontVersion()),
      fm.IsMartianTextModeEnabled and fm:IsMartianTextModeEnabled()
end

local function collectRoots(top)
  local world = _SP.GetWorld()
  if not valid(world) then return end
  local roots = UE.TArray(UE.UUserWidget)
  UE.UWidgetBlueprintLibrary.GetAllWidgetsOfClass(world,roots,UE.UUserWidget.StaticClass(),top)
  for i=1,roots:Length() do stack[#stack+1] = roots:Get(i) end
end

-- Shipped face metrics in thousandths of an em. Index 0 is the baseline
-- below the line center, (ascent - descent)/2. Samples match MeasureFace:
-- x, H, 0, Cyrillic en, Han, Hangul, Thai ko kai and hiragana a.
local heights = {
  EN={{[0]=364,539,728,748,539},{[0]=355,409,658,784,406}},
  JA={{[0]=436,543,733,759,543,920,0,0,844},{[0]=376,490,752,783,490,928,0,0,885}},
  KO={{[0]=280,490,736,756,486,893,915,0,887},{[0]=359,519,733,784,0,0,933}},
  RU={{[0]=371,500,700,724,500},{[0]=319,386,625,784,386}},
  TH={{[0]=302,529,783,802,0,0,0,606},{[0]=325,480,647,784,0,0,0,544}},
  ZH={{[0]=380,550,736,763,550,925,887,0,844},{[0]=433,535,742,784,535,940,0,0,864}},
  [3]={[0]=250,700,700,721,700}, [4]={[0]=250,655,756,784,655}, [6]={[0]=398,638,684,685}
}
local scriptSample = {RU=4,ZH=5,KO=6,TH=7,JA=8}
local function matchFace(i,mode,file,baseline)
  local pack = heights[language] or heights.EN
  local original = pack[i] or heights[i == 5 and 6 or i]
  local target = pack[mode] or heights[mode]
  if mode == 5 and file and file ~= 0 then
    target = {[0]=baseline}
    for k=1,8 do target[k] = ((file >> (8*(k-1))) & 255)*5 end
  end
  if not target then return end
  local sample = scriptSample[language] or 2
  if i >= 3 then sample = i == 4 and 3 or 2 end
  local a,b
  if sample and (original[sample] or 0) > 0 and (target[sample] or 0) > 0 then
    a,b = original[sample],target[sample]
    -- Latin UI text mixes capitals and lowercase. Anchor full-height
    -- letters twice as strongly as x-height to limit overshoot on caps.
    -- Use one factor per pair, even for wrapped and all-caps captions.
    if sample == 2 and i <= 2 and (target[1] or 0) > 0 and target[1] < b then
      a,b = 2*a+original[1],2*b+target[1]
    end
  else
    for k=1,8 do
      if (original[k] or 0) > 0 and (target[k] or 0) > 0 then
        a,b = original[k],target[k]
        break
      end
    end
  end
  if not b then return end
  local ratio = math.max(2/3,math.min(1.5,a/b))
  local offset = target[0] > 0 and (original[0]-target[0]*ratio)/1000 or 0
  return {ratio=ratio,offset=math.max(-.125,math.min(.125,offset))}
end

local function decodeStyle(bits,i,match)
  if bits == 0 then return nil end
  local lines = (bits >> 24) & 255
  local thickness = (bits >> 17) & 127
  if (bits & (1 << 32)) ~= 0 then thickness = -thickness end
  local spec = {size=bits & 255,spacing=((bits >> 8) & 511)-100,
          thickness=thickness,bit=1 << (i-1),lineSpacing=lines == 0 and 100 or lines}
  if match then
    spec.matched = setmetatable({ratio=match.ratio,offset=match.offset,source=spec,
        size=(spec.size == 0 and 100 or spec.size)*match.ratio},{__index=spec})
  end
  return spec
end

-- A style edit does not invalidate the font manager, loaded files or
-- prepared pages. Preserve the fast path between explicit size values.
local lastFormats,lastPaths,lighterFiles
local function changeStyles(formats,paths)
  if not lastFormats then return false end
  for i=1,5 do
    if paths[i] ~= lastPaths[i] or (formats[i] or 0) >> 33 ~= (lastFormats[i] or 0) >> 33 then return false end
  end
  local edited,discover = false,false
  for i=1,5 do
    local before,after = lastFormats[i] or 0,formats[i] or 0
    if before ~= after then
      local theme = i == 5 and "Martian" or UE.ESPFontTheme[roles[i]]
      -- A category with neither a replacement nor previous edits has
      -- no tracked labels yet, even if other categories are active.
      if before == 0 and choices[theme] == 0 then discover = true end
      if (before >> 8) == (after >> 8) and (before & 255) ~= 0 and (after & 255) ~= 0 then
        local spec = styles[theme]
        spec.size = after & 255
        if spec.matched then spec.matched.size = spec.size*spec.matched.ratio end
      else
        styles[theme] = decodeStyle(after,i,styles[theme] and styles[theme].matched)
      end
      edited = true
    end
  end
  return edited,discover -- Refresh with unchanged settings still reloads files.
end

-- Look up a UFontFace only on a cache miss. The native side validates the
-- asset against the selected role and copies its data before we return.
local function residentWeight(i,code,source,version,fm)
  local pack = (code:byte(1)<<8) | code:byte(2)
  local ready = request(-7,i,pack,0,version,fm and handle(fm) or 0)
  if ready ~= nil then return ready end
  if fm and fm.IsResidentFontCachePreloading and fm:IsResidentFontCachePreloading() then return 0 end
  local name,path = gameAsset(code,source,"SPUIFace_")
  local ok,face = pcall(UE.LoadObject,path)
  if not ok or not valid(face) then
    face = nil
    local font = bundled(code,source)
    if not font then return end
    local entries = font.CompositeFont.DefaultTypeface.Fonts
    for j=1,entries:Length() do
      local asset = entries:Get(j).Font.FontFaceAsset
      if valid(asset) and tostring(asset:GetName()) == name then face = asset break end
    end
  end
  if valid(face) then return request(-7,i,pack,handle(face),version) end
end

local weightDelay,weightMisses,pendingWeights,failedWeights,usingWeights = nil,0,0,0,false
local function resolveWeights(selection,active,version,formats,paths,fm)
  weightDelay,pendingWeights,failedWeights = nil,0,0
  local missed,updated,needed = false,false,false
  for i=1,5 do
    local bits = formats[i] or 0
    local source = (selection >> (4*(i-1))) & 15
    if source == 0 then source = i == 5 and 6 or i end
    local localFace = (bits >> 33) & 3 ~= 0 and (source >= 3 or active == "EN")
    if selection ~= 0 and source ~= 5 and not localFace and (bits & (1<<32)) ~= 0 and (active or source >= 3) then
      needed = true
      local ok,path
      if layoutReady then ok,path = pcall(residentWeight,i,active or "EN",source,version,fm) end
      if ok and type(path) == "string" then
        if path ~= "" then
          -- 3 denotes a generated file from the active pack, including non-English faces.
          paths[i],formats[i] = path,bits | (3<<33)
        else
          failedWeights = failedWeights | (1 << (i-1))
        end
      elseif ok and path == 0 then
        weightDelay = .04
        pendingWeights = pendingWeights | (1 << (i-1))
        -- Keep a previously generated face visible during a slider drag.
        -- Never carry it into a different family or language.
        if active == language and ((selection ~ last) >> (4*(i-1))) & 15 == 0
            and lastFormats and ((lastFormats[i] or 0) >> 33) & 3 == 3 then
          paths[i],formats[i] = lastPaths[i],bits | (3<<33)
        end
      elseif waitingLayout or weightMisses < 6 then
        missed = true
        pendingWeights = pendingWeights | (1 << (i-1))
      end
      if lastPaths and lastPaths[i] ~= paths[i] then updated = true end
    end
  end
  if missed then
    weightDelay = weightDelay or .04*2^weightMisses
    if not waitingLayout then weightMisses = weightMisses+1 end
  end
  return updated,needed
end

local function syncListeners(changed)
  local ui = _SP.UIManager
  if opened and (last == 0 or opened.owner ~= ui) then
    pcall(opened.owner.UnRegisterListenOnWidgetOpened,opened.owner,opened.id)
    opened = nil
  end
  local preparing = last ~= 0 and ui and ui.UIManager
  for w,binding in pairs(views) do
    local live = valid(w)
    if last == 0 or binding.owner ~= _SP.DelegateEntry or binding.instance ~= _SP.OwningGameInstance
        or (binding.manager and w ~= preparing) or not live then
      if binding.id then pcall(binding.owner.UnRegisterCppDelegate,binding.owner,binding.id) end
      if live and valid(binding.instance) then
        for _,key in ipairs({"BP_OnEntryInitialized","BP_OnEntryGenerated","OnUserWidgetClassReady"}) do
          if binding[key] then
            local event = w[key]
            if event then pcall(event.Remove,event,binding.instance,binding[key]) end
          end
        end
      end
      views[w] = nil
    end
  end
  for w,binding in pairs(promptBindings) do
    local quest = questPrompts[w]
    if last == 0 or not valid(w) or not (valid(actionOwners[w]) or (quest and valid(quest.row))) then
      promptBindings[w] = nil
      if valid(w) then
        for _,listener in ipairs(binding) do
          pcall(w.K2_RemoveFieldValueChangedDelegate,w,listener.field,listener.handler)
        end
      end
    end
  end
  if last == 0 then
    arrangeActions(true)
    liveCaptions = setmetatable({}, {__mode="k"})
    questPrompts = setmetatable({}, {__mode="k"})
    menuRows = {}
    -- Only the lightweight selection check runs until the next enable.
    wait = math.huge
    return
  end
  if changed then
    for panel in pairs(actions) do
      if valid(panel) then
        actions[panel] = true
        paint(panel)
      else actions[panel] = nil end
    end
  end
  if preparing and not views[preparing] and preparing.OnUserWidgetClassReady then
    local ok,err = pcall(bindView,preparing,classReady)
    if not ok then report("Page listener",err) end
  end
  if not opened and ui and ui.RegisterListenOnWidgetOpened then
    local ok, id = pcall(ui.RegisterListenOnWidgetOpened,ui,listeners,onOpen)
    if ok and id then opened = {owner=ui,id=id}
    elseif not ok then report("Menu listener",id) end
  end
  return ui
end

local function discoverWidgets(ui,changed)
  -- On activation include existing pooled HUD and inventory entries that
  -- have already fired their initialization events. Never enumerate the
  -- entire world in the periodic pass when the main widget is available.
  seen, failed = {}, false
  local main
  if ui and ui.GetMainWidget then
    local ok, root = pcall(ui.GetMainWidget,ui)
    if ok then main = root else failed = root end
  end
  if changed or not valid(main) then
    local ok, err = pcall(collectRoots,not changed)
    if not ok then failed = err end
  end
  if valid(main) then stack[#stack+1] = main end
  -- Entries created through the list delegate may no longer be reachable
  -- through either column. Prioritize them in the same bounded traversal.
  local refreshMenu = changed or next(styles) ~= nil
  for row in pairs(menuRows) do
    if not valid(row) then menuRows[row] = nil
    elseif refreshMenu then stack[#stack+1] = row end
  end
  if refreshMenu and ui and ui.GetUserWidgetByAssetName then
    local ok, menu, _, id = pcall(ui.GetUserWidgetByAssetName,ui,"UMG_MainMenu_V2")
    if ok and valid(menu) then
      local found, controller = pcall(ui.FindControllerByID,ui,id)
      if changed then stack[#stack+1] = menu end
      if found then queueColumns(stack,controller) end
    end
  end
end

local function loadFaces(fm,formats,paths,measurements)
  local loaded = {}
  local originals = fm and fm.ActiveProfile and fm.ActiveProfile.CompositeFonts
  for i=1,5 do
    local theme = i == 5 and "Martian" or UE.ESPFontTheme[roles[i]]
    local mode = (last >> (4*(i-1))) & 15
    if mode == (i == 5 and 6 or i) or mode > 6 then mode = 0 end
    -- A thinned local copy of a game face is optional. Only the
    -- common packs are independent of the active language.
    local bits = formats[i] or 0
    local match
    if (bits & (1<<35)) ~= 0 and mode ~= 0 then match = matchFace(i,mode,measurements[i],(bits>>36)&1023) end
    local lighter = (bits >> 33) & 3
    if mode == 5 or lighter == 3 or (lighter > 0 and ((mode == 0 and i or mode) >= 3 or language == "EN")) then
      local file = paths[i] or ""
      if loaded[file] == nil then
        local ok,font = pcall(fromFile,file,lighter == 1 or lighter == 3)
        if not ok then report("Font file",font) end
        loaded[file] = ok and valid(font) and font or false
      end
      if loaded[file] then
        mode,fonts[theme] = 5,loaded[file]
        if lighter > 0 then lighterFiles = lighterFiles | (1 << (i-1)) end
      elseif mode == 5 then missing = true end
    end
    choices[theme] = mode
    styles[theme] = decodeStyle(bits,i,match)
    if mode == 3 or mode == 4 or mode == 6 or (i == 5 and (mode == 1 or mode == 2)) then
      -- Load the original pack even for reciprocal selections.
      local ok, font = pcall(bundled, language or "EN", mode)
      if ok and valid(font) then
        fonts[theme] = font
      else
        if mode == 6 or i == 5 then missing = true end
        report("Game font " .. (roles[mode] or "Martian"),ok and "font pack unavailable" or font)
      end
    end
    local runtime = mode == 5 and fonts[theme]
    if mode ~= 0 and mode ~= 5 then
      local source = fonts[theme]
      if not source and roles[mode] and originals and originals.Find then
        source = originals:Find(UE.ESPFontTheme[roles[mode]])
      end
      if source then
        if loaded[source] == nil then
          local ok,font = pcall(runtimeFont,source)
          if not ok then report("Runtime font",font) end
          loaded[source] = ok and font or false
        end
        runtime = loaded[source]
        if runtime then fonts[theme] = runtime end
      end
    end
    if runtime and UnLua and UnLua.Ref and UnLua.Unref and not runtimeFonts[runtime] then
      runtimeFonts[runtime] = UnLua.Ref(runtime)
    end
  end
  -- The game owns the language switch and its four profile slots
  -- while Martian mode is active. Only change the displayed face.
  if fm and not martianMode then
    local ok, err = pcall(bindProfile,fm)
    if not ok then
      report("Font binding",err)
      releaseProfile()
    end
  end
  if next(replacements) or fonts.Martian then
    local _,reason = pcall(measureLines)
    if reason then retryLines = {attempt=0,delay=0} end
  end
end

local function restoreProfile(switchingFaces,active,inMartian)
  -- Generated labels can outlive their list's panel membership. Keep
  -- them in the same bounded traversal when changing the active face.
  switching = switchingFaces and (switching or {}) or nil
  openingMenu,topOwner,topId = nil,nil,nil
  if not switching then pendingLabels = nil end
  releaseProfile()
  language, martianMode = active, inMartian
  for w,old in pairs(owned) do
    local binding = promptBindings[w]
    if binding then binding.busy = true end
    local ok,size = pcall(restore,w,old,switching ~= nil)
    if binding then binding.busy = false end
    if switching then
      switching[w] = ok and size or true
      if pendingLabels then pendingLabels[w] = nil end
    end
  end
  for _,ref in pairs(runtimeFonts) do pcall(UnLua.Unref,ref) end
  runtimeFonts = {}
  owned, stack, seen, fonts, missing = {}, {}, {}, {}, false
end

local function scan(dt,selection,version)
  -- A large widget tree spans many ticks. Copy paths and style data only
  -- when rebuilding the profile or retrying a pending weight.
  if revision ~= version then lastError = nil end
  local fm, active, stamp, inMartian
  if selection ~= 0 then
    local ok
    ok, fm, active, stamp, inMartian = pcall(profile)
    if not ok then report("Font manager",fm) fm = nil end
  end
  -- The five low nibbles select faces. The high bit only indicates
  -- whether any category has style settings.
  local rebind = ((selection ~ last) & 0xFFFFF) ~= 0 or active ~= language or fm ~= owner
      or stamp ~= profileVersion or inMartian ~= martianMode
  local changed = rebind or selection ~= last or revision ~= version
  local formats,paths,updated,needed,measurements
  local edited,discover = false,false
  if changed or (weightDelay and weightDelay <= 0) then
    local mode,normal,serif,art,numeric,martian,published,s1,s2,s3,s4,s5,h1,h2,h3,h4,h5 = request()
    -- A live edit can land between the fast check and the full read.
    if mode ~= selection or (mode ~= 0 and published ~= version) then wait = 0 return end
    if selection ~= 0 then measurements = {h1,h2,h3,h4,h5} end
    formats,paths = {s1,s2,s3,s4,s5},{normal,serif,art,numeric,martian}
    if changed then weightMisses = 0 end
    updated,needed = resolveWeights(selection,active,version,formats,paths,fm)
    changed = changed or updated
  end
  if changed then
    if not rebind and selection ~= 0 and last ~= 0 then edited,discover = changeStyles(formats,paths) end
    lastFormats,lastPaths = formats,paths
  end
  if edited then
    last,revision = selection,version
    -- Prioritize already visible and detached labels without restarting
    -- discovery or dropping queued entries during an unfinished scan.
    for w,old in pairs(owned) do
      if (old.spec and old.spec.source or old.spec) ~= styles[old.role] or (old.scale and old.scale.size ~= old.percent) then
        seen[w] = nil
        stack[#stack+1] = w
      end
    end
  elseif changed then
    restoreProfile(last ~= 0 and selection ~= 0 and owner == fm,active,inMartian)
    last, revision = selection, version
    choices, packs, styles, lineFactors, faceSets = {}, {}, {}, {}, {}
    retryLines,lighterFiles = nil,0
    if last ~= 0 then
      loadFaces(fm,formats,paths,measurements)
    end
    owner, profileVersion = fm, stamp
  end
  -- Restore lazy-loaded faces before releasing the files they reference.
  if needed ~= nil then
    if usingWeights and not needed then request(-7,0) end
    usingWeights = needed
  end
  if changed or waitingLayout then
    local needsLayout = last ~= 0
    local status = needsLayout and request(-6)
    if needsLayout and not status then report("Line spacing","Native layout setters unavailable") end
    -- 100% still needs the original face's line advance. Update every
    -- pending label as soon as the setters are available, even on a
    -- menu that won't generate another row until it reopens.
    if waitingLayout and status == 1 then
      for w,old in pairs(owned) do
        if old.pendingLines or old.pendingSnap or old.pendingWrap then
          seen[w] = nil
          stack[#stack+1] = w
        end
      end
    end
    waitingLayout,layoutReady = status == 0,status == 1
  end
  local ui = syncListeners(changed)
  if last == 0 then return end
  if ui then watchPage(ui,dt) end
  if #stack == 0 or discover then discoverWidgets(ui,changed) end
  if changed and not edited and switching then
    for w in pairs(switching) do stack[#stack+1] = w end
  end
  for i=1,changed and 512 or 128 do
    if #stack == 0 then break end
    local ok, err = pcall(visit,table.remove(stack),stack,seen)
    if not ok then failed = err end
  end
  if #stack > 0 then return end
  arrangeActions(false)
  switching = nil
  local count = 0
  -- Count only this pass. A widget's reported size is not a measurement
  -- of rendered glyphs. Reuse the readback instead of touching UMG again.
  local sampled, matched, lighter = 0, 0, lighterFiles
  for w,old in pairs(owned) do
    if seen[w] or valid(w) then
      count = count+1
      local saved = old.format
      if saved and saved.lighter then lighter = lighter | old.spec.bit end
      if seen[w] and old.richSize then
        sampled = sampled+1
        if old.observedSize == old.richSize then matched = matched+1 end
      elseif seen[w] and saved and saved.requestedSize then
        sampled = sampled+1
        if saved.observedSize and math.abs(saved.observedSize - saved.requestedSize) < 0.0001 then matched = matched+1 end
      end
    else owned[w] = nil end
  end
  seen, wait = {}, 0.25
  local native = 0
  for _ in pairs(replacements) do native = native + 1 end
  if failed and (count == 0 or not lastError) then report("Text widgets",failed) end
  request(missing and -2 or failed and count == 0 and -3 or count,native,sampled,matched,
      lighter | (pendingWeights<<5) | (failedWeights<<10))
end

local function tick(_,dt)
  dt = type(dt) == "number" and dt or 0.016
  if retryLines then
    retryLines.delay = retryLines.delay-dt
    if retryLines.delay <= 0 then
      local mode,version = request(-4)
      if mode == last and version == revision then
        local _,reason = pcall(measureLines,true)
        if not reason or retryLines.attempt >= 6 then
          if reason and not lastError then report("Line spacing",reason) end
          retryLines = nil
        else
          retryLines.delay = .025*2^retryLines.attempt
          retryLines.attempt = retryLines.attempt+1
        end
      else retryLines = nil end
    end
  end
  wait = wait - dt
  if weightDelay then
    weightDelay = weightDelay-dt
    if weightDelay <= 0 then wait = 0 end
  end
  if waitingLayout and wait > 0 and request(-6) ~= 0 then wait = 0 end
  local mode,version = request(-4)
  if wait > 0 then
    if mode == last and (mode == 0 or version == revision) then
      if mode ~= 0 and _SP.UIManager then
        local ok,err = pcall(watchPage,_SP.UIManager,dt)
        if not ok then report("Page fonts",err) end
      end
      return
    end
    wait = 0
  end
  local ok, err = pcall(scan,dt,mode,version)
  if not ok then
    wait = 1
    owner, revision = nil, nil
    report("Font update",err)
    request(-3)
  end
end
if not ticker:RegisterLuaCoreTick_FastTick(ticker,tick) then return 0 end
rawset(ticker,"__silverPalaceFonts",ticker.FastTickProxy)
return 1
