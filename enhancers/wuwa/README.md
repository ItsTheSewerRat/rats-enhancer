# WuWa Enhancer

Customize the HUD and camera, tune graphics and set frame rate limits in Wuthering Waves.

## Features

**HUD and shortcuts**

- Hide the UID, ping, minimap, quest log, menu buttons or individual combat and team indicators.
- Set transparency and auto-hide delays. Reveal elements on hover, quest updates, notifications, chat messages or combat.
- Assign keyboard or mouse shortcuts to individual actions or share one shortcut across several actions.
- Keep the mouse cursor free when the game loses focus.

**Overlay appearance**

- Open **UI → Overlay appearance** to change the header for all ReShade tabs or for one tab. Open a tab once to add it to the list.
- Automatic prefers 4.0 artwork as the game loads it. The theme works with any launcher and can also use local launcher or Steam artwork.

**Camera**

- Adjust field of view and zoom range. Set separate camera heights, angles and tilt for near and far zoom.
- Prevent automatic zoom, disable skill camera animations or keep characters visible at close range.
- Let the game take over the camera during combat or scripted scenes.

**Graphics and performance**

- Unlock the frame rate and set separate limits for normal play, frame generation and background use.
- Adjust character outline thickness or disable outlines entirely.
- In DX12, the addon supports native HDR UI compositing and shader precompilation.

**Live CVar editor**

- Read and edit Unreal Engine graphics CVars in real time. Link several CVars to one slider, toggle or dropdown.
- Choose one of five graphics configs under **CVars → AlteriaX presets**. Each includes its own streaming settings.
- Download updated presets manually or enable startup checks. Review and apply a preset to change your controls. Bundled presets work offline.
- Save your own presets and share setups through the clipboard.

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
