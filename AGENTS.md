# Rat’s Enhancer

- Work in the game’s directory and on its development branch. Keep finished releases on `main`. Preserve the legacy Endfield branch separately.
- Write commit subjects as `type(scope): summary`. Use `feat`, `fix`, `docs`, `style`, `refactor`, `perf`, `test` or `chore`. Use the game slug or shared subsystem as the scope and omit it for repository-wide changes. For example, `fix(wuwa): restore the HUD after dialogue`.
- Use MinHook for inline detours. Each addon owns its MinHook state. Win32 message hooks, window subclassing and ReShade callbacks have their own supported lifecycles.
- Prefer the game’s named interfaces and exposed metadata. Verify object ownership and lifetime, keep expensive discovery off frame-critical paths, and restore changed state when disabling or unloading a feature.
- Use rats_add_enhancer and the shared frontend. Each game keeps its version in its manifest and its stable <slug>-enhancer.addon64 filename. Preserve settings keys, translation credits and licenses on upgrades. Keep private captures, local machine paths and temporary probes outside the repo.
- Use the [game integration skill](.agents/skills/enhancer-development/SKILL.md) for a new module or gameplay feature. Use the [release skill](.agents/skills/enhancer-release/SKILL.md) for build, packaging and promotion.
