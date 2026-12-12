# Arknights Enhancer

Control operator deployment, story playback, window size and audio in the Arknights PC client.

## Features

**Deployment and shortcuts**

- Press `W`, `A`, `S` or `D` after placing an operator to choose which way they face.
- Assign primary and alternate keys to each action. Search by action name or bound key.

**Story and recruitment**

- Press `Tab` to skip a story scene or gacha animation, or to confirm **Yes**.
- Press `Space` to hide or show the story UI, `Enter` to continue and `H` to open the dialogue history.
- Toggle Auto with `P` and change its speed with `O`.

**Window and audio**

- Toggle fullscreen with `F12`. Drag any edge or corner to resize the window while keeping its aspect ratio.
- Mute the game from the title bar or adjust the volume with the slider or mouse wheel.

## Installation

1. Install [ReShade](https://reshade.me/#download) 6.7.3 or later with full add-on support for the official PC client, usually at `C:\YostarGames\Arknights_EN\Arknights.exe`.
2. Select **DirectX 10/11/12** and keep the default ReShade filename, `dxgi.dll`.
3. Place `arknights-enhancer.addon64` beside `Arknights.exe` and `dxgi.dll`, then start the game.

The addon saves key bindings under `[ArknightsEnhancer.Shortcuts]` in `ReShade.ini`.

## Build

Run `./scripts/build.ps1 -Game arknights -Test` from the repository root. The release binary is written to `build/Release/arknights-enhancer.addon64`.

**Credits and licenses**

Created by **ItsTheSewerRat**. The deployment controls are based on [ACK72/THRM-EX](https://github.com/ACK72/THRM-EX).

[MIT License](LICENSE) · [ReShade](notices/ReShade-LICENSE.md) · [Dear ImGui](notices/Dear-ImGui-LICENSE.txt)
