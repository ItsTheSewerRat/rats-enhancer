// SPDX-License-Identifier: MIT
#include <windows.h>
#include <cstdio>
#include <cstdint>

// Minimal ReShade host for the built addon. No rendering callbacks are invoked.
static void* registered;
static int overlays;
#define HOST extern "C" __declspec(dllexport)
HOST bool ReShadeRegisterAddon(void* module, uint32_t) {
    registered = module;
    return true;
}
HOST void ReShadeUnregisterAddon(void* module) {
    if (module == registered) registered = nullptr;
}
HOST const void* ReShadeGetImGuiFunctionTable(uint32_t) {
    static const void* empty[1024]{};
    return empty;
}
HOST void ReShadeLogMessage(void*, int, const char* text) { std::puts(text); }
HOST void ReShadeGetBasePath(char* path, size_t* length) {
    if (path && *length >= 2) { path[0] = '.'; path[1] = 0; }
    *length = 2;
}
HOST void ReShadeRegisterEvent(uint32_t, void*) {}
HOST void ReShadeUnregisterEvent(uint32_t, void*) {}
HOST void ReShadeRegisterEventForAddon(void*, uint32_t, void*) {}
HOST void ReShadeUnregisterEventForAddon(void*, uint32_t, void*) {}
HOST void ReShadeRegisterOverlay(const char*, void*) { ++overlays; }
HOST void ReShadeUnregisterOverlay(const char*, void*) { --overlays; }
HOST void ReShadeRegisterOverlayForAddon(void*, const char*, void*) { ++overlays; }
HOST void ReShadeUnregisterOverlayForAddon(void*, const char*, void*) { --overlays; }

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 1;
    const auto module = LoadLibraryW(argv[1]);
    if (!module) {
        std::fprintf(stderr, "LoadLibraryW failed (%lu)\n", GetLastError());
        return 1;
    }
    const bool attached = registered == module && overlays > 0;
    const auto dialogue = FindResourceW(module, MAKEINTRESOURCEW(401), MAKEINTRESOURCEW(10));
    const bool embedded = dialogue && SizeofResource(module, dialogue) > 0;
    return FreeLibrary(module) && attached && embedded && !registered && !overlays ? 0 : 1;
}
