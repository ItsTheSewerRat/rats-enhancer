# Rat’s Enhancer

- Work in the game’s directory and on its development branch. Keep finished releases on `main`. Preserve the legacy Endfield branch separately.
- Use MinHook for inline detours. Each addon owns its MinHook state. Win32 message hooks, window subclassing and ReShade callbacks have their own supported lifecycles.
- Prefer the game’s named interfaces and exposed metadata. Verify object ownership and lifetime, keep expensive discovery off frame-critical paths, and restore changed state when disabling or unloading a feature.
- Preserve addon filenames, settings keys, translation credits and source licenses on upgrades. Keep private captures, local machine paths and temporary probes outside the repo.
- Use the [game integration skill](.agents/skills/enhancer-development/SKILL.md) for a new module or gameplay feature. Use the [release skill](.agents/skills/enhancer-release/SKILL.md) for build, packaging and promotion.
