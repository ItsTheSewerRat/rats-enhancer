# Source regression tests

C++ fixtures exercise addon state and mocked native bindings. Python Lua tests
require lupa and use addon-authored fixtures. No extracted game Lua, binaries or
shader captures are required by the retained suites.

The maintained module exposes a small CMake/CTest suite through
RATS_ENDFIELD_BUILD_TESTS. Additional fixtures may be compiled individually using
the module's dependency include paths and private MinHook library where needed.
Allocator interoperability tests accept a separately supplied renderer source
header; that header is open-source addon code, not a game binary.
