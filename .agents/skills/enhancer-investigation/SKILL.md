---
name: enhancer-investigation
description: Trace a game feature to its active owner before implementing an enhancer, or re-establish that ownership after a game update. Use for game-file research, uncertain bindings, and questions about whether a CVar, widget, camera state, or render pass actually controls an effect.
---

# Investigate a game feature

Rat’s Enhancer does not bypass anti-cheat. Investigate with protections enabled. If they block live observation, record the limitation and continue from game files or an offline fixture.

Start with a difference you can recognize. For “hide the camera prompt,” use “the bottom-left controller prompt appears on the first frame of dialogue; dialogue choices still work.” That distinguishes hiding one visual from disabling an entire interactive screen.

## Find the owner from the game files

1. Identify the shipping executable and game build. Record the module or asset that contains the candidate. Confirm the graphics API, input mode, or scene when it selects a different implementation. Use the same build for metadata, source evidence, and later tests.
2. Start from an artifact specific to the behavior: a setting's registered help text, a widget field on the story view, a camera mode transition, or a render-target name. Follow its owner to the code that updates or consumes it. A localized label can lead to a menu without leading to the gameplay setting.
3. Identify the last decision that changes the result. A setting can be accepted by a manager and ignored by the active renderer. An animation can set opacity after widget creation. A cinematic can replace the active camera while the player camera still exists. Write down what would distinguish each candidate from its nearest alternative.
4. Check when that owner becomes valid and what replaces it. Separate startup registration from a gameplay instance, the current object from a pooled predecessor, and an authored default from the state for this view. For reflected methods, check the declaring type, inputs and return type before using the name as a binding.
5. For a files-only request, finish with the supported call or data path and its remaining uncertainty. A saved capture from the matching build is useful if it falls within scope. Leave new runtime observation for a task that allows it.

For a first pass through an unfamiliar title, search text exports, configuration, and the addon's source separately. For example, `rg -n -F "GetConsoleVariableFloatValue" <metadata-export>` locates a declaration in an Unreal reflection export. Record its package and signature, then find a same-build caller that consumes its result. If the title ships managed assemblies, follow the corresponding managed type and its native boundary. If the only hit is a configuration entry, the next question is where that entry is registered or read. Reusing an old address or adding another menu control settles neither question.

A short handoff can fit on one line per finding: game build and mode → candidate and source → event that should reach it → observed result → remaining check. Keep game binaries and private captures outside the repository. Durable examples can identify a symbol, an owning type and a reproducible action without redistributing the underlying assets.

## Choose a discriminating check

| Question | Useful comparison | Evidence to collect |
| --- | --- | --- |
| Does this CVar drive the feature? | One registered variable, one valid change, same scene, then disable | Typed readback, setter priority or ownership if available, and a separately observed effect |
| Which HUD control is this? | Same screen, change only its reveal condition or input mode | Owning view, child identity and state at creation, first presentation and replacement |
| Which camera owns the view? | Manual scroll, collision, then a scripted takeover and return | Active owner and final view on either side of the transition |
| Which pass limits image quality? | Same scene and internal resolution, vary one stage | Source dimensions, draw viewport and the downstream input actually sampled |

If runtime observation is in scope, capture the transition once with a baseline, event and recovery. Confirm the observer sees a known event first. A zero count from an unverified observer cannot distinguish an unused function from a broken measurement. Keep any instrumentation local and bounded to the question.

Report what the files establish, what a fixture exercised, and what was observed in the game. If evidence ends at a setter or an allocated resource, name the unverified consumer. This gives the next developer a specific place to continue.

Use the [WuWa CVar walkthrough](references/wuwa-cvars.md) for a typed setting and its restoration contract. Use the [HUD, camera and renderer examples](references/wuwa-scenes.md) for ownership that changes during play. Once the owner is established, follow [enhancer development](../enhancer-development/SKILL.md).
