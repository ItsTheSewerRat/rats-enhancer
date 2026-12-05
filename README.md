# Rat’s Enhancer

Game-specific HUD, camera, graphics and input controls by ItsTheSewerRat. Each game ships as its own Windows x64 ReShade add-on.

| Game | Download filename | Features and installation |
| --- | --- | --- |
| Arknights | `ArknightsEnhancer.addon64` | [Arknights](enhancers/arknights/) |
| Arknights: Endfield | `renodx-endfield-enhancer.addon64` | [Endfield](enhancers/endfield/) |
| Wuthering Waves | `renodx-wuwa-enhancer.addon64` | [WuWa](enhancers/wuwa/) |

Download your game’s addon from [GitHub Releases](https://github.com/ItsTheSewerRat/rats-enhancer/releases/latest). Install ReShade with full add-on support and place the file beside the game’s ReShade DLL. Existing addon filenames are preserved for upgrades.

## Branches

| Branch | Purpose |
| --- | --- |
| [main](https://github.com/ItsTheSewerRat/rats-enhancer/tree/main) | Released collection. Each passing push publishes a build to GitHub Releases. |
| [arknights](https://github.com/ItsTheSewerRat/rats-enhancer/tree/arknights) | Arknights development |
| [endfield](https://github.com/ItsTheSewerRat/rats-enhancer/tree/endfield) | Current Endfield development |
| [wuwa](https://github.com/ItsTheSewerRat/rats-enhancer/tree/wuwa) | Wuthering Waves development |
| [endfield-legacy](https://github.com/ItsTheSewerRat/rats-enhancer/tree/endfield-legacy) | Archived full Endfield Enhancer. Builds separately from the current edition. |

## Build

Use Windows x64, PowerShell 7, Visual Studio C++ Build Tools, clang-cl, CMake 3.24+, Ninja and a Windows SDK. Endfield uses the SDK’s FXC compiler. WuWa also requires a .NET SDK and Python 3; Endfield uses Python for shader embedding.

```powershell
git clone https://github.com/ItsTheSewerRat/rats-enhancer.git
cd rats-enhancer
./scripts/build.ps1 -Game wuwa
```

The script initializes the selected game’s pinned submodules. Its addon lands in `build/wuwa/Release/artifacts/`. Run `./scripts/build.ps1 -Test` to build the collection and run the registered tests. Release packaging uses the same artifacts and ships third-party licenses alongside the downloads.

## Add a game

Create `enhancers/<slug>/CMakeLists.txt` and `enhancer.json`. The manifest names the addon, its output filename, required submodule paths relative to `third_party/`, and notice paths relative to the repository root. Add the game’s installation notes and its row to the table above. The build, package script and main release job discover the module automatically.

Development takes place on the game’s branch. Promote a finished revision to `main` after testing its normal setup and upgrade path. The [maintainer skills](.agents/skills/) cover game integration and release verification.
