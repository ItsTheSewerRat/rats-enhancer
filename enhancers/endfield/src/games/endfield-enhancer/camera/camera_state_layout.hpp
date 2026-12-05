#pragma once

#include <cstddef>

namespace endfield::camera::state_layout {
// Unboxed CameraState ABI in 1.6. Resolve validates size and boxed metadata
// offsets before any hook reads or copies the state.
inline constexpr size_t SIZE = 0x140;
inline constexpr size_t LENS = 0x44;
inline constexpr size_t POSITION = 0xa4;
inline constexpr size_t ORIENTATION = 0xb0;
inline constexpr size_t POSITION_CORRECTION = 0xd0;
inline constexpr size_t ORIENTATION_CORRECTION = 0xdc;
inline constexpr size_t FOV = LENS;
inline constexpr size_t NEAR_CLIP = LENS + 8;
inline constexpr size_t DUTCH = LENS + 0x10;
}  // namespace endfield::camera::state_layout
