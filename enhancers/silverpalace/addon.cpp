// SPDX-License-Identifier: MIT
#include <imgui.h>
#include <reshade.hpp>
#include <MinHook.h>
#include <rats/page_menu.hpp>
#include <rats/skin_dock.hpp>
#include <rats/overlay_exports.inl>
#include "menu/artwork.hpp"
#include "menu/navigation.hpp"
#include "menu/overlay_sync.hpp"
#include "menu/photos.hpp"
#include <rats/config.hpp>
#include <rats/windowed.hpp>
#include <rats/ui_visibility.hpp>
#include <rats/widget_menu.hpp>
#include <rats/inline_hook.hpp>
#include <rats/cvars/hotkeys.hpp>
#include <atomic>
#include <bit>
#include <cctype>
#include <cfloat>
#include <climits>
#include <cmath>
#include <deque>
#include <cstdio>
#include <iomanip>
#include <fstream>
#include <locale>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "cvars/alteria.hpp"
#include "cvars/console.hpp"
#include "cvars/browser.hpp"
#include "cvars/ownership.hpp"
#include "hdr/labels.hpp"
#include "hdr/photos.hpp"
#include "hdr/photo_receiver.hpp"
#include "hdr/photo_watch.hpp"
#include "menu/controller.hpp"
#include "ui/capture.hpp"
#include "ui/local_typeface.hpp"
#include "ui/thin_font.hpp"
#include "ui/font_names.hpp"
#include "camera/fade.hpp"
#include "camera/third_person.hpp"
#include "sound/preset.hpp"
#include "sound/browser.hpp"
#include "sound/filter_index.hpp"
#include "ui/native.hpp"
#include "ui/resolutions.hpp"
#include "dialogue/runtime.hpp"
#include "ui/widgets/catalog.hpp"
#include "ui/widgets/input.hpp"
#include "ui/widgets/focus.hpp"
#include "ui/widgets/events.hpp"
#include "ui/widgets/override.hpp"

namespace silverpalace {
namespace {
constexpr char kConfigSection[] = "silverpalace-enhancer";
namespace hotkeys = rats::cvars::hotkeys;
namespace i18n {
const char* Tr(const char* text) { return text; }
const char* Label(const char* text) { return text; }
const char* Items(const char* text) { return text; }
}
#include "cvars/runtime.inl"
#include "camera/runtime.inl"
#include "sound/runtime.inl"
#include "ui/resolutions.inl"
#include "hdr/photo_mode.inl"
#include "dispatch.inl"
#include "menu/editor.inl"
#include "ui/dpad.inl"
#include "menu/camera.inl"
#include "menu/dialogue.inl"
#include "menu/sound.inl"
#include "menu/appearance.inl"
#include "menu/ui.inl"
std::unordered_set<reshade::api::effect_runtime*> active_runtimes;
OverlaySync overlay_sync;
void Init(reshade::api::effect_runtime* runtime);

void DrawRuntime(reshade::api::effect_runtime*) {
    rats::ui::CopyableRow("Live CVar editor", runtime_status.load());
}
void Draw(reshade::api::effect_runtime* runtime) {
    {
        const std::lock_guard lock(probe::callback_mutex);
        // The preload's overlay is the same verified entry used by the live probe.
        if (!active_runtimes.contains(runtime)) Init(runtime);
        InitializeRuntime();
    }
    static rats::ui::PageMenu menu;
    using rats::ui::skin::Glyph;
    static constexpr std::array<rats::ui::GamePage, 5> pages{{
        {{"UI", 0x27B5AE, true, Glyph::Eye}, DrawUI},
        {{"Camera", 0xA58CEB, true, Glyph::Camera}, DrawCamera},
        {{"Dialogue", 0x72BA72, true, Glyph::Dialogue}, DrawDialogue},
        {{"Sound", 0xE77D71, true, Glyph::Sound}, DrawSound},
        {{"CVars", 0xF5A524, true, Glyph::Sliders}, DrawCVars},
    }};
    rats::ui::SystemExtensions extensions{};
    extensions.runtime_rows = DrawRuntime;
    extensions.runtime_search = "Live CVar editor";
    static_assert(pages.size()+1 == std::size(appearance::menu_names));
    const auto theme = appearance::Prepare(runtime,rats::addon::name,menu.ActivePage());
    const rats::ui::skin::Scope skin(appearance::enabled ? &theme : nullptr);
    if (appearance::enabled) {
        extensions.overview = [](const rats::ui::RuntimeOverview& data) { theme_ui::Overview(data,runtime_status.load()); };
        extensions.credits = theme_ui::Credits;
        extensions.notice = theme_ui::Notice;
    }
    menu.Draw(runtime, pages, extensions, theme_ui::Navigate);
    DrawAlteriaConflict();
}
// Observe the first device before the swap chain and effect runtime are ready.
void InitDevice(reshade::api::device*) {
    static std::once_flag once;
    std::call_once(once,[] {
        appearance::Load();
        if (!rats::config::Get(kConfigSection, sound::AudioPreset::key, sound_controls::mix.enabled))
            rats::config::Get(kConfigSection, "Sound.ImprovedCombatMix", sound_controls::mix.enabled);
        sound_controls::LoadPresets();
        sound_controls::startup_mix::Start();
        sound_controls::mix.pending = sound_controls::mix.enabled;
    });
    sound_controls::startup_mix::Listen(true);
}
void Init(reshade::api::effect_runtime* runtime) {
    const std::lock_guard lock(probe::callback_mutex);
    active_runtimes.insert(runtime);
    runtime_active.store(true);
    dialogue::active = true;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        bool export_photos = true;
        rats::config::Get(kConfigSection, photo_mode::enabled_key, export_photos);
        photo_mode::enabled.store(export_photos);
        int formats = photos::All;
        rats::config::Get(kConfigSection, photo_mode::formats_key, formats);
        photo_mode::formats.store(formats > 0 && formats <= photos::All ? formats : photos::All);
        bool enabled = true;
        rats::config::Get(kConfigSection, "CVar.EditorEnabled", enabled);
        editor_enabled.store(enabled);
        LoadCVars();
        cvar_categories::Load();
        LoadDialogueSettings();
        rats::config::Get(kConfigSection, auto_key, auto_presets);
        LoadUISettings();
        for (auto& feature : features) {
            rats::config::Get(kConfigSection, feature.shortcut_key.c_str(), feature.chord);
            if (!hotkeys::Valid(feature.chord, true)) feature.chord = 0;
        }
        rats::config::Get(kConfigSection, camera_controls::key, camera_controls::enabled);
        camera_controls::view::Load(kConfigSection);
        int strength = 100;
        bool disabled = false;
        rats::config::Get(kConfigSection, outlines::strength_key, strength);
        rats::config::Get(kConfigSection, outlines::disable_key, disabled);
        outlines::percent = std::clamp(strength, 0, 200);
        outlines::disabled = disabled;
        camera_controls::third::Config(kConfigSection, false);
        InitDevice(nullptr);
        char key[128]{}; size_t length = sizeof(key);
        if (rats::config::Get(kConfigSection, "Preset.Current", key, &length)) current_preset_key = key;
        cvar_presets::LoadLibraryState();
        QueuePresetUpdate(auto_presets ? AlteriaAction::Check : AlteriaAction::Cache);
    }
    for (auto& entry : console_graphics_settings) entry.refresh = true;
    cvar_pending = true;
    if (!shortcut_runtime.load() && runtime->get_hwnd()) {
        ConfigureShortcuts();
        shortcut_runtime.store(runtime);
        rats::updates::Available(rats::addon::slug, rats::addon::version);
        reshade::log::message(reshade::log::level::info, "Shortcuts: ReShade keyboard and mouse input");
    }
    if (!windowed::window.load()) windowed::window.store(static_cast<HWND>(runtime->get_hwnd()));
}
void Destroy(reshade::api::effect_runtime* runtime) {
    if (runtime == shortcut_runtime.load()) {
        overlay_sync.Reset(runtime);
        appearance::Disconnect();
    }
    appearance::ReleaseViews(runtime);
    // Unreal overrides restore on the game thread. Wwise accepts queued bus changes directly.
    const std::lock_guard lock(probe::callback_mutex);
    active_runtimes.erase(runtime);
    if (windowed::window.load() == runtime->get_hwnd()) {
        windowed::window.store(nullptr);
        for (auto* other : active_runtimes) {
            if (other->get_hwnd()) { windowed::window.store(static_cast<HWND>(other->get_hwnd())); break; }
        }
    }
    if (shortcut_runtime.load() == runtime) {
        shortcut_runtime.store(nullptr);
        FlushShortcutSettings();
        overlay_open.store(false);
        hotkey_capture.Cancel();
        widget_controls::input_allowed.store(false);
    }
    if (active_runtimes.empty()) {
        dpad::menu.Reset();
        sound_controls::Restore();
    }
    runtime_active.store(!active_runtimes.empty());
    dialogue::active = !active_runtimes.empty();
    if (active_runtimes.empty()) cvar_pending = true;
}
void Present(reshade::api::effect_runtime* runtime) {
    if (runtime == shortcut_runtime.load()) overlay_sync.AfterDraw(runtime);
    hdr::Finish(runtime);
    std::vector<std::string> lines;
    {
        const std::unique_lock lock(probe::callback_mutex, std::try_to_lock);
        if (!lock.owns_lock()) return;
        game_fonts::Poll();
        if (framegen::warming && runtime == shortcut_runtime.load() && framegen::warm_frames < framegen::required_frames)
            ++framegen::warm_frames;
        InitializeRuntime();
        windowed::Install();
        menu_input::Install();
        static const char* last_dialogue_status = nullptr;
        const auto dialogue_status = dialogue::Requested() ? dialogue::status.load() : nullptr;
        if (dialogue_status != last_dialogue_status) {
            if (dialogue_status) lines.emplace_back(std::string("Dialogue: ") + dialogue_status);
            last_dialogue_status = dialogue_status;
        }
        if (!active_runtimes.empty()) sound_controls::Refresh();
        FlushShortcutSettings();
        if (preset_update.Pending()) ApplyPresetUpdate(alteria::Read());
        for (size_t i = 0; i < 32 && runtime_log_index < runtime_log.size(); ++i)
            lines.push_back(std::move(runtime_log[runtime_log_index++]));
        if (runtime_log_index == runtime_log.size()) { runtime_log.clear(); runtime_log_index = 0; }
    }
    // File logging stays off the native engine callback and outside its mutex.
    for (const auto& line : lines) reshade::log::message(reshade::log::level::info, line.c_str());
}
void DrawOverlay(reshade::api::effect_runtime* runtime) {
    PollHotkeys(runtime);
    appearance::Overlay(runtime);
    if (runtime == shortcut_runtime.load()) overlay_sync.BeforeUpload(runtime,overlay_open.load());
    static rats::ui::StartupUpdate notice;
    if (runtime != shortcut_runtime.load() || notice.Finished()) return;
    const auto* update = rats::updates::Available(rats::addon::slug, rats::addon::version);
    if (!update || GetForegroundWindow() != runtime->get_hwnd()) return;
    const auto theme = appearance::Prepare(runtime);
    const rats::ui::skin::Scope skin(appearance::enabled ? &theme : nullptr);
    if (notice.Draw(update) && !overlay_open.load()) runtime->block_input_next_frame();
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
    silverpalace::hdr::Register();
    if (rats::inline_hook::Reserve(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))))
        reshade::log::message(reshade::log::level::info, "Engine: startup hook buffer reserved");
    else reshade::log::message(reshade::log::level::warning, "Engine: startup hook buffer unavailable");
    rats::config::UseEnhancerIni(silverpalace::kProfileSections);
    reshade::register_event<reshade::addon_event::init_device>(silverpalace::InitDevice);
    reshade::register_event<reshade::addon_event::copy_buffer_to_texture>(silverpalace::appearance::Copy);
    reshade::register_event<reshade::addon_event::present>(silverpalace::photo_mode::Present);
    reshade::register_event<reshade::addon_event::destroy_swapchain>(silverpalace::photo_mode::Destroy);
    reshade::register_event<reshade::addon_event::init_effect_runtime>(silverpalace::Init);
    reshade::register_event<reshade::addon_event::destroy_effect_runtime>(silverpalace::Destroy);
    reshade::register_event<reshade::addon_event::reshade_present>(silverpalace::Present);
    reshade::register_event<reshade::addon_event::reshade_overlay>(silverpalace::DrawOverlay);
    reshade::register_event<reshade::addon_event::reshade_open_overlay>(silverpalace::Overlay);
    reshade::register_overlay(addon::name, silverpalace::Draw);
}
void detach(HMODULE) {
    silverpalace::appearance::Disconnect();
    silverpalace::windowed::window.store(nullptr);
    silverpalace::hdr::Unregister();
    silverpalace::runtime_active.store(false);
    silverpalace::dialogue::active = false;
    silverpalace::cvar_pending = true;
    if (!silverpalace::hook_installed) rats::inline_hook::ReleaseUnusedReservation();
    reshade::unregister_overlay(addon::name, silverpalace::Draw);
    reshade::unregister_event<reshade::addon_event::copy_buffer_to_texture>(silverpalace::appearance::Copy);
    reshade::unregister_event<reshade::addon_event::init_device>(silverpalace::InitDevice);
    reshade::unregister_event<reshade::addon_event::present>(silverpalace::photo_mode::Present);
    reshade::unregister_event<reshade::addon_event::destroy_swapchain>(silverpalace::photo_mode::Destroy);
    silverpalace::photo_mode::Stop();
    reshade::unregister_event<reshade::addon_event::init_effect_runtime>(silverpalace::Init);
    reshade::unregister_event<reshade::addon_event::destroy_effect_runtime>(silverpalace::Destroy);
    reshade::unregister_event<reshade::addon_event::reshade_present>(silverpalace::Present);
    reshade::unregister_event<reshade::addon_event::reshade_overlay>(silverpalace::DrawOverlay);
    reshade::unregister_event<reshade::addon_event::reshade_open_overlay>(silverpalace::Overlay);
    rats::config::Shutdown();
}
}
#include <rats/entry.hpp>
