# Enhancer development

## Build and test

Install clang-cl, CMake 3.24 or newer, Ninja, the Windows SDK, Python 3 and a .NET SDK. From the repository root in an x64 Visual Studio developer shell, run:

```powershell
cmake --preset clang-x64
cmake --build --preset clang-x64-release
```

Release addons go to `build/Release/`. To build one game, add `-DRATS_GAME=<slug>` to the configure command. Supported slugs are `arknights`, `endfield`, `silverpalace` and `wuwa`. CMake initializes pinned dependencies under `external/`.

From PowerShell 7, [build.ps1](../scripts/build.ps1) sets up the developer shell and runs the same presets. To run regression tests, configure with `-DBUILD_TESTING=ON`, build, then run `ctest --preset clang-x64-release`.

## Add a game

Develop on the game’s branch. Create `enhancers/<slug>/enhancer.json` with the addon name, version, description, dependencies and notices. Register its sources with `rats_add_enhancer(<slug> ...)`. Keep game features and settings in the enhancer directory. The [shared UI](shared-ui.md), [addon entry point](../shared/) and [CMake helpers](../cmake/) provide the common overlay, metadata and output naming.

Use `type(scope): summary` for commits. Choose the enhancer, folder or feature the change affects. See the [commit scope guide](../AGENTS.md) and [maintainer workflows](../.agents/skills/).

## Settings

Include `<rats/config.hpp>` in a C++20 addon and use `rats::config::Get(section, key, value)` and `rats::config::Set(section, key, value)` for enhancer settings. They use ReShade by default.

To opt into `enhancer.ini` beside `ReShade.ini`, call `rats::config::UseEnhancerIni(sections)` in `attach` before reading settings and `rats::config::Shutdown()` in `detach`. Pass an array of owned section names and, if needed, a legacy section prefix as the second argument. Existing values in `enhancer.ini` take precedence. Migration removes imported keys through ReShade only after a successful save. Keep host and third-party settings on their own APIs.

## Publish a release

1. Bump the game’s `major.minor.patch` version in `enhancers/<slug>/enhancer.json` when shipping addon changes. The overlay, Windows file properties and release tag use that version. Repository-only changes keep the existing version.
2. Write the patch notes for that version in `enhancers/<slug>/releases/<major.minor.patch>.md`. The file must contain release notes. GitHub uses its Markdown as the release body, including mentions and credits.
3. Push the release changes to [main](https://github.com/ItsTheSewerRat/rats-enhancer/tree/main). The workflow publishes each addon whose version increased, together with its notices.

To correct an existing release description, edit that version’s notes on `main`. A notes-only update preserves the tag and downloadable assets.
