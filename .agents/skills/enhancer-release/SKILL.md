---
name: enhancer-release
description: "Verify and promote a finished game enhancer from its development branch to main, or diagnose a GitHub Release build."
---

# Release an enhancer

1. Compare the game branch with `main`. Identify the exact features, build inputs, version and addon filename to promote. Develop the current and legacy Endfield editions on their respective branches.
2. Set the intended game’s `version` in its manifest. Choose an explicit major, minor or patch increment. CI builds keep the version provided by the author.
3. Configure a clean checkout with `cmake --preset clang-x64 -DBUILD_TESTING=ON`. Run `cmake --build --preset clang-x64-release`, `ctest --preset clang-x64-release`, and `./scripts/package.ps1`. Check the Windows file version, x64 addon and license zip in `build/packages/<slug>/`.
4. Promote a finished revision to main. Check the GitHub Actions run at that commit, then check the `<slug>-v<version>` release and both downloads. Development pushes produce CI artifacts. A main push with no game version change produces no new releases.
5. Retry a failed release from its original workflow run. Publication resumes a draft for the same commit, and already-published versions keep their assets. If a release was cancelled before it created a draft, run the workflow on main with `publish_missing` enabled to publish outstanding versions.
