# Endfield Enhancer legacy

Archived full enhancer source. See the module-root README for its standalone
build, pinned dependencies and optional Vulkan loader target. This variant must
not be loaded alongside the maintained enhancer.

Feature-specific rationale remains with the camera, native menu, localization,
tracker and SSR code. Inline hooks use the private MinHook static library.
The private utility snapshot preserves the shared allocator ABI with RenoDX.
