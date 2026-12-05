#pragma once

#include <array>
#include <atomic>
#include <cstring>
#include <memory>
#include <tuple>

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
struct UnitId {
  int32_t map_id;
  uint32_t factory_unit_id;
};
struct NullableUnitId {
  uint8_t has_value;
  uint8_t padding[3];
  UnitId value;
};
static_assert(sizeof(UnitId) == 8 && sizeof(NullableUnitId) == 12);
// Reviewed Windows x64 IL2CPP ABI: the 12-byte value uses an explicit
// return buffer before this/MethodInfo. Never read m_unitId as an Entity.
using GetUnitId = NullableUnitId* (*)(NullableUnitId*, void*, MethodInfo*);
using TryGetEntity = bool (*)(UnitId, uint64_t*, MethodInfo*);
inline std::atomic_bool allocation_failed = false;
inline Availability availability = nullptr;
inline Cast cast = nullptr;
inline GetWorld get_world = nullptr;
inline MethodInfo* world_method = nullptr;
inline GetUnitId get_unit_id = nullptr;
inline TryGetEntity try_get_entity = nullptr;
inline MethodInfo* unit_id_method = nullptr;
inline MethodInfo* entity_method = nullptr;
inline std::atomic<std::shared_ptr<const Snapshot>> snapshot;
inline std::atomic_bool enabled = false;
inline bool installed = false, failed = false;
inline std::array<void*, 2> entries{};
inline std::array<std::array<uint8_t, 32>, 2> patched{};

inline bool Blocked(void* component) {
  if (!component || !enabled.load(std::memory_order_acquire)) return false;
  const auto current = snapshot.load(std::memory_order_acquire);
  if (!current || current->entities.empty() || GetTickCount64() >= current->expires) return false;
  if (!(get_world(world_method) == current->world)) return false;
  NullableUnitId unit{};
  get_unit_id(&unit, component, unit_id_method);
  if (!unit.has_value) return false;
  uint64_t entity = 0;
  if (!try_get_entity(unit.value, &entity, entity_method)) return false;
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
  const auto factory = FindImage("FactoryUnsafe.Gameplay.Beyond.dll");
  const auto graphics = FindImage("UnityEngine.HGGraphicsModule.dll");
  auto* type = class_from_name(gameplay, "Beyond.Gameplay.Core", "FacBattleBuildingComponent");
  auto* available_method = static_cast<MethodInfo*>(FindUniqueMethod(type, "_IsCastAvailable", 0));
  auto* cast_method = static_cast<MethodInfo*>(FindUniqueMethod(type, "CastSkillToTarget", 1));
  unit_id_method = static_cast<MethodInfo*>(FindUniqueMethod(type, "get_unitId", 0));
  entity_method = static_cast<MethodInfo*>(FindMethod(gameplay, "Beyond.Gameplay.Factory", "ExternalPortal", "_TryGetEntity", 2));
  world_method = static_cast<MethodInfo*>(FindMethod(graphics, "UnityEngine.HyperGryph.ECS", "EntityManager", "GetGameplayEntityManager", 0));
  if (!available_method || !cast_method || !world_method || !unit_id_method || !entity_method) return false;

  void* (*return_type)(void*) = nullptr;
  void* (*parameter_type)(void*, uint32_t) = nullptr;
  void* (*from_type)(void*) = nullptr;
  void* (*field_type)(void*) = nullptr;
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  int (*type_kind)(void*) = nullptr;
  bool (*is_byref)(void*) = nullptr;
  uint32_t (*flags)(void*, uint32_t*) = nullptr;
  if (!ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &from_type)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
      || !ResolveExport(module, "il2cpp_type_get_type", &type_kind)
      || !ResolveExport(module, "il2cpp_type_is_byref", &is_byref)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)) return false;
  auto* unit_type = factory ? class_from_name(factory, "Beyond.Gameplay.Factory", "UnitId") : nullptr;
  auto* entity_type = class_from_name(graphics, "UnityEngine.HyperGryph.ECS", "Entity");
  auto* nullable_type = from_type(return_type(unit_id_method));
  uint32_t alignment = 0;
  if (!unit_type || !entity_type || !nullable_type
      || value_size(unit_type, &alignment) != sizeof(UnitId)
      || value_size(entity_type, &alignment) != sizeof(uint64_t)
      || value_size(nullable_type, &alignment) != sizeof(NullableUnitId)
      || (flags(unit_id_method, nullptr) & 0x10) != 0
      || (flags(entity_method, nullptr) & 0x10) == 0
      || type_kind(return_type(entity_method)) != 2
      || from_type(parameter_type(entity_method, 0)) != unit_type
      || is_byref(parameter_type(entity_method, 0))
      || from_type(parameter_type(entity_method, 1)) != entity_type
      || !is_byref(parameter_type(entity_method, 1))) return false;
  // IL2CPP value-field offsets include the 16-byte boxed object header.
  for (const auto& contract : std::array{
           std::tuple{unit_type, "mapId", size_t{0x10}, 8},
           std::tuple{unit_type, "factoryUnitId", size_t{0x14}, 9},
           std::tuple{nullable_type, "hasValue", size_t{0x10}, 2},
           std::tuple{entity_type, "globalIndex", size_t{0x10}, 9},
           std::tuple{entity_type, "version", size_t{0x14}, 9}}) {
    auto* field = class_get_field_from_name(std::get<0>(contract), std::get<1>(contract));
    if (!field || field_get_offset(field) != std::get<2>(contract)
        || type_kind(field_type(field)) != std::get<3>(contract)) return false;
  }
  auto* value = class_get_field_from_name(nullable_type, "value");
  if (!value || field_get_offset(value) != 0x14 || from_type(field_type(value)) != unit_type) return false;
  const std::array<void*, 5> methods = {NativePointer(available_method), NativePointer(cast_method), NativePointer(world_method),
                                      NativePointer(unit_id_method), NativePointer(entity_method)};
  for (size_t i = 0; i < methods.size(); ++i)
    if (!compatibility::Target(compatibility::Feature::FacilityCombat, module, methods[i])) return false;
  entries = {methods[0], methods[1]};
  availability = reinterpret_cast<Availability>(entries[0]);
  cast = reinterpret_cast<Cast>(entries[1]);
  get_world = reinterpret_cast<GetWorld>(methods[2]);
  get_unit_id = reinterpret_cast<GetUnitId>(methods[3]);
  try_get_entity = reinterpret_cast<TryGetEntity>(methods[4]);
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
      || !enhancer::detail::FindImage("FactoryUnsafe.Gameplay.Beyond.dll")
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
