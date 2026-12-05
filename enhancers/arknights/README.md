# ArknightsEnhancer

A 64-bit ReShade add-on with quality-of-life features for the official Arknights PC client.

## Features

- Set an operator's deployment direction with **W/A/S/D** after placing them.
- Trigger story Skip, gacha Skip, and story confirmation Yes with **Tab** by default. Each action has its own configurable binding.
- Control story playback with **Space** for hide/show, **P** for Auto on/off, **O** for Auto speed, **Enter** to continue, and **H** for history by default.
- Toggle between windowed and fullscreen with **F12**.
- Resize the window from any edge or corner while preserving its aspect ratio. The minimum client height is 480 px.
- Control Arknights audio from the title bar with a mute button, volume slider, or mouse wheel.
- Configure a primary and alternate key for every shortcut from the **ArknightsEnhancer** ReShade window. Left-click a key field and press a key to bind it, or right-click the field to unbind it.

The add-on uses Windows, ReShade, and the game's existing Unity UI handlers.

## Account risk

Arknights Enhancer is an unofficial addon. The window and audio controls use Windows APIs; in-game shortcuts call the client’s Unity UI handlers. Use it at your own discretion.

## Requirements

- Windows x64
- Official Arknights PC client
- ReShade 6.7.3 or later with full add-on support

## Build

Run `./scripts/build.ps1 -Game arknights` from the repository root. The addon is written to `build/arknights/Release/artifacts/ArknightsEnhancer.addon64`.

## Install

1. Download ReShade 6.7.3 or later with full add-on support from [reshade.me](https://reshade.me/#download) and run the ReShade installer.
2. Select the Arknights executable. For the default installation, it is usually:
   ```text
   C:\YostarGames\Arknights_EN\Arknights.exe
   ```
3. Select the rendering API used by the client: **DirectX 10/11/12**.
4. Finish the installation. ReShade places its proxy DLL beside the selected game executable.
5. Copy `ArknightsEnhancer.addon64` into the same directory, beside both the game executable and the ReShade proxy DLL.

The default installation should contain the files:
```text
C:\YostarGames\Arknights_EN\Arknights.exe
C:\YostarGames\Arknights_EN\dxgi.dll
C:\YostarGames\Arknights_EN\ArknightsEnhancer.addon64
```
## Credits and license

Created by **ItsTheSewerRat**. The WASD interaction is based on [ACK72/THRM-EX](https://github.com/ACK72/THRM-EX).

Released under the [MIT License](LICENSE).

See [ReShade's license](notices/ReShade-LICENSE.md) and
[Dear ImGui's license](notices/Dear-ImGui-LICENSE.txt) for the shared SDK headers.
