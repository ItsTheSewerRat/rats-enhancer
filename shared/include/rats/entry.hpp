#pragma once
#include <rats/system_page.hpp>

// Include in the addon translation unit after the game defines attach and detach.
// ReShade's ImGui dispatch table uses that translation unit's ImGui configuration.
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    static bool attached = false;
    if (reason == DLL_PROCESS_ATTACH) {
#ifdef RATS_ACCEPT_HOST
        if (!RATS_ACCEPT_HOST()) return TRUE;
#endif
        if (!reshade::register_addon(module)) return FALSE;
        rats::ui::RegisterSystemEvents();
        rats::game::attach(module);
        attached = true;
    } else if (reason == DLL_PROCESS_DETACH && attached) {
        attached = false;
        rats::game::detach(module);
        rats::ui::UnregisterSystemEvents();
        reshade::unregister_addon(module);
    }
    return TRUE;
}
