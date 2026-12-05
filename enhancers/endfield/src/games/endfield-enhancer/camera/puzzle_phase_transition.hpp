#pragma once

#include <array>
#include <atomic>
#include <cstring>
#include <shared_mutex>
#include "../core/enhancer.hpp"
#include "puzzle_phase_transition_match.hpp"

namespace endfield::puzzle_phase_transition {
using enhancer::detail::MethodInfo;
inline std::atomic_bool allocation_failed = false;
inline float enabled = 0.f;
inline std::atomic_bool active = false;
inline bool installed = false, unavailable = false;
inline constexpr auto feature = compatibility::Feature::PuzzlePhaseTransition;
inline std::shared_mutex callback_mutex;
inline void* entry = nullptr;
inline void (*original)(void*, float, MethodInfo*) = nullptr;
inline std::array<uint8_t, 32> patched{};
inline MethodRange interrupt_range, state_range;
inline void *node_id = nullptr, *node_uid = nullptr, *stage_field = nullptr;
inline void (*get_field)(void*, void*, void*) = nullptr;
inline void (*set_field)(void*, void*, void*) = nullptr;
inline int (*string_length)(void*) = nullptr;
inline const char16_t* (*string_chars)(void*) = nullptr;
inline bool (*is_patched)(int, MethodInfo*) = nullptr;
inline MethodInfo* is_patched_method = nullptr;
inline std::array<int, 3> patch_ids{};

// Windows unwind metadata bounds the actual named method in this loaded image.
inline bool ResolveRange(void* method, MethodRange* range) {
  const auto address = reinterpret_cast<uintptr_t>(enhancer::detail::NativePointer(method));
  DWORD64 image_base = 0;
  auto* function = address ? RtlLookupFunctionEntry(address, &image_base, nullptr) : nullptr;
  if (!function || image_base != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"GameAssembly.dll"))
      || image_base + function->BeginAddress != address
      || function->EndAddress <= function->BeginAddress) return false;
  *range = {address, image_base + function->EndAddress};
  return compatibility::ExecutableTarget(reinterpret_cast<HMODULE>(image_base), reinterpret_cast<void*>(range->end - 1));
}

inline bool TrySkip(void* self) {
  if (!self || !active.load(std::memory_order_acquire) || !compatibility::Allowed(feature)) return false;
  __try {
    int id = 0;
    unsigned stage = 0;
    void* uid = nullptr;
    get_field(self, node_id, &id);
    get_field(self, stage_field, &stage);
    get_field(self, node_uid, &uid);
    if (id != 10 || stage != 0 || !uid || string_length(uid) != 8) return false;
    void* stack[24]{};
    const auto count = CaptureStackBackTrace(0, 24, stack, nullptr);
    if (!IsPuzzlePhaseTransition(id, {string_chars(uid), 8}, stage,
                                 interrupt_range, state_range, {stack, count})) return false;
    // IDs come from the game's named constant fields, never a stored numeric ID.
    for (int id : patch_ids) if (is_patched(id, is_patched_method)) return false;
    // Reviewed stage 3 only selects the normal successor; stage 0 has acquired
    // no camera or input block. OnRelease treats stage 3 as already complete.
    stage = 3;
    set_field(self, stage_field, &stage);
    return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

inline void Execute(void* self, float delta, MethodInfo* method) {
  const std::shared_lock lock(callback_mutex);
  TrySkip(self);
  original(self, delta, method);
}

inline bool UpdateHook(bool attach) {
  return native_hooks::Update(attach ? "Puzzle transition install" : "Puzzle transition removal", [attach]() -> LONG {
    return attach ? native_hooks::Attach(&original, Execute) : native_hooks::Detach(&original, Execute);
  });
}

inline bool Resolve() {
  using namespace enhancer::detail;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const auto image = FindImage("Gameplay.Beyond.dll");
  if (!image) return false;
  void* (*field_type)(void*) = nullptr;
  int (*type_kind)(void*) = nullptr;
  int (*field_flags)(void*) = nullptr;
  void (*static_get)(void*, void*) = nullptr;
  void* (*class_from_type)(void*) = nullptr;
  void* (*enum_base)(void*) = nullptr;
  void* (*method_param)(void*, uint32_t) = nullptr;
  void* (*method_return)(void*) = nullptr;
  uint32_t (*instance_size)(void*) = nullptr;
  if (!ResolveExport(module, "il2cpp_field_get_value", &get_field)
      || !ResolveExport(module, "il2cpp_field_set_value", &set_field)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_type_get_type", &type_kind)
      || !ResolveExport(module, "il2cpp_field_get_flags", &field_flags)
      || !ResolveExport(module, "il2cpp_field_static_get_value", &static_get)
      || !ResolveExport(module, "il2cpp_class_from_type", &class_from_type)
      || !ResolveExport(module, "il2cpp_class_enum_basetype", &enum_base)
      || !ResolveExport(module, "il2cpp_method_get_param", &method_param)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &method_return)
      || !ResolveExport(module, "il2cpp_class_instance_size", &instance_size)
      || !ResolveExport(module, "il2cpp_string_length", &string_length)
      || !ResolveExport(module, "il2cpp_string_chars", &string_chars)) return false;
  auto node = class_from_name(image, "Beyond.Gameplay", "NodeBase");
  auto blend = class_from_name(image, "Beyond.Gameplay.Actions", "BlendToCameraTransform");
  auto component = class_from_name(image, "Beyond.Gameplay", "MicroSpotDiffMainStakeComponent");
  auto wrappers = class_from_name(image, "IFix", "WrappersManagerImpl");
  auto ids = class_from_name(image, "IFix", "IDMAP0");
  if (!node || !blend || !component || !wrappers || !ids) return false;
  node_id = class_get_field_from_name(node, "_ID");
  node_uid = class_get_field_from_name(node, "_uid");
  stage_field = class_get_field_from_name(blend, "m_stage");
  for (void* field : {node_id, node_uid, stage_field}) {
    if (!field || (field_flags(field) & 0x10) || field_get_offset(field) < 0x10
        || static_cast<size_t>(field_get_offset(field)) + (field == node_uid ? sizeof(void*) : sizeof(int)) > instance_size(blend)) return false;
  }
  if (type_kind(field_type(node_id)) != 0x08 || type_kind(field_type(node_uid)) != 0x0e
      || (type_kind(field_type(stage_field)) != 0x08 && type_kind(field_type(stage_field)) != 0x09)) return false;
  if (!ResolveRange(FindUniqueMethod(component, "_CheckInterruptEvent", 0), &interrupt_range)
      || !ResolveRange(FindUniqueMethod(component, "_OnStateChangedWithInterrupt", 1), &state_range)
      || !ResolveNativeMethod(blend, "Execute", 1, false, &original)
      || !ResolveNativeMethod(wrappers, "IsPatched", 1, true, &is_patched)) return false;
  is_patched_method = static_cast<MethodInfo*>(FindUniqueMethod(wrappers, "IsPatched", 1));
  void* execute_method = FindUniqueMethod(blend, "Execute", 1);
  if (type_kind(method_param(execute_method, 0)) != 0x0c || type_kind(method_return(execute_method)) != 0x01
      || type_kind(method_param(is_patched_method, 0)) != 0x08 || type_kind(method_return(is_patched_method)) != 0x02) return false;
  constexpr const char* names[] = {
      "Beyond-Gameplay-Actions-BlendToCameraTransform-Execute0",
      "Beyond-Gameplay-Actions-ActionBase-SetResultNextIDToDefault0",
      "Beyond-Gameplay-Actions-BlendToCameraTransform-OnRelease0"};
  for (size_t i = 0; i < patch_ids.size(); ++i) {
    void* field = class_get_field_from_name(ids, names[i]);
    if (!field || (field_flags(field) & 0x50) != 0x50) return false;
    void* type = field_type(field);
    if (type_kind(type) == 0x11) type = enum_base(class_from_type(type));
    if (!type || type_kind(type) != 0x08) return false;
    patch_ids[i] = -1;
    static_get(field, &patch_ids[i]);
    if (patch_ids[i] < 0) return false;
  }
  MethodRange execute_range;
  if (!ResolveRange(FindUniqueMethod(blend, "Execute", 1), &execute_range)
      || execute_range.end - execute_range.begin < patched.size()) return false;
  entry = reinterpret_cast<void*>(original);
  return compatibility::Target(feature, module, entry);
}

inline void Shutdown() {
  active.store(false, std::memory_order_release);
  if (!installed) return;
  const std::unique_lock lock(callback_mutex, std::try_to_lock);
  if (!lock.owns_lock()) return; // Retry after the current game callback finishes.
  if (std::memcmp(entry, patched.data(), patched.size()) != 0) {
    if (!unavailable) enhancer::detail::Log(reshade::log::level::error, "Puzzle transition: hook ownership changed; cleanup pending.");
    unavailable = true;
    return;
  }
  if (UpdateHook(false)) {
    installed = false;
    compatibility::Set(feature, compatibility::Stage::Validated, "Ready to initialize");
  }
}

inline void OnPresent() {
  using namespace enhancer::detail;
  if (enabled < .5f || shutting_down.load() || !compatibility::Allowed(feature)) { Shutdown(); return; }
  if (installed) { active.store(!unavailable, std::memory_order_release); return; }
  if (unavailable || !ResolveApi() || !FindImage("Gameplay.Beyond.dll")) return;
  if (!compatibility::Require(feature)) return;
  const std::unique_lock lock(callback_mutex, std::try_to_lock);
  if (!lock.owns_lock()) return;
  const bool resolved = compatibility::Validate(feature, Resolve);
  if (!resolved || !UpdateHook(true)) {
    allocation_failed.store(resolved && native_hooks::last_error == ERROR_NOT_ENOUGH_MEMORY);
    unavailable = true;
    compatibility::Activated(feature, false);
    Log(reshade::log::level::warning, "Puzzle transition: required runtime methods or fields unavailable; hook refused.");
    return;
  }
  std::memcpy(patched.data(), entry, patched.size());
  installed = true;
  active.store(true, std::memory_order_release);
  compatibility::Activated(feature, true);
}
}  // namespace endfield::puzzle_phase_transition
