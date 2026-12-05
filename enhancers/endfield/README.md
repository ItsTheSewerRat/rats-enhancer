# Endfield Enhancer

Graphics, entity visibility, HUD and input controls for Arknights: Endfield. [Feature details and compatibility](src/games/endfield-enhancer/README.md).

Install ReShade with full add-on support. Place `renodx-endfield-enhancer.addon64` beside the game's ReShade DLL. Both editions use this filename. Install one edition at a time.

Run `./scripts/build.ps1 -Game endfield -Test` from the repository root. DX11 shaders are generated from the supplied HLSL using the Windows SDK's FXC compiler. The private RenoDX utility snapshot in `src/utils` preserves the released addon's allocator compatibility. Third-party notices are in [licenses](licenses/).
