# Silver Palace Enhancer

A standalone Windows x64 ReShade addon for the Silver Palace shipping client. Open **Silver Palace Enhancer → System & About** in the ReShade overlay to see the active graphics API, GPU, Windows GPU driver, backbuffer size and format, and the presentation color space reported by ReShade.

The **UI** page provides Hide UI and a shared widget editor with group defaults and individual overrides, including UID, ping, quest entries, HUD elements and buttons. Controls support transparency, auto-hide, mouse hover, keyboard/controller focus, quest updates and notification reveals where applicable. Keyboard/mouse shortcuts and controller button combinations can toggle controls. Settings persist between launches; disabling overrides restores owned visibility and opacity while preserving newer game changes. The **CVars** page provides live Unreal Engine console-variable editing.

Gameplay menu buttons are individually identified from the game's configured icons, including recycled list entries. Quest reveals track the relevant main quest, point-of-interest or dungeon panel; eligible buttons reveal while their notification is visible. Passive visuals offer Hide and transparency. Input-only surfaces and invisible layout helpers are excluded from visual controls.

Welcome-screen hiding, restoration, hover and controller-focus reveal have been tested in game. Gameplay bindings are based on the packaged UI/Lua and configuration tables and still need gameplay verification. Widgets absent from the current screen are marked unavailable.

## Installation

1. Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In that same `Win64` folder, rename the ReShade DLL from `dxgi.dll` to `d3d12.dll`.
3. Place `silverpalace-enhancer.addon64` beside `d3d12.dll` and start the game.

The addon saves its settings in `enhancer.ini` beside `ReShade.ini`.

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
