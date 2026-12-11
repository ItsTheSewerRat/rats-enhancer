# Enhancer development

## Build and test

Install clang-cl, CMake 3.24 or newer, Ninja, the Windows SDK, Python 3 and a .NET SDK. From the repository root in an x64 Visual Studio developer shell, run:

```powershell
cmake --preset clang-x64
cmake --build --preset clang-x64-release
```

Release addons go to `build/Release/`. To build one game, add `-DRATS_GAME=<slug>` to the configure command. On `main`, supported slugs are `arknights`, `endfield` and `wuwa`. Build `silverpalace` on its development branch. CMake initializes pinned dependencies under `external/`.

From PowerShell 7, [build.ps1](../scripts/build.ps1) sets up the developer shell and runs the same presets. To run regression tests, configure with `-DBUILD_TESTING=ON`, build, then run `ctest --preset clang-x64-release`.

## Add a game

Develop on the gameâ€™s branch. Create `enhancers/<slug>/enhancer.json` with the addon name, version, description, dependencies and notices. Register its sources with `rats_add_enhancer(<slug> ...)`. Keep game features and settings in the enhancer directory. The [shared UI](shared-ui.md), [addon entry point](../shared/) and [CMake helpers](../cmake/) provide the common overlay, metadata and output naming.

Use `type(scope): summary` for commits. Choose the enhancer, folder or feature the change affects. See the [scope checker](../scripts/check_commit_subjects.py) and [maintainer workflows](../.agents/skills/).

## Publish a release

Bump the game version in `enhancers/<slug>/enhancer.json` when shipping addon changes. A push to `main` publishes each addon whose version increased, together with its notices. The overlay, Windows file properties and release tag use that version.

The [release guide on the Silver Palace branch](https://github.com/ItsTheSewerRat/rats-enhancer/tree/silverpalace/docs/development.md#publish-a-release) covers the per-version Markdown patch notes workflow in development there.
