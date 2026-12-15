// SPDX-License-Identifier: MIT
bool DrawSound(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords = "Sound improved audio mix master dynamics gain output combat EQ high shelf low mids secondary actions limiting limiter attack gunfire shots impacts low-pass high-pass filters";
    if (*search && std::search(keywords.begin(), keywords.end(), search, search + std::strlen(search),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == keywords.end()) return false;
    const std::lock_guard lock(probe::callback_mutex);
    ImGui::SeparatorText("Sound");
    DrawFeature(AudioMix, "Adjusts combat EQ and reduces combat compression to 3:1. Removes combat low-pass filtering and keeps high-pass filters.\n"
                          "Sets the master limiter to -1 dB at 50:1 with 0 dB output gain. Keeps +10 dB master gain.");
    if (*sound_controls::status) rats::ui::StatusText(sound_controls::status);
    return true;
}
