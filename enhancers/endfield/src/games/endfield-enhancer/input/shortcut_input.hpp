#pragma once

inline bool Matches(reshade::api::effect_runtime* runtime, int binding, int modifiers, bool pressed) {
  const int key = binding & 255;
  if (!key) return false;

  if (key == VK_SHIFT || key == VK_LSHIFT || key == VK_RSHIFT) modifiers &= ~512;
  if (key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL) modifiers &= ~256;
  if (key == VK_MENU || key == VK_LMENU || key == VK_RMENU) modifiers &= ~1024;
  if (pressed ? modifiers != (binding & ~255) : (modifiers & (binding & ~255)) != (binding & ~255)) return false;

  return pressed ? runtime->is_key_pressed(key) : runtime->is_key_down(key);
}

// Single-key toggles tolerate held modifiers unless an active shortcut reserves
// a matching chord. Capture and continuous movement retain their own matching rules.
inline bool Pressed(reshade::api::effect_runtime* runtime, int binding, int modifiers, bool freecam_active) {
  if (Matches(runtime, binding, modifiers, true)) return true;
  const int key = binding & 255;
  if (!key || (binding & ~255) || !runtime->is_key_pressed(key)) return false;
  const size_t count = freecam_active ? std::size(keys) : global_shortcut_count;
  for (size_t i = 0; i < count; ++i) {
    auto* other = renodx::utils::settings::FindSetting(keys[i]);
    if (other && (other->value_as_int & 255) == key && (other->value_as_int & ~255)
        && Matches(runtime, other->value_as_int, modifiers, false)) return false;
  }
  return true;
}
