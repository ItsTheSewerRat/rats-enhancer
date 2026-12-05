# Endfield Enhancer 1.6.0 (legacy)

This branch preserves the full Endfield Enhancer, including its camera, native menu, screenshot and tracker features. The maintained edition is on the `endfield` branch.

Run `./scripts/build.ps1 -Game endfield -Test` from the root. The legacy build generates Vulkan declarations from the pinned glad registry and sets up its Python dependencies in a private build environment. The optional historical Vulkan loader is available through the CMake option `RATS_ENDFIELD_LEGACY_LOADER`.

The addon uses the original filename `renodx-endfield-enhancer.addon64`. Install one edition at a time beside Endfield's ReShade DLL. Third-party notices are in [licenses](licenses/).
