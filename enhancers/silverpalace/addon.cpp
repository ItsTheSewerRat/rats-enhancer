// SPDX-License-Identifier: MIT
#include <imgui.h>
#include <reshade.hpp>
#include <MinHook.h>
#include <rats/page_menu.hpp>
#include <rats/inline_hook.hpp>
#include <rats/cvars/hotkeys.hpp>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdio>
#include <future>
#include <iomanip>
#include <locale>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "console.hpp"
#include "ownership.hpp"

namespace silverpalace {
namespace {
namespace hotkeys = rats::cvars::hotkeys;
namespace i18n {
const char* Tr(const char* text) { return text; }
const char* Label(const char* text) { return text; }
const char* Items(const char* text) { return text; }
}
#include "runtime.inl"
#include "menu/editor.inl"
std::unordered_set<reshade::api::effect_runtime*> active_runtimes;
void Init(reshade::api::effect_runtime* runtime);

void DrawRuntime(reshade::api::effect_runtime*) {
    rats::ui::CopyableRow("Live CVar editor", runtime_status.load());
    const auto thread = game_thread.load();
    if (thread) rats::ui::CopyableRow("GameThread ID", std::to_string(thread).c_str());
}
void Draw(reshade::api::effect_runtime* runtime) {
    {
        const std::lock_guard lock(probe::callback_mutex);
        // The preload's overlay is the same verified entry used by the live probe.
        if (!active_runtimes.contains(runtime)) Init(runtime);
        InitializeRuntime();
    }
    static rats::ui::PageMenu menu;
    static constexpr std::array<rats::ui::GamePage, 1> pages{{{{"CVars", 0x4EA8DE}, DrawCVars}}};
    rats::ui::SystemExtensions extensions{};
    extensions.runtime_rows = DrawRuntime;
    menu.Draw(runtime, pages, extensions);
}
void Init(reshade::api::effect_runtime* runtime) {
    const std::lock_guard lock(probe::callback_mutex);
    active_runtimes.insert(runtime);
    runtime_active.store(true);
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        bool enabled = true;
        reshade::get_config_value(nullptr, kConfigSection, "CVar.EditorEnabled", enabled);
        editor_enabled.store(enabled);
        LoadCVars();
        char key[128]{}; size_t length = sizeof(key);
        if (reshade::get_config_value(nullptr, kConfigSection, "Preset.Current", key, &length)) current_preset_key = key;
    }
    for (auto& entry : console_graphics_settings) entry.refresh = true;
    if (!shortcut_runtime.load() && runtime->get_hwnd()) {
        ConfigureShortcuts();
        shortcut_runtime.store(runtime);
        reshade::log::message(reshade::log::level::info, "Shortcuts: ReShade keyboard input");
    }
}
void Destroy(reshade::api::effect_runtime* runtime) {
    // The engine callback performs restoration; never call a game setter on the RHI thread.
    const std::lock_guard lock(probe::callback_mutex);
    active_runtimes.erase(runtime);
    if (shortcut_runtime.load() == runtime) {
        shortcut_runtime.store(nullptr);
        FlushShortcutSettings();
        overlay_open.store(false);
        hotkey_capture.Cancel();
    }
    runtime_active.store(!active_runtimes.empty());
}
void Present(reshade::api::effect_runtime*) {
    const std::unique_lock lock(probe::callback_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return;
    InitializeRuntime();
    FlushShortcutSettings();
}
bool Overlay(reshade::api::effect_runtime* runtime, bool open, reshade::api::input_source) {
    if (shortcut_runtime.load() != runtime) return false;
    const std::lock_guard lock(probe::callback_mutex);
    hotkey_capture.Cancel();
    if (!open) ConfigureShortcuts();
    overlay_open.store(open);
    return false;
}
}
}

namespace rats::game {
void attach(HMODULE) {
    if (rats::inline_hook::Reserve(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))))
        reshade::log::message(reshade::log::level::info, "Live CVars: startup hook buffer reserved");
    else reshade::log::message(reshade::log::level::warning, "Live CVars: startup hook buffer unavailable");
    reshade::register_event<reshade::addon_event::init_effect_runtime>(silverpalace::Init);
    reshade::register_event<reshade::addon_event::destroy_effect_runtime>(silverpalace::Destroy);
    reshade::register_event<reshade::addon_event::reshade_present>(silverpalace::Present);
    reshade::register_event<reshade::addon_event::reshade_overlay>(silverpalace::PollHotkeys);
    reshade::register_event<reshade::addon_event::reshade_open_overlay>(silverpalace::Overlay);
    reshade::register_overlay(addon::name, silverpalace::Draw);
}
void detach(HMODULE) {
    silverpalace::runtime_active.store(false);
    if (!silverpalace::hook_installed) rats::inline_hook::ReleaseUnusedReservation();
    reshade::unregister_overlay(addon::name, silverpalace::Draw);
    reshade::unregister_event<reshade::addon_event::init_effect_runtime>(silverpalace::Init);
    reshade::unregister_event<reshade::addon_event::destroy_effect_runtime>(silverpalace::Destroy);
    reshade::unregister_event<reshade::addon_event::reshade_present>(silverpalace::Present);
    reshade::unregister_event<reshade::addon_event::reshade_overlay>(silverpalace::PollHotkeys);
    reshade::unregister_event<reshade::addon_event::reshade_open_overlay>(silverpalace::Overlay);
}
}
#include <rats/entry.hpp>
