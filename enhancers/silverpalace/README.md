# Silver Palace Enhancer

Customize the HUD, switch to first person and adjust audio and graphics from the ReShade overlay.

## Features

**ReShade theme**

- Apply the Silver Palace theme to ReShade and other addons.
- Choose header artwork for all tabs or customize each tab separately.
- Preview artwork and controls in the asset browser or use them in another addon through the [theme API](../../docs/shared-ui.md#using-the-theme-from-another-reshade-addon).

**HUD and menus**

- Hide the entire UI or adjust individual elements like the UID, minimap and quest log.
- Set transparency and auto-hide delays per group or element.
- Reveal elements on hover, focus, quest updates, notifications or combat.

**Camera**

- Use first person indoors, outdoors, in combat and on horseback.
- Adjust field of view, zoom range, height, shoulder offset and view tilt.
- Unlock the vertical camera angle to look almost straight up or down.
- Disable sprint zoom and close-up fading for your character and NPCs.
- Adjust character outline strength or turn outlines off.

**Dialogue**

- Add up to 2 seconds between lines during autoplay.

**Display and HDR**

- Fix missing windowed resolution options on ultrawide monitors.
- Pause frame generation in game menus while keeping upscaling active (on by default).
- Include speech bubbles, world icons and wall text in HDR UI composition.
- Save a color-corrected SDR PNG, an HDR PNG and the original EXR in photo mode with RenoDX UE Extended and HDR enabled. SDR brightness follows the selected RenoDX preset.

**Sound**

- Use the native Wwise audio mixer to clear up muffled sounds and balance volume levels.
- Browse sounds by category and adjust volume, EQ, dynamics, effects and filters for groups or individual sounds.
- Customize audio HDR, low health and focus effects. Changes require a restart.
- Choose Vanilla or Improved, or save your own mix.

**Live CVar editor**

- Browse registered CVars missing from your menu and add them by category.
- Read and edit Unreal Engine graphics CVars individually or in batches.
- Link multiple CVars to a single slider, toggle or dropdown.
- Save presets and share setups through the clipboard.
- Load Nub's graphics preset.

## Installation

1. Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In that same `Win64` folder, rename the ReShade DLL from `dxgi.dll` to `d3d12.dll`.
3. Place `silverpalace-enhancer.addon64` beside `d3d12.dll` and start the game.

The addon saves its settings in `enhancer.ini` beside `ReShade.ini`.

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
