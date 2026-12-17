# Silver Palace Enhancer

Customize the HUD, switch to first person and adjust audio and graphics from the ReShade overlay.

## Features

**HUD and menus**

- Choose from all built-in windowed resolutions that fit your monitor in the game’s graphics settings.
- Hide the entire UI or individual elements like the UID, ping indicator and minimap.
- Control the UID separator, weather button, minimap layers and battle radar markers separately.
- Set transparency and auto-hide delays for groups or individual elements.
- Reveal hidden buttons by hovering over them or navigating to them with a keyboard or controller.
- Show the quest log on updates, menu buttons on notifications and combat HUD elements during fights.
- Include NPC speech bubbles, world icons, investigation markers and wall text in HDR UI composition.

**Camera**

- Switch to first person in exploration and combat. Adjust the horizontal field of view from 60 to 120 degrees.
- Adjust third-person field of view and zoom range. Set camera height, shoulder offset and view tilt separately for near and far zoom.
- Prevent sprint zoom or keep the game’s camera settings during combat.
- With RenoDX UE Extended in HDR, press Save in the photo preview to keep SDR and HDR PNGs and the original EXR together in the game’s Pictures album.
- Disable close-up fading for your character and NPCs while keeping camera collision enabled.

**Sound**

- Choose **Vanilla** or **Improved** as a starting point and save your own audio presets.
- Search the Wwise group tree and adjust volume for a group or an individual sound.
- Open **Edit filters** to adjust or reset low-pass and high-pass filters individually or in bulk.
- Edit shared EQ, dynamics, gain, reverb, flanger, pitch shift and meters. Override individual effects within a group.
- Search by event name or Wwise ID to adjust individual sound variations, music tracks or shared routes.
- Customize audio HDR and the effects of low health and focus mode. These settings require a restart.

**Live CVar editor**

- Read and edit Unreal Engine graphics CVars individually or in batches.
- Link multiple CVars to a single slider, toggle or dropdown.
- Save presets and share setups through the clipboard.

**Shortcuts**

- Assign keyboard or mouse shortcuts to individual UI elements, camera toggles, the audio mix and CVar overrides. You can also share a shortcut across actions.
- Bind controller button combinations to individual UI elements.

**Updates**

- Get notified in the overlay when a new Silver Palace Enhancer release is available, with links to the download and release notes.

## Installation

1. Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In that same `Win64` folder, rename the ReShade DLL from `dxgi.dll` to `d3d12.dll`.
3. Place `silverpalace-enhancer.addon64` beside `d3d12.dll` and start the game.

The addon saves its settings in `enhancer.ini` beside `ReShade.ini`.

## Changelog

**[1.0.3](releases/1.0.3.md)** adds third-person camera controls, custom audio presets, HDR support for world widgets and update notices. It also improves performance and fixes character dithering returning after camera resets.

[Previous releases](https://github.com/ItsTheSewerRat/rats-enhancer/releases?q=silverpalace)

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
