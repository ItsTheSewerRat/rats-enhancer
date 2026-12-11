# Rat’s Enhancer

Game-specific quality-of-life features and graphical improvements.

| Game | Addon | Features and installation |
| --- | --- | --- |
| Arknights | `arknights-enhancer.addon64` | [Arknights](enhancers/arknights/) |
| Arknights: Endfield | `endfield-enhancer.addon64` | [Endfield](enhancers/endfield/) |
| Silver Palace | `silverpalace-enhancer.addon64` | [Silver Palace](enhancers/silverpalace/) |
| Wuthering Waves | `wuwa-enhancer.addon64` | [WuWa](enhancers/wuwa/) |

Download your game’s addon from [GitHub Releases](https://github.com/ItsTheSewerRat/rats-enhancer/releases). Install ReShade with full add-on support and place the addon beside the game’s ReShade DLL. To update, replace the old addon file (for example, `enhancer.addon64`) with the new download. Your ReShade settings carry over.

> [!WARNING]
> **Using these addons can put your account at risk.** ReShade loads the addon into the game process. Depending on the feature, it can read or change live game state or intercept game functions. Anti-cheat software may detect this, and using the addon can result in a warning or ban.
>
> Players reported that Endfield’s anti-cheat (ACE) detected the **legacy full Endfield Enhancer** and that accounts received warnings or bans for using that build.

## Branches

| Branch | Purpose |
| --- | --- |
| [main](https://github.com/ItsTheSewerRat/rats-enhancer/tree/main) | Released enhancers |
| [arknights](https://github.com/ItsTheSewerRat/rats-enhancer/tree/arknights) | Arknights development |
| [endfield](https://github.com/ItsTheSewerRat/rats-enhancer/tree/endfield) | Endfield development |
| `silverpalace` | Silver Palace development |
| [wuwa](https://github.com/ItsTheSewerRat/rats-enhancer/tree/wuwa) | Wuthering Waves development |
| [endfield-legacy](https://github.com/ItsTheSewerRat/rats-enhancer/tree/endfield-legacy) | Archived full Endfield Enhancer. Players reported ACE detections, account warnings and bans. |

## Build

Open an x64 Visual Studio developer shell at the repository root. To build the collection, install clang-cl, CMake 3.24 or newer, Ninja, the Windows SDK, Python 3 and a .NET SDK.

```powershell
cmake --preset clang-x64
cmake --build --preset clang-x64-release
```

All release addons go to **`build/Release/`**. To configure only one game and its dependencies, add `-DRATS_GAME=arknights`, `-DRATS_GAME=endfield`, `-DRATS_GAME=silverpalace`, or `-DRATS_GAME=wuwa` to the first CMake command. CMake initializes the pinned dependencies under `external/`. From a regular PowerShell 7 session, `./scripts/build.ps1` opens the developer environment and invokes the same presets.

To run the regression tests, configure with `-DBUILD_TESTING=ON`, build, then run `ctest --preset clang-x64-release`.

## Versions and releases

Each enhancer owns a `major.minor.patch` version in its `enhancer.json`. Its overlay, Windows file properties and release tag use that version. A push to `main` builds the collection and publishes a release only for games whose version increased. For example, `wuwa-v1.3.5` contains the WuWa addon and its notices. Repository reorganizations keep the existing game version. Rebuilding the same version leaves the published download intact.

Write the release body in `enhancers/<slug>/releases/<major.minor.patch>.md` alongside the matching manifest change. Describe only the changes introduced in that version. Each older release keeps its own notes. Markdown, mentions, and contributor credits go into GitHub verbatim. Publishing requires a nonempty file. Editing a historical notes file on `main` updates that release's description if the tag already has a published release. A notes-only edit leaves the tag and assets intact.

## Shared System & About page

Register `rats::ui::BaseOverlay` for the standard overlay. The shared entry point registers the swapchain lifecycle callbacks. Silver Palace is the minimal example.

To add tabs, keep a `rats::ui::PageMenu` in the game and pass an array of `GamePage` callbacks. The menu supplies System & About, navigation and cross-page search.

```cpp
#include <rats/page_menu.hpp>

// DrawControls renders matching controls and returns whether it displayed any.
void DrawOverlay(reshade::api::effect_runtime* runtime) {
    static rats::ui::PageMenu menu;
    static constexpr std::array<rats::ui::GamePage, 1> pages = {{
        {{"Controls", 0x4EA8DE}, DrawControls},
    }};
    menu.Draw(runtime, pages);
}
```

For an existing menu with custom navigation or presets, use `rats::ui::Frame` and `rats::ui::Navigation` with a `rats::ui::Page[]` containing System & About and your game pages. Call `rats::ui::SystemPage(runtime, search, extensions)` on the system tab and during a search. Draw the other pages from the selected index. The return value tells the menu whether the base page displayed a search result.

`SystemExtensions` accepts additional runtime rows, component versions, credits, a section following the runtime tables, translations, and search keywords. Use `rats::ui::CopyableRow(label, value)` inside row callbacks to inherit column wrapping, alternating table colors, and click-to-copy behavior. The shared page supplies the enhancer and ReShade versions, ShortFuse credit, account-risk text, and community links.

## Add a game

Create `enhancers/<slug>/enhancer.json` with its name, version, description, dependencies and notices. Register its sources with `rats_add_enhancer(<slug> ...)`. The shared addon entry point, metadata, overlay and output naming are under `shared/` and `cmake/`. The game owns its feature callbacks and settings. See the [maintainer skills](.agents/skills/) for development and release checks.

Name commits `type(scope): summary` using the affected enhancer, folder, or cross-folder feature. Examples include `fix(cmake): correct the build preset` and `feat(ui): share the System & About page`. See the [commit scope guide](AGENTS.md).
