# Silver Palace Enhancer

Customize Silver Palace’s HUD, camera, dialogue, sound and graphics from the ReShade overlay.

## Installation

1. Install ReShade with **full add-on support** for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In the same `Win64` folder, rename ReShade’s `dxgi.dll` to `d3d12.dll`.
3. Download `silverpalace-enhancer.addon64` from [GitHub Releases](https://github.com/ItsTheSewerRat/rats-enhancer/releases) and place it beside `d3d12.dll`.
4. Start the game and open **Silver Palace Enhancer** in ReShade.

Settings are saved in `enhancer.ini` beside `ReShade.ini`.

## Features

- **HUD and menus** · Hide or fade individual HUD elements, change game fonts and navigate menus with the D-pad.
- **Appearance** · Customize banners and backgrounds per Enhancer menu and ReShade tab. The theme caches banner artwork from Epic locally.
- **Camera** · Switch between first and third person automatically as you move or enter combat. Adjust FOV, zoom, framing and character outlines.
- **Dialogue** · Adjust autoplay timing or let spoken lines advance while you choose replies manually.
- **Sound** · Mix individual sounds, adjust filters and set speaker levels.
- **Display and HDR** · Enter custom windowed resolutions in the game’s Graphics settings. Enable Windows HDR before using **CVars → Presets → Apply HDR preset**.
- **CVars** · Read and edit Unreal Engine graphics CVars individually or in batches. Link controls, toggle categories or remove multiple CVars with **Delete mode**.

If camera or dialogue controls are waiting for a connection, open the game’s Graphics settings once after entering the world.

## CVar presets

Open **CVars → Presets** to use **Nub's Preset**, **Natsu's Preset** or your own. For [AlteriaX](https://github.com/AlteriaX/SP-Configs), select **Check and update**, then choose a **Graphics tier**. Updates keep your edits.

- **Append** puts the new preset first. **Replace other presets** replaces the active list, including disabled presets, and keeps your saved library.
- For shared CVars, **Skip** keeps the current preset in control. **Replace** gives control to the new preset. Reordering preserves that choice.
- Under **Active presets**, switch a preset off to keep its place or select **Remove** to drop it from the list.
- **Save personal preset** lets you combine your own CVars with individual controls or entire presets.

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root.

[Theme API for other ReShade addons](../../docs/shared-ui.md#using-the-theme-from-another-reshade-addon)
