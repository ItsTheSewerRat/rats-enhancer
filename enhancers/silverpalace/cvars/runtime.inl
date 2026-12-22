// SPDX-License-Identifier: MIT
namespace probe { std::recursive_mutex callback_mutex; }
constexpr char kCVarWaitingStatus[] = "Waiting for engine callback";
#include <rats/cvars/settings.inl>
#include "alteria_controls.inl"
#include "menu_framegen.inl"

std::atomic<bool> editor_enabled{true}, runtime_active{false};
std::atomic<const char*> runtime_status{"Waiting for ReShade"};
engine::Dispatch dispatch;
console::browser::Catalog cvar_browser;
std::atomic<bool> cvar_pending{true};
bool lookup_ready = false;
ULONGLONG next_lookup = 0;
bool hook_installed = false, hook_attempted = false;
ULONGLONG next_validation = 0;
unsigned validation_attempts = 0;
using EngineSinks = void (*)(uintptr_t);
EngineSinks original_sinks = nullptr;
#include "../ui/visibility.inl"
#include "../ui/widgets/controls.inl"

void ConsoleTick() {
    const bool active = editor_enabled.load(std::memory_order_relaxed) && runtime_active.load(std::memory_order_relaxed);
    for (auto& entry : console_graphics_settings) {
        const bool enabled = active && entry.enabled && !entry.removed;
        if (entry.removed && !entry.owned) continue;
        if (entry.failed && !(entry.owned && !enabled) && !entry.refresh) continue;
        if (!entry.refresh && !entry.poll && (!entry.owned || enabled)) continue;
        // Never let an editor poll adopt the temporary menu value as its baseline.
        if (framegen::Owns(entry.native_name.c_str())) {
            if (!entry.refresh && (!entry.owned || enabled)) { entry.poll = false; continue; }
            framegen::Tick(0, GetTickCount64());
            if (framegen::Owns(entry.native_name.c_str())) { cvar_pending = true; continue; }
        }
        // Keep retrying restoration even if binding or readback fails with the editor closed.
        if (entry.owned && !enabled) cvar_pending.store(true, std::memory_order_relaxed);
        // A name lookup also detects unregistration/replacement before a cached pointer is used.
        const auto address = console::Find(entry.native_name.c_str());
        if (entry.variable && entry.variable != address) {
            entry.variable = 0; entry.owned = false; entry.original_valid = false;
            if (entry.text) entry.text->original.clear();
        }
        console::Variable binding;
        if (const auto* error = console::Bind(address, &binding, enabled || entry.owned)) {
            if (address && entry.status != error) {
                char message[384]{};
                std::snprintf(message, sizeof(message), "CVar %s: %s", entry.name.c_str(), error);
                reshade::log::message(reshade::log::level::warning, message);
            }
            entry.failed = true;
            entry.refresh = false;
            entry.status = error;
            continue;
        }
        if (!entry.variable) {
            entry.variable = address;
            entry.kind = binding.kind;
            entry.description = console::Help(binding);
            if (alteria_controls::Preset(entry)) alteria_controls::ApplyNativeType(&entry, binding.kind);
        }
        const auto previous = entry.status;
        if (binding.kind == console::Kind::String) {
            if (entry.combined || entry.linked_to != SIZE_MAX || entry.widget != GraphicsWidget::Input) {
                entry.failed = true; entry.refresh = false; entry.status = "Strings require a text input"; continue;
            }
            if (!entry.text) {
                entry.text = std::make_unique<CVarText>();
                entry.text->value = std::move(entry.literal);
                if (entry.value_valid && entry.text->value.empty()) entry.value_valid = false;
            }
            UpdateOverride(&entry, entry.text.get(), enabled,
                [&](auto* value, auto* flags) { return console::ReadValue(binding, value, flags); },
                [&](const auto& value, auto priority) { console::Set(binding, value, priority); },
                [&](auto priority) { console::Unset(binding, priority); }, binding.unsetter != 0);
        } else {
            if (entry.text) { entry.failed = true; entry.refresh = false; entry.status = "This CVar requires a numeric value"; continue; }
            if (enabled && entry.value_valid) {
                if (!std::isfinite(entry.value) || (entry.kind == console::Kind::Float ? std::abs(entry.value) > FLT_MAX : entry.value < INT_MIN || entry.value > INT_MAX)
                    || (entry.kind == console::Kind::Boolean && entry.value != 0 && entry.value != 1)) {
                    entry.failed = true; entry.refresh = false; entry.status = "Value outside native type range"; continue;
                }
                entry.value = entry.kind == console::Kind::Float ? static_cast<double>(static_cast<float>(entry.value)) : std::trunc(entry.value);
            }
            UpdateOverride(&entry, &entry, enabled,
                [&](auto* value, auto* flags) { return console::ReadValue(binding, value, flags); },
                [&](const auto& value, auto priority) { console::Set(binding, value, priority); },
                [&](auto priority) { console::Unset(binding, priority); }, binding.unsetter != 0);
        }
        if (entry.failed) entry.refresh = false;
        if (entry.status != previous && (entry.owned || !enabled || entry.failed)) {
            char message[384]{};
            uint32_t flags = 0;
            console::Validate(binding, &flags);
            if (entry.text) std::snprintf(message, sizeof(message), "CVar %s: %s; flags=%08x SetBy=%08x",
                entry.name.c_str(), entry.status.c_str(), flags, flags & console::priority_mask);
            else std::snprintf(message, sizeof(message), "CVar %s: %s; current=%.9g original=%.9g flags=%08x SetBy=%08x",
                entry.name.c_str(), entry.status.c_str(), entry.current, entry.original, flags, flags & console::priority_mask);
            reshade::log::message(entry.failed ? reshade::log::level::warning : reshade::log::level::info, message);
        }
    }
}

void UpdateCVars(uintptr_t manager) {
    const auto now = GetTickCount64();
    const auto sampled = framegen::sampled.load();
    const bool live = framegen::enabled && runtime_active && sampled && now - sampled < 1000;
    const int mode = framegen::StableMode(live ? framegen::menu_mode.load() : 0, now, live);
    if (!framegen::Due(mode, now, live) && manager == console::manager && lookup_ready && !cvar_pending.load() &&
        now >= cvar_browser.visible_until && !cvar_browser.building && cvar_browser.detail.name.empty()
        && (runtime_active.load() || !cvar_browser.owner)) return;
    if (manager != console::manager || (lookup_ready && !console::LookupValid())) {
        lookup_ready = false;
        next_lookup = 0;
    }
    if (!lookup_ready && GetTickCount64() >= next_lookup) {
        next_lookup = GetTickCount64() + 5000;
        lookup_ready = console::ResolveLookup(manager);
        const auto status = lookup_ready ? "Ready on GameThread" : "Native lookup unavailable";
        if (runtime_status.exchange(status) != status)
            reshade::log::message(lookup_ready ? reshade::log::level::info : reshade::log::level::warning,
                lookup_ready ? "Live CVars: typed lookup verified" : "Live CVars: lookup failed, UI remains active");
    }
    if (lookup_ready && cvar_pending.exchange(false)) ConsoleTick();
    if (lookup_ready) framegen::Tick(mode, now, live);
    cvar_browser.Tick(lookup_ready && runtime_active.load(), now);
}
