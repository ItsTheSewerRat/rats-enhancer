// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstdint>

namespace silverpalace {
inline const char* CVarRestriction(uint32_t flags) {
    if (flags & 0x08) return "Unregistered";
    if (flags & 0x10) return "INI placeholder (not yet registered)";
    if (flags & 0x04) return "Read-only";
    return nullptr;
}

// Read/write/restore all execute on the owning engine thread. Reader returns both
// value and complete flags; restoring a new priority removes its native history entry.
template<class Control, class Values, class Reader, class Setter, class Unsetter>
void UpdateOverride(Control* control, Values* values, bool enabled, Reader read, Setter set, Unsetter unset, bool can_unset = true) {
    constexpr uint32_t mask = 0xff000000, code = 0x0d000000;
    using T = decltype(values->value);
    T current{};
    uint32_t flags = 0;
    if (!read(&current, &flags)) {
        control->failed = true;
        const auto reason = CVarRestriction(flags);
        control->status = reason ? reason : "Could not read CVar value or flags";
        return;
    }
    values->current = current;
    if (!control->original_valid) {
        values->baseline = current;
        if (!control->value_valid) { values->value = current; control->value_valid = true; }
        control->original_valid = true;
    }
    control->poll = false;
    if (control->owned && (current != values->applied || flags != control->applied_flags)) {
        control->owned = false;
        control->failed = enabled;
        control->status = "Changed by the game; newer state preserved";
        control->refresh = false;
        return;
    }
    if (!enabled && !control->owned) { control->refresh = false; control->status = "Ready"; return; }
    if (enabled && control->owned && current == values->value && !control->refresh) return;
    if (!control->owned) {
        values->original = current;
        control->original_flags = flags;
        control->original_priority = flags & mask;
    }
    // Without Unset we can only replace and restore an existing priority.
    // Keep the original write strategy even if method availability changes.
    const uint32_t priority = control->owned ? control->priority :
        (can_unset ? std::max(control->original_priority, code) : control->original_priority);
    if (priority > control->original_priority && !can_unset) {
        control->failed = true;
        control->status = "CVar priority restoration unavailable";
        control->refresh = false;
        return;
    }
    const auto restore = [&]() {
        if (priority > control->original_priority) unset(priority);
        else set(values->original, control->original_priority);
        T restored{};
        uint32_t restored_flags = 0;
        const bool matched = read(&restored, &restored_flags) && restored == values->original && restored_flags == control->original_flags;
        values->current = restored;
        if (matched) control->owned = false;
        return matched;
    };
    if (!enabled) {
        control->failed = !restore();
        control->status = control->failed ? "Native restoration failed" : "Restored value and SetBy priority";
        control->refresh = false;
        return;
    }
    set(values->value, priority);
    T actual{};
    uint32_t applied_flags = 0;
    const bool readback = read(&actual, &applied_flags);
    control->priority = priority;
    values->applied = values->value;
    values->current = actual;
    if (!readback || actual != values->value || (applied_flags & mask) != priority) {
        control->failed = true;
        control->status = "Native setter rejected value";
        // A setter may have partially applied. Never overwrite a higher-priority writer.
        if (readback && (applied_flags & mask) <= priority) {
            control->owned = true;
            control->applied_flags = applied_flags;
            values->applied = actual;
            if (!restore()) control->status = "Native setter and rollback failed";
        }
        control->refresh = false;
        return;
    }
    control->applied_flags = applied_flags;
    control->owned = true;
    control->failed = false;
    control->refresh = false;
    control->status = "Applied";
}
}
