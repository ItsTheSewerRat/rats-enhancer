# Silver Palace Enhancer

A standalone Windows x64 ReShade addon for the Silver Palace shipping client. Open **Silver Palace Enhancer → System & About** in the ReShade overlay to see the active graphics API, GPU, Windows GPU driver, backbuffer size and format, and the presentation color space reported by ReShade.

## Installation

1. Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In that same `Win64` folder, rename the ReShade DLL from `dxgi.dll` to `d3d12.dll`.
3. Place `silverpalace-enhancer.addon64` beside `d3d12.dll` and start the game.

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
