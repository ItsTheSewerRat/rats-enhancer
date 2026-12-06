# Endfield Enhancer 1.6.0 (legacy)

> **Legacy anti-cheat warning:** Players reported that Endfield’s anti-cheat (ACE) detected this legacy build and that accounts received warnings or bans for using it.

This warning concerns the archived full build (1.6.0).

This branch preserves the full Endfield Enhancer, including its camera, native menu, screenshot and tracker features. The maintained edition is on the `endfield` branch.

After configuring the root CMake preset, run `cmake --build --preset clang-x64-release --target endfield`. Endfield uses the pinned RenoDX headers for settings and rendering. The legacy build generates Vulkan declarations from the pinned glad registry and sets up its Python dependencies in a private build environment. The optional historical Vulkan loader is available through the CMake option `RATS_ENDFIELD_LEGACY_LOADER`.

The addon uses the filename `endfield-enhancer.addon64`. Install one edition at a time beside Endfield's ReShade DLL. Third-party notices are in [licenses](licenses/).

The overlay uses the shared Rat’s Enhancer frame, navigation, version display and
account-risk notice. Game settings keys and the Endfield Enhancer overlay title
remain compatible with existing configuration.
