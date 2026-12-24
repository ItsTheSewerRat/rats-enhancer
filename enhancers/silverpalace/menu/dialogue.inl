// SPDX-License-Identifier: MIT

void LoadDialogueSettings() {
    bool manual = false;
    rats::config::Get(kConfigSection, dialogue::choice_key, manual);
    dialogue::manual_choice = manual;
    int seconds = 0;
    rats::config::Get(kConfigSection, dialogue::extra_key, seconds);
    dialogue::extra_seconds = std::clamp(seconds, 0, 30);
    int delay = 0;
    rats::config::Get(kConfigSection, dialogue::key, delay);
    dialogue::milliseconds = (std::clamp(delay, 0, 2000) + 50) / 100 * 100;
}

bool DrawDialogue(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords = "Story Dialogue Autoplay delay auto play seconds milliseconds wait manual choice stop automatic selection options replies countdown extra time";
    if (*search && std::search(keywords.begin(), keywords.end(), search, search + std::strlen(search),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == keywords.end()) return false;
    const std::lock_guard lock(probe::callback_mutex);
    if (*search) rats::ui::skin::SeparatorText("Spoken lines");
    else theme_ui::FeatureBand(theme_ui::illustrations::Lines, "Spoken lines", "Auto advances after each voice line.");
    rats::ui::skin::SettingLabel("Extra time between spoken lines");
    float seconds = dialogue::milliseconds.load() / 1000.0f;
    if (rats::ui::skin::SliderFloat("##autoplay_delay", &seconds, 0.0f, 2.0f, "%.1f s", ImGuiSliderFlags_AlwaysClamp)) {
        const int ms = static_cast<int>(std::lround(seconds * 10.0f)) * 100;
        dialogue::milliseconds = ms;
        rats::config::Set(kConfigSection, dialogue::key, ms);
    }
    ImGui::SetItemTooltip("Extend translated voice timing for Auto. Lines with character movement may use a shorter delay. Set to 0 for normal timing.");
    bool manual = dialogue::manual_choice.load();
    if (rats::ui::skin::current) ImGui::Spacing();
    if (*search) rats::ui::skin::SeparatorText("Dialogue choices");
    else theme_ui::FeatureBand(theme_ui::illustrations::Replies, "Dialogue choices", manual ? "Auto waits for you to choose a reply." :
        "Auto selects a reply when the countdown ends.");
    if (rats::ui::skin::SettingCheckbox("Wait for my dialogue choice", &manual)) {
        dialogue::manual_choice = manual;
        rats::config::Set(kConfigSection, dialogue::choice_key, manual);
    }
    ImGui::SetItemTooltip("Keep Auto playing spoken lines but wait for you to select a reply. Timed events stay unchanged.");
    ImGui::BeginDisabled(manual);
    int extra = dialogue::extra_seconds.load();
    rats::ui::skin::SettingLabel("Extra time before Auto selects a reply");
    if (rats::ui::skin::SliderInt("##choice_delay", &extra, 0, 30, "+%d s", ImGuiSliderFlags_AlwaysClamp)) {
        dialogue::extra_seconds = extra;
        rats::config::Set(kConfigSection, dialogue::extra_key, extra);
    }
    ImGui::SetItemTooltip("Applies to the next regular choice. The extended countdown pauses when Auto is off. Set to 0 for the game's countdown.");
    ImGui::EndDisabled();
    if (dialogue::Requested()) rats::ui::StatusText(dialogue::status.load());
    return true;
}
