# Silver Palace Enhancer

Customize Silver Palace’s HUD and fine-tune graphics in real time from the ReShade overlay.

## Features

**HUD and menus**

- Hide the entire UI or individual elements like the UID, ping indicator and minimap.
- Set transparency and auto-hide delays for groups or individual elements.
- Reveal hidden buttons by hovering over them or navigating to them with a keyboard or controller.
- Show the quest log on updates and reveal menu buttons with new notifications.

**Live CVar editor**

- Read and edit Unreal Engine graphics CVars individually or in batches.
- Link multiple CVars to a single slider, toggle or dropdown.
- Save presets and share setups through the clipboard.

**Shortcuts**

- Assign keyboard or mouse shortcuts to individual UI elements and CVar overrides. You can also share a shortcut across actions.
- Bind controller button combinations to individual UI elements.

## Installation

1. Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In that same `Win64` folder, rename the ReShade DLL from `dxgi.dll` to `d3d12.dll`.
3. Place `silverpalace-enhancer.addon64` beside `d3d12.dll` and start the game.

The addon saves its settings in `enhancer.ini` beside `ReShade.ini`.

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
