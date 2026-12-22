# WuWa Enhancer

Customize the HUD, camera and graphics in Wuthering Waves from the ReShade overlay.

## Features

**ReShade theme**

- Apply the WuWa theme to ReShade and other addons.
- Choose header artwork for all tabs or customize each tab separately.
- Preview artwork and controls in the asset browser or use them through the [theme API](../../docs/shared-ui.md#using-the-theme-from-another-reshade-addon).

**HUD and shortcuts**

- Hide the entire UI or individual elements like the UID, minimap, quest log and skills.
- Set transparency and auto-hide delays per group or element.
- Reveal elements on hover, quest updates, notifications, chat messages or combat.
- Hide the playtime reminder, walk/run notification and video skip button.
- Assign the same hotkey to multiple actions, HUD groups or individual elements.
- Keep the mouse cursor free when the game loses focus.

**Camera**

- Enable camera controls separately for each preset.
- Adjust field of view, zoom range, height, angle and tilt.
- Prevent automatic zoom, skip skill camera animations or use the game camera in combat.
- Disable close-up fading separately for your character and NPCs.
- Adjust character outline strength or turn outlines off.

**Display and HDR**

- In the game’s Graphics settings, select **Windowed** for more ultrawide resolutions or enter a custom size such as `1600x900`.
- Enable HDR in Windows, then apply **CVars → Presets → Native HDR**. Choose **Restore game values** to undo it.
- Include LGUI elements in HDR UI composition and precompile HDR shaders at startup.

**Performance**

- Set separate FPS limits for normal play, frame generation and background use.
- Measure addon CPU timings under **System & About → Performance**.

**Live CVar editor**

- Browse registered CVars and add them to your menu by category.
- Edit CVars individually or in batches. Link multiple CVars to one slider, toggle or dropdown.
- Reapply enabled overrides when the game resets them.
- Save presets and share setups through the clipboard.
- Choose one of five [AlteriaX graphics presets](https://github.com/AlteriaX/WuWa-Configs).
- Update presets manually or automatically at startup.

## Installation

1. Install [ReShade](https://reshade.me/#download) with full add-on support for `Wuthering Waves Game/Client/Binaries/Win64/Client-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. Check the ReShade filename in the same `Win64` folder.
   - On **Steam**, keep the default `dxgi.dll`.
   - With the **official launcher**, rename ReShade’s `dxgi.dll` to `d3d12.dll` if ReShade does not load in DX12.
3. Place `wuwa-enhancer.addon64` beside `Client-Win64-Shipping.exe` and start the game.

The addon saves its settings and three profiles in `enhancer.ini` beside `ReShade.ini`.

## Build

Run `./scripts/build.ps1 -Game wuwa -Test` from the repository root. The release binary is written to `build/Release/wuwa-enhancer.addon64`.

**Credits**

Chinese translation by **Alfred (pennyone4444)**. Graphics presets are based on [AlteriaX/WuWa-Configs](https://github.com/AlteriaX/WuWa-Configs). CVar action icons use ReShade’s Fork Awesome font.
