// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>

namespace silverpalace::outlines {
inline constexpr char disable_key[] = "Camera.DisableCharacterOutlines";
inline constexpr char strength_key[] = "Camera.CharacterOutlineStrength";
inline std::atomic<int> percent{100};
inline std::atomic<bool> disabled{false};
inline std::atomic<int> result{-1};
inline int Requested() { return disabled.load() ? 0 : percent.load(); }
}
