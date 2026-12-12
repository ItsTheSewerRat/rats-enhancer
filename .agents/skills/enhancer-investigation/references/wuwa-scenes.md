# Worked examples from WuWa

## HUD: an element flashes when dialogue starts

Global Hide UI succeeding tells you the screen root can be hidden. It says little about an individual controller prompt. In WuWa, a story prompt can appear as an animated child after the view is created. Hiding yesterday's instance or polling after the first visible frame leaves an opening flash.

Trace the story view that owns the prompt and the child it creates. At activation, match the live identity and ancestry against the individual control, carry over its current reveal decision, and track replacements. Preserve the game's requested visibility or alpha so disabling the override can restore it. Test entering and exiting dialogue without advancing, then advancing a choice. Check that hiding one prompt leaves the text, choices and input responsive. [Story target registration](../../../../enhancers/wuwa/hud/story_admission.inl) · [Visibility handling](../../../../enhancers/wuwa/hud/visibility_hook.hpp)

WuWa's timing captures showed why scanning earlier on every layout change was a poor fix. One dialogue capture spent 319 ms across 22 hierarchy captures in ten seconds. A later capture with direct story ownership recorded zero hierarchy captures, and the tester reported the entry hitch was gone. These were CPU-side elapsed measurements, including waits. Reproduce the transition and inspect peak time and call count as well as the average.

## Camera: ordinary combat and scripted takeovers

Define the behavior with two sequences. In ordinary combat, custom tilt and zoom should persist through manual input and collision. When an ultimate or boss actually takes control, the scripted camera should finish and normal settings should resume. Combat status by itself cannot distinguish the two.

For each sequence, follow the active view owner and relevant modifier through entry, update and exit. Distinguish orbit angle (camera position around the subject), tilt (view rotation), zoom distance and FOV. A similar screenshot can result from changing any of them. Compare the final view after collision and check manual control again after returning from the script. In a new game, find which native or managed layer actually writes that final state. [WuWa motion controls](../../../../enhancers/wuwa/camera/motion_runtime.inl) · [Managed bridge](../../../../enhancers/wuwa/camera/bridge/CameraBridge.cs)

## Rendering: test pass membership and downstream resolution

Use the RenoDX resource-tracing approach: start at the visible output, identify the input that contributed the affected pixels, and follow it back to its producer. Record the dimensions, viewport and format at the stage in question. On resize or dynamic resolution, compare to the internal scene dimensions for that frame.

In WuWa's native HDR work, the HUD looked correct and the compositor reported active. A temporary compositor-isolation test still left buttons visible in the Escape menu. That exposed a second menu path. Verify representative HUD, menu and world-space elements independently before claiming full coverage. [WuWa HDR routing](../../../../enhancers/wuwa/graphics/native_hdr.hpp)

In the experimental cloud work the raw color and depth could be allocated at a larger size while reconstruction still used a half-resolution input to the final blend. Distinguish a requested size, an allocated target, a draw that used it, and an improvement visible in the affected scene. Only the last comparison establishes that this particular pass caused the reported artifact.
