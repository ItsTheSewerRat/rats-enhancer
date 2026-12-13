# Endfield Enhancer

Customize the HUD, adjust rendering quality and choose which shared facilities appear in Arknights: Endfield.

## Features

**HUD and shortcuts**

- Hide the entire UI or adjust individual elements such as the UID, ping, latency bar, minimap and quest log.
- Set transparency and auto-hide delays for groups or individual elements.
- Reveal supported elements on hover, quest updates, notifications or combat. Hide them in AIC Mode or on Dijiang.
- Bind shortcuts to HUD elements and feature toggles. HUD shortcuts temporarily override your saved visibility rules.

**Graphics**

- **FPS Unlock** lifts the frame cap and disables Unity VSync. When RenoDX Endfield is registered, use its FPS controls instead.

- Render ambient occlusion (GTAO), screen-space reflections (SSR) and depth of field at full resolution.
- Correct full-resolution reflection blur with **Improved SSR Override**. This requires **Improved SSR** in the RenoDX Endfield addon.
- Force the highest geometry detail level or disable character fading when the camera gets close.

**Shared facilities**

- Hide other players’ travel poles, battle facilities, signs and stashes independently.

## Installation

1. Install [ReShade](https://reshade.me/#download) with full add-on support for `Endfield.exe`.
2. Select **Vulkan** in the ReShade installer whether you play in **Vulkan** or **DX11**.
3. Place `endfield-enhancer.addon64` beside `Endfield.exe` and start the game. Keep only one edition of the enhancer installed.

The addon saves its settings in `ReShade.ini` and keeps existing Enhancer Mini settings and shortcuts.

## Build

Run `./scripts/build.ps1 -Game endfield -Test` from the repository root. The release binary is written to `build/Release/endfield-enhancer.addon64`.

[Feature details and compatibility](src/games/endfield-enhancer/README.md) · [Third-party licenses](licenses/)
