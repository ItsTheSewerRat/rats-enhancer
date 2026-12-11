# Silver Palace Enhancer

A standalone Windows x64 ReShade addon for the Silver Palace shipping client. Open **Silver Palace Enhancer → System & About** in the ReShade overlay to see the active graphics API, GPU, Windows GPU driver, backbuffer size and format, and the presentation color space reported by ReShade.

## Installation

Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe` using the DirectX 10/11/12 option. Place `silverpalace-enhancer.addon64` beside the ReShade DLL and start the game normally. The addon requires only ReShade.

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
