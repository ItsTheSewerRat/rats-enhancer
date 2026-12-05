#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <iostream>
#include "../../world/npc_offcamera.hpp"

static int projections = 0, hides = 0, shows = 0;
static void* camera = reinterpret_cast<void*>(1);

int main() {
  using namespace endfield::npc_offcamera::detail;
  alignas(8) std::array<uint8_t, 0x60> lod{}, component{};
  alignas(8) std::array<uint8_t, 0xc0> entity{}, transform{};
  *reinterpret_cast<void**>(lod.data() + 0x20) = component.data();
  *reinterpret_cast<float*>(lod.data() + 0x2c) = 100.f;
  *reinterpret_cast<void**>(component.data() + 0x50) = entity.data();
  *reinterpret_cast<void**>(entity.data() + 0xb0) = transform.data();
  main_camera = [] { return camera; };
  project = [](void*, const Vec3*, int, Vec3* result) {
    ++projections;
    *result = {2.f, .5f, 10.f};
  };
  in_dialog = [](void*, void*) { return false; };
  get_avatar = [](void* self, void*) { return self; };
  avatar_visible = [](void*, void*) { return false; };
  hide_model = [](void* self, void*) {
    ++hides;
    static_cast<uint8_t*>(self)[0x3d] = 0;
  };
  show_model = [](void* self, void*) {
    ++shows;
    static_cast<uint8_t*>(self)[0x3d] = 1;
  };
  can_load = [](void*, void*) { return true; };
  can_unload = [](void*, void*) { return true; };
  npc_active = true;
  requested_delay = 0.f;
  requested_refresh = 1.f;
  ApplyModelTransition(lod.data());
  assert(projections == 8 && hides == 1);
  for (int i = 0; i < 100; ++i) {
    ApplyModelTransition(lod.data());
    assert(ReleasesModelSlot(lod.data()));
  }
  assert(projections == 8 && hides == 1);
  auto& entry = model_entries.at(reinterpret_cast<uintptr_t>(lod.data()));
  entry.checked = GetTickCount64() - 1001;
  ApplyModelTransition(lod.data());
  assert(projections == 16);
  camera = reinterpret_cast<void*>(2);
  ApplyModelTransition(lod.data());
  assert(projections == 24);
  ++generation;
  ApplyModelTransition(lod.data());
  assert(projections == 32);
  npc_active = false;
  ApplyModelTransition(lod.data());
  assert(shows == 1 && projections == 32 && !entry.model_hidden);
  for (int i = 0; i < 100; ++i) ApplyModelTransition(lod.data());
  assert(shows == 1 && projections == 32);
  std::cout << "NPC interval, camera/settings invalidation and disabled restoration passed\n";
}
