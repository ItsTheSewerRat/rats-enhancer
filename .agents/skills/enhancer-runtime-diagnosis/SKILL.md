---
name: enhancer-runtime-diagnosis
description: Diagnose a built enhancer that loads but has no effect, loses bindings after a transition, flashes, hitches or restores the wrong state. Use when an existing feature behaves differently across sessions, machines or input modes.
---

# Diagnose an enhancer in game

Keep anti-cheat enabled during testing. If it explicitly blocks the addon, record the message and stop that test. A failed binding alone is insufficient evidence to attribute the failure to anti-cheat.

Start with the exact failing action and the last known working configuration. Match the launch to the addon using the game path, current ReShade log and installed artifact. Record the API, profile or input mode when relevant. An open overlay establishes that the frontend loaded; a working feature needs its own evidence.

Follow one request through the addon. Compare the same action once disabled and once enabled. Look for the first step that produces a different result than expected.

| Last confirmed step | Next check |
| --- | --- |
| Profile saved | Did this launch load that profile and publish this feature's request? |
| Binding resolved | Did the active instance receive the relevant event in this scene? Recheck ownership after character, device or world changes. |
| Callback ran | Was it the expected thread, object and mode? Check a known positive event and an unrelated object. |
| Write accepted | Read back through the game's interface. Observe the next update and identify a later writer if the value reverts. |
| Value or target confirmed | Check which consumer produced the visible frame. A cutscene camera, separate menu canvas or later reconstruction pass can account for the difference. |
| Disable requested | Check saved identity, current value, ownership and restoration result. A destroyed object and an external overwrite need different handling. |

For intermittent reports, ask for the smallest fact that separates the remaining possibilities. If the root hides but one HUD item stays visible, compare character and widget variant before attributing the issue to region or GPU. When a comparison needs a restart, settle the build and capture plan first; reuse the current session for scene or value changes.

For hitches, measure idle gameplay and the transition separately with the overlay closed. Measure the menu open separately if its locking is suspect. Compare maximum callback duration, calls per transition, and time in discovery, application and lock waits. High elapsed time on a worker warrants checking whether the game thread waited for it. CPU callback timing cannot establish GPU render cost.

Keep diagnostics proportional: one status for the last confirmed stage, or a short capture around the failing event. Remove temporary hooks, observers and logs when done. Restore any changed settings and report which behavior was verified live and which remains untested. If the active owner is still unknown, return to [game investigation](../enhancer-investigation/SKILL.md).
