"""Check the built loader in isolated processes, without starting the game.

Usage: python vulkan_loader_test.py build/Release/vulkan-1.dll
"""

import ctypes
import os
from pathlib import Path
import subprocess
import sys


def check_child(loader, mode, expected_policy):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.GetEnvironmentVariableW.argtypes = [ctypes.c_wchar_p, ctypes.c_wchar_p, ctypes.c_uint32]
    kernel.GetEnvironmentVariableW.restype = ctypes.c_uint32

    def environment(name):
        value = ctypes.create_unicode_buffer(32768)
        length = kernel.GetEnvironmentVariableW(name, value, len(value))
        assert length < len(value)
        return value.value

    # Read through Win32: Python's os.environ cache predates DLL_PROCESS_ATTACH.
    ctypes.WinDLL(str(loader))
    assert environment("RESHADE_DISABLE_GRAPHICS_HOOK") == expected_policy
    assert environment("RESHADE_DISABLE_LOADING_CHECK") == "1"
    assert environment("VK_LOADER_LAYERS_DISABLE") == "VK_LAYER_TEST_disabled"
    assert environment("DISABLE_VK_LAYER_reshade_1") == "1"
    if mode == "override":
        assert environment("VK_IMPLICIT_LAYER_PATH") == "C:\\test-tools;" + str(loader.parent)
        assert environment("VK_ADD_IMPLICIT_LAYER_PATH") == "C:\\extra-tools"
    else:
        assert environment("VK_IMPLICIT_LAYER_PATH") == ""
        prefix = "C:\\extra-tools;" if mode == "additive" else ""
        assert environment("VK_ADD_IMPLICIT_LAYER_PATH") == prefix + str(loader.parent)
    print(f"PASS {mode}: {sys.argv[4:]}, policy={expected_policy!r}")


if __name__ == "__main__":
    loader = Path(sys.argv[1]).resolve(strict=True)
    if len(sys.argv) >= 4:
        check_child(loader, sys.argv[2], sys.argv[3])
    else:
        cases = [
            ([], "1", None),
            (["-force-vulkan"], "1", None),
            (["-force-d3d11"], "", None),
            (["-force-d3d12"], "", None),
            (["-force-vulkan", "-force-d3d11"], "", None),
            (["-force-d3d11", "-force-vulkan"], "", None),
            (["-force-d3d11-extra"], "1", None),
            (["C:\\path with spaces\\-force-d3d11"], "1", None),
            (['"-force-d3d11"'], "1", None),
            (["C:\\path with spaces\\", "-force-vulkan"], "1", None),
            (["-force-d3d11"], "1", "1"),
            (["-force-vulkan"], "custom", "custom"),
        ]
        for mode, flags, expected, inherited in [
            (mode, flags, expected, inherited)
            for mode in ("default", "additive", "override")
            for flags, expected, inherited in cases
        ]:
            env = os.environ.copy()
            for name in ("VK_IMPLICIT_LAYER_PATH", "VK_ADD_IMPLICIT_LAYER_PATH",
                         "RESHADE_DISABLE_GRAPHICS_HOOK", "RESHADE_DISABLE_LOADING_CHECK"):
                env.pop(name, None)
            env["VK_LOADER_LAYERS_DISABLE"] = "VK_LAYER_TEST_disabled"
            env["DISABLE_VK_LAYER_reshade_1"] = "1"
            if inherited is not None:
                env["RESHADE_DISABLE_GRAPHICS_HOOK"] = inherited
            if mode != "default":
                env["VK_ADD_IMPLICIT_LAYER_PATH"] = "C:\\extra-tools"
            if mode == "override":
                env["VK_IMPLICIT_LAYER_PATH"] = "C:\\test-tools"
            subprocess.run([sys.executable, __file__, str(loader), mode, expected, *flags], env=env, check=True)
