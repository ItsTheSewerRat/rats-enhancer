#pragma once

#include <array>
#include <atomic>
#include <cstring>
#include <memory>

#include "../core/enhancer.hpp"
#include "../core/native_hooks.hpp"
#include "./shared_facility_attack_policy.hpp"

namespace endfield::shared_facilities::combat {
using enhancer::detail::MethodInfo;
using Availability = bool (*)(void*, MethodInfo*);
// The target handle occupies the second x64 argument register. Forward it
// unchanged, including when the managed value is passed indirectly.
using Cast = bool (*)(void*, uintptr_t, MethodInfo*);
using GetWorld = World (*)(MethodInfo*);
inline std::atomic_bool allocation_failed = false;
inline Availability availability = nullptr;
inline Cast cast = nullptr;
inline GetWorld get_world = nullptr;
inline MethodInfo* world_method = nullptr;
inline std::atomic<std::shared_ptr<const Snapshot>> snapshot;
inline std::atomic_bool enabled = false;
inline bool installed = false, failed = false;
inline std::array<void*, 2> entries{};
inline std::array<std::array<uint8_t, 32>, 2> patched{};

inline bool Blocked(void* component) {
  if (!component || !enabled.load(std::memory_order_acquire)) return false;
  const auto current = snapshot.load(std::memory_order_acquire);
  if (!current || current->entities.empty() || GetTickCount64() >= current->expires) return false;
  uint64_t entity = 0;
  std::memcpy(&entity, static_cast<uint8_t*>(component) + 0x1a8, sizeof(entity));
  if (!std::binary_search(current->entities.begin(), current->entities.end(), entity)) return false;
  return current->Blocks(entity, get_world(world_method), GetTickCount64());
}

inline bool HookAvailability(void* component, MethodInfo* method) {
  return Blocked(component) ? false : availability(component, method);
}

inline bool HookCast(void* component, uintptr_t target, MethodInfo* method) {
  return Blocked(component) ? false : cast(component, target, method);
}

inline bool UpdateHooks(bool attach) {
  return native_hooks::Update(attach ? "shared facility combat install" : "shared facility combat removal", [attach]() -> LONG {
    LONG result = attach ? native_hooks::Attach(&availability, HookAvailability) : native_hooks::Detach(&cast, HookCast);
    if (result != NO_ERROR) return result;
    return attach ? native_hooks::Attach(&cast, HookCast) : native_hooks::Detach(&availability, HookAvailability);
  });
}

inline bool Resolve() {
  using namespace enhancer::detail;
  HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
  if (!compatibility::Require(compatibility::Feature::FacilityCombat)) return false;
  const auto gameplay = FindImage("Gameplay.Beyond.dll");
  const auto graphics = FindImage("UnityEngine.HGGraphicsModule.dll");
  auto* type = class_from_name(gameplay, "Beyond.Gameplay.Core", "FacBattleBuildingComponent");
  auto* field = type ? class_get_field_from_name(type, "m_logicEntity") : nullptr;
  if (!field || field_get_offset(field) != 0x1a8) return false;
  auto* available_method = static_cast<MethodInfo*>(class_get_method_from_name(type, "_IsCastAvailable", 0));
  auto* cast_method = static_cast<MethodInfo*>(class_get_method_from_name(type, "CastSkillToTarget", 1));
  world_method = static_cast<MethodInfo*>(FindMethod(graphics, "UnityEngine.HyperGryph.ECS", "EntityManager", "GetGameplayEntityManager", 0));
  if (!available_method || !cast_method || !world_method) return false;
  const std::array<void*, 3> methods = {NativePointer(available_method), NativePointer(cast_method), NativePointer(world_method)};
  for (size_t i = 0; i < methods.size(); ++i)
    if (!compatibility::Target(compatibility::Feature::FacilityCombat, module, methods[i])) return false;
  entries = {methods[0], methods[1]};
  availability = reinterpret_cast<Availability>(entries[0]);
  cast = reinterpret_cast<Cast>(entries[1]);
  get_world = reinterpret_cast<GetWorld>(methods[2]);
  return true;
}

inline void Shutdown();
inline bool OnPresent(bool requested) {
  if (!requested) {
    Shutdown();
    return true;
  }
  enabled.store(requested && installed && !failed, std::memory_order_release);
  if (!requested) {
    snapshot.store(nullptr);
    return true;
  }
  if (installed || failed) return installed && !failed;
  if (!compatibility::Allowed(compatibility::Feature::FacilityCombat)) return false;
  if (!enhancer::detail::ResolveApi() || !enhancer::detail::FindImage("Gameplay.Beyond.dll")
      || !enhancer::detail::FindImage("UnityEngine.HGGraphicsModule.dll")) return false;
  const bool resolved = compatibility::Validate(compatibility::Feature::FacilityCombat, Resolve);
  if (!resolved || !UpdateHooks(true)) {
    allocation_failed.store(resolved && native_hooks::last_error == ERROR_NOT_ENOUGH_MEMORY);
    failed = true;
    enhancer::detail::Log(reshade::log::level::error, "Endfield enhancer: shared facility combat hooks refused; combat facilities will remain visible.");
    return false;
  }
  for (size_t i = 0; i < entries.size(); ++i) std::memcpy(patched[i].data(), entries[i], patched[i].size());
  installed = true;
  compatibility::Activated(compatibility::Feature::FacilityCombat, true);
  enabled.store(true, std::memory_order_release);
  return true;
}

inline bool Publish(std::string_view ids) {
  if (!enabled.load(std::memory_order_acquire)) {
    snapshot.store(nullptr);
    return true;
  }
  auto next = std::make_shared<Snapshot>();
  if (!ParseEntities(ids, &next->entities)) {
    snapshot.store(nullptr);
    return false;
  }
  if (!next->entities.empty()) next->world = get_world(world_method);
  next->expires = GetTickCount64() + 2000;
  snapshot.store(std::move(next), std::memory_order_release);
  return true;
}

inline void Shutdown() {
  enabled.store(false, std::memory_order_release);
  snapshot.store(nullptr);
  if (!installed) return;
  for (size_t i = 0; i < entries.size(); ++i) {
    if (std::memcmp(entries[i], patched[i].data(), patched[i].size())) {
      enhancer::detail::Log(reshade::log::level::error, "Endfield enhancer: shared facility combat hook changed; refusing detach.");
      return;
    }
  }
  if (UpdateHooks(false)) installed = false;
}
}  // namespace endfield::shared_facilities::combat
