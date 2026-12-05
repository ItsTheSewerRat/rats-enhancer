#pragma once

// Included inside camera::detail. Preserve mesh buffers and draw counts used by
// EFMI/XXMI matching; only change the animated head transform for rendering.
namespace efmi {
inline void (*get_scale)(void*, Vec3*) = nullptr;
inline void (*set_scale)(void*, const Vec3*) = nullptr;
inline uint32_t scaled_head = 0;
inline Vec3 original{}, written{};
inline bool requested = false;

inline void Restore() {
  if (!scaled_head) return;
  void* head = gc_target(scaled_head);
  if (head && Read<void*>(head, 0x10)) {
    Vec3 current{};
    get_scale(head, &current);
    // Animation or another mod may have taken ownership since our last write.
    if (current.x == written.x && current.y == written.y && current.z == written.z)
      set_scale(head, &original);
  }
  gc_free(scaled_head);
  scaled_head = 0;
}

inline void Apply() {
  Restore();
  if (!requested || !head_root || !get_scale || !set_scale) return;
  void* head = gc_target(head_root);
  if (!head || !Read<void*>(head, 0x10)) return;
  get_scale(head, &original);
  if (!Finite(original)) return;
  scaled_head = gc_new(head, false);
  if (!scaled_head) return;
  // Nonzero scale avoids singular skinning matrices. Head-weighted mod vertices
  // follow the same skeleton without changing their identifying mesh data.
  written = original * .001f;
  set_scale(gc_target(scaled_head), &written);
}
}
