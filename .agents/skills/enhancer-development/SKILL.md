---
name: enhancer-development
description: Implement a game-specific enhancer feature once its owner is understood, or scaffold a new game module. Covers choosing the integration point, game-thread handoff, reversible state, and feature-level validation.
---

# Develop an enhancer

Rat’s Enhancer does not bypass anti-cheat. Design features to work with the game’s protections enabled. A feature that requires disabling or evading those protections is unsupported. Using the addon can still carry account risk.

Read the game's manifest, CMake target, lifecycle entry points and local instructions. For an unknown owner or a changed game implementation, use [game investigation](../enhancer-investigation/SKILL.md) first. Carry the confirmed owner, update thread, value domain and lifetime into the design.

## Choose where the change belongs

| Game behavior | Preferred integration when available |
| --- | --- |
| The engine exposes a writable setting and its consumer honors it | Use the registered, typed interface. Preserve the previous value and any source priority. |
| A gameplay instance owns the behavior | Resolve the named field, method or event from the game's metadata. Bind to the active instance and invalidate it on replacement. |
| Input or window focus selects the behavior | Use the game's input events or the appropriate Windows message lifecycle. Check focus changes and restoration. |
| The behavior belongs to a graphics pass | Use the supported renderer callback at the stage that owns the data. Validate the pass, device and resource lifetime across resize. |
| The verified game method must be intercepted | Use the addon's private MinHook integration for inline detours. Check the target against the supported implementation and preserve ordinary calls through the original path. |

A shared frontend can present the same controls for several games. Put a game's resolver, update callback and ownership policy in its own module. Reuse shared logic when its callers have the same guarantees.

## Implement a reversible feature

1. **Separate requested and applied state.** The menu saves user intent. Publish a small request or dirty flag for the owning thread to consume. A render callback can own renderer state; a gameplay object may require the game thread. Keep discovery and expensive UI drawing outside locks needed by either callback.
2. **Handle ownership changes.** Capture the original state when taking ownership, along with an identity that survives the relevant comparison. On object replacement discard the stale binding and resolve the new owner. Before restoring, compare live state with the last successful application. Preserve a newer change from the game. If readback or rollback fails, report that state accurately.
3. **Keep partial setup inert.** Resolve dependent interfaces before enabling their combined behavior. Track what the addon acquired so setup failure can release it. On disable or unload, stop admitting new work, finish or invalidate queued requests, restore owned state on its valid thread, and release owned callbacks/resources according to their lifecycle. Repeated enable/disable should be safe.
4. **Budget the transition.** Cache stable metadata separately from transient instances. Retry discovery on a relevant lifecycle event or at a bounded interval. A render, visibility or input callback can run thousands of times per second. Keep its common path small and avoid walking a whole hierarchy to answer a per-widget question.
5. **Test what can fail.** Exercise the normal entry point with the setting off, on, then off again. Test scene or device recreation where the owner changes. A fixture is useful for parsing, range math, ownership loss or rollback. A gameplay comparison establishes whether the active consumer changed. For a build-specific dependency, check that an unsupported build leaves the optional feature inactive.

## Integrate and verify

For a new module, add `enhancer.json` and the CMake target under `enhancers/<slug>/`. Use `rats_add_enhancer`, the shared Frame and Navigation, System & About, and the repository's existing settings and localization conventions. Generate embedded assets in the build tree. Record imported SDKs and distributed licenses, and add the game to the root catalog.

Build the affected target with the repository's presets. For example, after configuring `clang-x64`, run `cmake --build --preset clang-x64-release --target silverpalace` for Silver Palace. Build and run the relevant registered tests when enabled. When installing, verify that the built and deployed artifact match and identify which launch loaded the change. For release packaging follow [enhancer release](../enhancer-release/SKILL.md).

If the addon loads and the symptom persists, follow [runtime diagnosis](../enhancer-runtime-diagnosis/SKILL.md) before extending the binding or adding another workaround.
