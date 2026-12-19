// SPDX-License-Identifier: MIT

void LoadDialogueSettings() {
    int delay = 0;
    rats::config::Get(kConfigSection, dialogue::key, delay);
    dialogue::milliseconds = (std::clamp(delay, 0, 2000) + 50) / 100 * 100;
}

bool DrawDialogue(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords = "Story Dialogue Autoplay delay auto play seconds milliseconds";
    if (*search && std::search(keywords.begin(), keywords.end(), search, search + std::strlen(search),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == keywords.end()) return false;
    const std::lock_guard lock(probe::callback_mutex);
    rats::ui::skin::SeparatorText("Autoplay");
    ImGui::TextUnformatted("Delay");
    ImGui::SetNextItemWidth(-FLT_MIN);
    float seconds = dialogue::milliseconds.load() / 1000.0f;
    if (rats::ui::skin::SliderFloat("##autoplay_delay", &seconds, 0.0f, 2.0f, "%.1f s", ImGuiSliderFlags_AlwaysClamp)) {
        const int ms = static_cast<int>(std::lround(seconds * 10.0f)) * 100;
        dialogue::milliseconds = ms;
        rats::config::Set(kConfigSection, dialogue::key, ms);
    }
    ImGui::SetItemTooltip("Extend translated voice timing for Auto. Lines with character movement may use a shorter delay. Set to 0 for normal timing.");
    if (dialogue::milliseconds.load()) rats::ui::StatusText(dialogue::status.load());
    return true;
}
