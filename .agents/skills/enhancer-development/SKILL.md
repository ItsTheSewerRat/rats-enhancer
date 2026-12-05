---
name: enhancer-development
description: "Build a new game enhancer or change a HUD, camera, display, input or settings feature in an existing Rat’s Enhancer module."
---

# Develop an enhancer

1. Select the game’s branch and read its manifest, CMake target, settings and lifecycle entry points. Identify the game build, renderer and exact user action that should change.
2. Start with the narrowest game or platform interface that owns that behavior. Use documented callbacks, reflection or exported metadata where available. Confirm that the object is the active gameplay or UI instance and revalidate it across transitions. Keep investigation captures local.
3. For an inline detour, use the addon’s private MinHook integration. Follow its existing ownership and teardown rules. For window messages or rendering events, use the platform’s callback API. An unavailable optional feature must leave the rest of the addon operational.
4. Save the original state before applying an override. Exercise enable, disable, changing scenes, object recreation and unloading. Check the existing default, stored settings and control labels for upgrades. Measure expensive work during the transition that triggers it, with the overlay closed.
5. For a new game, add its CMake target and `enhancer.json` under `enhancers/<slug>/`. Match its declared artifact exactly. Record only the SDK directories it imports and the notices distributed with it. Generate embedded assets in the build tree. Link to the game from the root catalog.
6. Run `./scripts/build.ps1 -Game <slug> -Test`. Report the actual build result, regression coverage, and any in-game check still outstanding. Remove temporary diagnostics once their evidence has been recorded.
