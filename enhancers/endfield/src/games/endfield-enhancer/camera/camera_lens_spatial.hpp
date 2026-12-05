#pragma once

namespace lens_probe {
// User-approved one-shot diagnostic. Bounds matches are candidates, not proof
// of a mesh hit. Never change materials based on this result alone.
template <typename InspectMaterial>
void InspectSpatial(Vec3 camera, Vec3 target, InspectMaterial inspect_material) {
  const auto image = FindImage("UnityEngine.HGGraphicsModule.dll");
  const auto core = FindImage("UnityEngine.CoreModule.dll");
  auto manager_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "EntityManager");
  auto info_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "RenderObjectInfoComponent");
  auto entity_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "Entity");
  auto bounds_type = class_from_name(core, "UnityEngine", "Bounds");
  auto mask_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "ComponentMask");
  const HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
  int32_t (*size_of)(void*, uint32_t*) = nullptr;
  void* (*box)(void*, void*) = nullptr;
  const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
  const void* (*result)(Il2CppMethod) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  bool (*byref)(const void*) = nullptr;
  int (*kind)(const void*) = nullptr;
  if (!manager_type || !info_type || !bounds_type || !entity_type || !mask_type
      || !ResolveExport(module, "il2cpp_class_value_size", &size_of)
      || !ResolveExport(module, "il2cpp_value_box", &box)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &result)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_type_is_byref", &byref)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)) throw std::runtime_error("spatial inspection API unavailable");
  uint32_t alignment = 0;
  const int info_size = size_of(info_type, &alignment), entity_size = size_of(entity_type, &alignment);
  if (info_size <= 0 || info_size > 1024 || entity_size != 8 || size_of(bounds_type, &alignment) != 24)
    throw std::runtime_error("spatial inspection layout mismatch");
  std::vector<uint8_t> info(info_size, 0);
  movement::Root boxed_info(box(info_type, info.data()));
  if (!boxed_info.Get()) throw std::runtime_error("spatial component boxing failed");
  int id = movement::Value<int>(freecam::look::Method(info_type, "get_id", 8), object_unbox(boxed_info.Get()));
  const auto mask_method = FindUniqueMethod(mask_type, ".ctor", 1);
  const auto iterate = FindUniqueMethod(manager_type, "Iterate", 1);
  const auto bounds_method = FindUniqueMethod(manager_type, "TryGetWorldAABBFromRendererEntity", 2);
  const auto has_entity = FindUniqueMethod(manager_type, "HasEntity", 1);
  const auto type_count_method = freecam::look::Method(manager_type, "GetEntityTypeCount", 8);
  if (!mask_method || !iterate || !bounds_method || !has_entity || kind(parameter(mask_method, 0)) != 8
      || kind(result(has_entity)) != 2 || type_class(parameter(has_entity, 0)) != entity_type
      || kind(result(bounds_method)) != 2 || type_class(parameter(bounds_method, 0)) != entity_type
      || !byref(parameter(bounds_method, 0)) || type_class(parameter(bounds_method, 1)) != bounds_type
      || !byref(parameter(bounds_method, 1))) throw std::runtime_error("spatial method signature mismatch");
  void* id_args[]{&id};
  const int mask_size = size_of(mask_type, &alignment);
  if (mask_size <= 0 || mask_size > 128) throw std::runtime_error("spatial mask layout mismatch");
  std::vector<uint8_t> mask_data(mask_size, 0);
  movement::Root mask(box(mask_type, mask_data.data()));
  if (!mask.Get() || object_class(mask.Get()) != type_class(parameter(iterate, 0))) throw std::runtime_error("spatial mask mismatch");
  movement::Call(mask_method, object_unbox(mask.Get()), id_args);
  movement::Root manager(movement::Call(freecam::look::Method(manager_type, "GetRendererEntityManager", 17, true)));
  if (!manager.Get() || object_class(manager.Get()) != manager_type) throw std::runtime_error("spatial manager unavailable");
  const int type_count = movement::Value<int>(type_count_method, object_unbox(manager.Get()));
  if (type_count < 0 || type_count > 65536) throw std::runtime_error("spatial group count out of bounds");
  const size_t group_limit = std::min<size_t>(static_cast<size_t>(type_count) + 1, 8192);
  void* mask_args[]{object_unbox(mask.Get())};
  movement::Root range(movement::Call(iterate, object_unbox(manager.Get()), mask_args));
  if (!range.Get()) throw std::runtime_error("spatial range unavailable");
  movement::Root enumerator(movement::Call(freecam::look::Method(object_class(range.Get()), "GetEnumerator", 17), object_unbox(range.Get())));
  if (!enumerator.Get()) throw std::runtime_error("spatial enumerator unavailable");
  const auto next = freecam::look::Method(object_class(enumerator.Get()), "MoveNext", 2);
  const auto current = freecam::look::Method(object_class(enumerator.Get()), "get_Current", 17);
  const auto center_method = freecam::look::Method(bounds_type, "get_center", 17);
  const auto extents_method = freecam::look::Method(bounds_type, "get_extents", 17);
  if (size_of(type_class(result(center_method)), &alignment) != sizeof(Vec3)
      || size_of(type_class(result(extents_method)), &alignment) != sizeof(Vec3)) throw std::runtime_error("spatial vector layout mismatch");
  size_t inspected = 0, candidates = 0, reported = 0, groups = 0, skipped = 0;
  bool exhausted = false;
  const Vec3 delta = target + camera * -1.f;
  while (groups < group_limit && inspected < 65536) {
    if (!movement::Value<bool>(next, object_unbox(enumerator.Get()))) { exhausted = true; break; }
    ++groups;
    movement::Root group(movement::Call(current, object_unbox(enumerator.Get())));
    if (!group.Get()) continue;
    const int count = movement::Value<int>(freecam::look::Method(object_class(group.Get()), "Size", 8), object_unbox(group.Get()));
    if (count <= 0) continue;
    if (count > 65536) { ++skipped; continue; }
    movement::Root entities(movement::Call(freecam::look::Method(object_class(group.Get()), "GetEntitiesAsArray", 0), object_unbox(group.Get())));
    if (!entities.Get() || movement::Value<int>(freecam::look::Method(object_class(entities.Get()), "get_Length", 8), object_unbox(entities.Get())) != count)
      throw std::runtime_error("spatial entity array mismatch");
    const auto item = FindUniqueMethod(object_class(entities.Get()), "get_Item", 1);
    if (!item || kind(parameter(item, 0)) != 8 || type_class(result(item)) != entity_type)
      throw std::runtime_error("spatial entity accessor mismatch");
    for (int i = 0; i < count && inspected < 65536; ++i) {
      ++inspected;
      void* index_args[]{&i};
      movement::Root boxed_entity(movement::Call(item, object_unbox(entities.Get()), index_args));
      if (!boxed_entity.Get() || object_class(boxed_entity.Get()) != entity_type) continue;
      void* entity = object_unbox(boxed_entity.Get());
      void* entity_args[]{entity};
      if (!movement::Value<bool>(has_entity, object_unbox(manager.Get()), entity_args)) continue;
      alignas(16) std::array<uint8_t, 24> bounds{};
      void* args[]{entity, bounds.data()};
      if (!movement::Value<bool>(bounds_method, object_unbox(manager.Get()), args)) continue;
      const Vec3 center = movement::Value<Vec3>(center_method, bounds.data());
      const Vec3 extent = movement::Value<Vec3>(extents_method, bounds.data());
      if (!Finite(center) || !Finite(extent) || extent.x < 0 || extent.y < 0 || extent.z < 0) continue;
      // Discovery must not spend its report budget on body-height character
      // parts or ground. This only filters diagnostics, never visibility.
      if (center.y + extent.y <= target.y + .2f) continue;
      float entry_fraction = 0, exit_fraction = 1;
      const float origins[]{camera.x, camera.y, camera.z}, directions[]{delta.x, delta.y, delta.z};
      const float centers[]{center.x, center.y, center.z}, extents[]{extent.x, extent.y, extent.z};
      for (int axis = 0; axis < 3 && entry_fraction <= exit_fraction; ++axis) {
        if (std::abs(directions[axis]) < .00001f) {
          if (std::abs(origins[axis] - centers[axis]) > extents[axis]) entry_fraction = 2;
        } else {
          const float a = (centers[axis] - extents[axis] - origins[axis]) / directions[axis];
          const float b = (centers[axis] + extents[axis] - origins[axis]) / directions[axis];
          entry_fraction = std::max(entry_fraction, std::min(a, b)); exit_fraction = std::min(exit_fraction, std::max(a, b));
        }
      }
      if (entry_fraction > exit_fraction) continue;
      ++candidates;
      // Continue scanning after the report budget, so truncation is explicit
      // rather than presenting the first archetypes as the entire scene.
      if (reported >= 256) continue;
      ++reported;
      Log(reshade::log::level::info, ("Native lens probe: spatial candidate=" + std::to_string(candidates)
          + " center=" + std::to_string(center.x) + "," + std::to_string(center.y) + "," + std::to_string(center.z)
          + " extent=" + std::to_string(extent.x) + "," + std::to_string(extent.y) + "," + std::to_string(extent.z)
          + " entry=" + std::to_string(entry_fraction)).c_str());
      InspectEcs(boxed_entity.Get(), inspect_material);
    }
  }
  movement::Call(freecam::look::Method(object_class(enumerator.Get()), "Dispose", 1), object_unbox(enumerator.Get()));
  Log(reshade::log::level::info, ("Native lens probe: spatial inspected=" + std::to_string(inspected)
      + " candidates=" + std::to_string(candidates) + " reported=" + std::to_string(reported)
      + " entity limit reached=" + std::to_string(inspected >= 65536)
      + " group limit reached=" + std::to_string(!exhausted && groups >= group_limit)
      + " groups=" + std::to_string(groups) + " available groups=" + std::to_string(type_count)
      + " oversized groups skipped=" + std::to_string(skipped)
      + "; bounding-box candidates only, no exact roof identification").c_str());
}
}
