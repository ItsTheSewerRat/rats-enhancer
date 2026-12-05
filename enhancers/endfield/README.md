# Endfield Enhancer

Graphics, entity visibility, HUD and input controls for Arknights: Endfield. [Feature details and compatibility](src/games/endfield-enhancer/README.md).

Install ReShade with full add-on support. Place `rats-enhancer-endfield.addon64` beside the game's ReShade DLL. Both editions use this filename. Install one edition at a time.

After configuring the root preset, run `cmake --build --preset clang-x64-release --target endfield`. DX11 shaders are generated from the supplied HLSL using the Windows SDK's FXC compiler. The private RenoDX utility snapshot in `src/utils` preserves the released addon's allocator compatibility. Third-party notices are in [licenses](licenses/).

The overlay uses the shared Rat’s Enhancer frame, navigation, version display and
account-risk notice. Game settings keys and the Endfield Enhancer overlay title
remain compatible with existing configuration.
