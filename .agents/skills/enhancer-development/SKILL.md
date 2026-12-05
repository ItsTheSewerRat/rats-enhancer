---
name: enhancer-development
description: "Build a new game enhancer or change a HUD, camera, display, input or settings feature in an existing Rat’s Enhancer module."
---

# Develop an enhancer

1. Select the game’s branch and read its manifest, CMake target, settings and lifecycle entry points. Identify the game build, renderer and exact user action that should change.
2. Start with the narrowest game or platform interface that owns that behavior. Use documented callbacks, reflection or exported metadata where available. Confirm that the object is the active gameplay or UI instance and revalidate it across transitions. Keep investigation captures local.
3. For an inline detour, use the addon’s private MinHook integration. Follow its existing ownership and teardown rules. For window messages or rendering events, use the platform’s callback API. An unavailable optional feature must leave the rest of the addon operational.
4. Save the original state before applying an override. Exercise enable, disable, changing scenes, object recreation and unloading. Check the existing default, stored settings and control labels for upgrades. Measure expensive work during the transition that triggers it, with the overlay closed.
5. For a new game, add its CMake target and `enhancer.json` under `enhancers/<slug>/`. Register it with `rats_add_enhancer`, implement the attach/detach callbacks and draw its settings inside the shared Frame and Navigation. The filename follows the slug. Use the shared About warning and translate it when the module supports localization. Record only the SDK directories it imports and the notices distributed with it. Generate embedded assets in the build tree. Link to the game from the root catalog.
6. Configure with `cmake --preset clang-x64 -DBUILD_TESTING=ON`, build with `cmake --build --preset clang-x64-release`, and run `ctest --preset clang-x64-release`. Report the actual build result, regression coverage, and any in-game check still outstanding. Remove temporary diagnostics once their evidence has been recorded.
