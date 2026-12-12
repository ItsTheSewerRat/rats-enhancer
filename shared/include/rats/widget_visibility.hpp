// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstdint>

namespace rats::ui::widgets {
// Persist configuration separately from each live instance's reveal timer.
struct Rule {
    int transparency = 0;
    int mode = 0, delay_seconds = 15;
    uint64_t reveal_until = 0; // Compatibility with existing WuWa settings/runtime.
    bool reveal_hover = false, reveal_notification = false, reveal_group_hover = false;
    bool reveal_quest = false, reveal_concerto = false, reveal_chat = false, reveal_combat = false;
    bool reveal_focus = false;
};
enum Capability : unsigned {
    Hover = 1, GroupHover = 2, Focus = 4, Notification = 8, Quest = 16,
    Chat = 32, Combat = 64, Concerto = 128, AutoHide = 256, Transparency = 512,
};
struct Signals {
    bool hover = false, group_hover = false, focus = false, notification = false;
    bool quest = false, chat = false, combat = false, concerto = false;
};
struct Timer {
    uint64_t until = 0, last_reveal = 0;
    int previous_mode = -1;
    bool Hidden(const Rule& rule, uint64_t now, const Signals& signals) {
        const bool entering = previous_mode != rule.mode;
        previous_mode = rule.mode;
        if (rule.mode != 2) { until = 0; return rule.mode == 1; }
        if (entering || (rule.reveal_hover && signals.hover) || (rule.reveal_group_hover && signals.group_hover)
            || (rule.reveal_focus && signals.focus) || (rule.reveal_notification && signals.notification)
            || (rule.reveal_quest && signals.quest) || (rule.reveal_chat && signals.chat)
            || (rule.reveal_combat && signals.combat) || (rule.reveal_concerto && signals.concerto))
            last_reveal = now;
        // Changing the delay takes effect immediately without treating every
        // unrelated settings edit as a fresh reveal event.
        until = last_reveal + static_cast<uint64_t>(std::clamp(rule.delay_seconds, 3, 300)) * 1000;
        return now >= until;
    }
};
}
