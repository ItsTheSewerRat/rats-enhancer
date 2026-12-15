# Silver Palace Enhancer

Customize the HUD, switch to first person and adjust combat audio and graphics from the ReShade overlay.

## Features

**HUD and menus**

- Hide the entire UI or individual elements like the UID, ping indicator and minimap.
- Control the UID separator, weather button, minimap layers and battle radar markers separately.
- Set transparency and auto-hide delays for groups or individual elements.
- Reveal hidden buttons by hovering over them or navigating to them with a keyboard or controller.
- Show the quest log on updates, menu buttons on notifications and combat HUD elements during fights.

**Camera**

- Switch to first person in exploration and combat. Adjust the horizontal field of view from 60 to 120 degrees.
- Disable close-up fading for your character and NPCs while keeping camera collision enabled.

**Sound**

- Enable **Improved Audio Mix** to remove combat low-pass filtering, adjust EQ and reduce compression on attacks, gunfire and impacts.

**Live CVar editor**

- Read and edit Unreal Engine graphics CVars individually or in batches.
- Link multiple CVars to a single slider, toggle or dropdown.
- Save presets and share setups through the clipboard.

**Shortcuts**

- Assign keyboard or mouse shortcuts to individual UI elements, camera toggles, Improved Audio Mix and CVar overrides. You can also share a shortcut across actions.
- Bind controller button combinations to individual UI elements.

## Installation

1. Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In that same `Win64` folder, rename the ReShade DLL from `dxgi.dll` to `d3d12.dll`.
3. Place `silverpalace-enhancer.addon64` beside `d3d12.dll` and start the game.

The addon saves its settings in `enhancer.ini` beside `ReShade.ini`.

## Changelog

**[1.0.2](releases/1.0.2.md)** adds first person, character fade control, Improved Audio Mix and separate map controls. It also improves HUD reveals and lets the UI and CVar editor initialize independently.

[Previous releases](https://github.com/ItsTheSewerRat/rats-enhancer/releases?q=silverpalace)

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
