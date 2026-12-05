---
name: enhancer-release
description: "Verify and promote a finished game enhancer from its development branch to main, or diagnose a GitHub Release build."
---

# Release an enhancer

1. Compare the game branch with `main`. Identify the exact features, build inputs, version and addon filename to promote. Develop the current and legacy Endfield editions on their respective branches.
2. From a clean checkout, run `./scripts/build.ps1 -Test`, then `./scripts/package.ps1`. Inspect the files in `build/all/Release/release` against each game manifest. Check that the licenses archive opens and that downloads contain the expected x64 addon. Verify the affected game’s installation or upgrade when available.
3. Keep the promotion scoped to the released game and any shared changes it requires. Review the diff for local paths, private game data, generated binaries, temporary diagnostics and unrequested version changes. Preserve license and attribution files.
4. On a push to main, `.github/workflows/build.yml` builds, tests and uploads all modules before publishing a GitHub Release. A development push only produces build artifacts. Check the run for the exact commit, then check its release tag and downloadable filenames.
5. If publication fails, inspect the failing job before changing source. The release step can resume an existing draft for the same workflow run. Report separately what built, what was published, and what was tested in game.
