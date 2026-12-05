#pragma once

namespace lens_probe {
inline std::vector<uint32_t> geometry_candidates;

inline void InspectGeometryMeshes() {
  if (geometry_candidates.empty()) return;
  const auto core = FindImage("UnityEngine.CoreModule.dll");
  const auto graphics = FindImage("UnityEngine.HGGraphicsModule.dll");
  const auto all_meshes = FindUniqueMethod(class_from_name(core, "UnityEngine", "Resources"), "FindObjectsOfTypeAll", 1);
  const auto geometry_handle = FindUniqueMethod(class_from_name(graphics, "UnityEngine.HyperGryph", "HGGeometrySystem"), "GetGeometryHandle", 1);
  const auto instance_id = FindUniqueMethod(class_from_name(core, "UnityEngine", "Object"), "GetInstanceID", 0);
  const auto vertex_count = FindUniqueMethod(class_from_name(core, "UnityEngine", "Mesh"), "get_vertexCount", 0);
  const auto readable = FindUniqueMethod(class_from_name(core, "UnityEngine", "Mesh"), "get_isReadable", 0);
  if (!all_meshes || !geometry_handle || !instance_id || !vertex_count || !readable)
    throw std::runtime_error("Mesh identity inspection methods unavailable");
  const void* (*result_type)(Il2CppMethod) = nullptr;
  const void* (*parameter_type)(Il2CppMethod, uint32_t) = nullptr;
  int (*type_kind)(const void*) = nullptr;
  uint32_t (*method_flags)(Il2CppMethod, uint32_t*) = nullptr;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  if (!ResolveExport(module, "il2cpp_method_get_return_type", &result_type)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter_type)
      || !ResolveExport(module, "il2cpp_type_get_type", &type_kind)
      || !ResolveExport(module, "il2cpp_method_get_flags", &method_flags)
      || type_kind(result_type(all_meshes)) != 29 || type_kind(parameter_type(all_meshes, 0)) != 18
      || !(method_flags(all_meshes, nullptr) & 0x10)
      || type_kind(result_type(geometry_handle)) != 9 || type_kind(parameter_type(geometry_handle, 0)) != 8
      || !(method_flags(geometry_handle, nullptr) & 0x10)
      || type_kind(result_type(instance_id)) != 8 || (method_flags(instance_id, nullptr) & 0x10)
      || type_kind(result_type(vertex_count)) != 8 || (method_flags(vertex_count, nullptr) & 0x10)
      || type_kind(result_type(readable)) != 2 || (method_flags(readable, nullptr) & 0x10))
    throw std::runtime_error("Mesh identity inspection signature mismatch");
  const auto mesh_class = class_from_name(core, "UnityEngine", "Mesh");
  const auto vertex_target = freecam::look::Method(mesh_class, "get_vertexBufferTarget", 17);
  const auto submesh_count = freecam::look::Method(mesh_class, "get_subMeshCount", 8);
  void* (*type_class)(const void*) = nullptr;
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  uint32_t alignment = 0;
  if (!ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
      || value_size(type_class(result_type(vertex_target)), &alignment) != sizeof(int32_t))
    throw std::runtime_error("Mesh buffer target layout mismatch");
  movement::Root mesh_type(motion::type_object(motion::class_type(class_from_name(core, "UnityEngine", "Mesh"))));
  void* type_args[]{mesh_type.Get()};
  movement::Root meshes(movement::Call(all_meshes, nullptr, type_args));
  uint32_t (*header_size)() = nullptr;
  if (!ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_array_object_header_size", &header_size))
    throw std::runtime_error("Mesh identity array header unavailable");
  const auto header = header_size();
  const auto count = meshes.Get() ? motion::array_length(meshes.Get()) : 0;
  if (header < 16 || header > 128 || count > 65536) throw std::runtime_error("Mesh identity array out of bounds");
  size_t matches = 0;
  for (size_t i = 0; i < count; ++i) {
    movement::Root mesh(Read<void*>(meshes.Get(), header + i * sizeof(void*)));
    if (!mesh.Get() || !movement::Alive(mesh.Get())) continue;
    int id = movement::Value<int>(instance_id, mesh.Get());
    void* id_args[]{&id};
    const auto handle = movement::Value<uint32_t>(geometry_handle, nullptr, id_args);
    if (std::find(geometry_candidates.begin(), geometry_candidates.end(), handle) == geometry_candidates.end()) continue;
    ++matches;
    Log(reshade::log::level::info, ("Lens mesh identity: geometry=" + std::to_string(handle)
        + " instance=" + std::to_string(id)
        + " vertices=" + std::to_string(movement::Value<int>(vertex_count, mesh.Get()))
        + " readable=" + std::to_string(movement::Value<bool>(readable, mesh.Get()))
        + " submeshes=" + std::to_string(movement::Value<int>(submesh_count, mesh.Get()))
        + " vertex target=" + std::to_string(movement::Value<int>(vertex_target, mesh.Get()))).c_str());
    geometry_readback::Queue(mesh.Get(), handle);
  }
  Log(reshade::log::level::info, ("Lens mesh identity: loaded=" + std::to_string(count)
      + " candidate geometries=" + std::to_string(geometry_candidates.size())
      + " matches=" + std::to_string(matches)).c_str());
}
// One-shot read-only inspection on the camera callback thread. Native storage
// is copied immediately; no component pointer survives this call.
template <typename InspectMaterial>
void InspectEcs(void* entity, InspectMaterial inspect_material) {
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const auto image = FindImage("UnityEngine.HGGraphicsModule.dll");
  auto manager_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "EntityManager");
  auto entity_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "Entity");
  auto renderer_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "RendererInfo");
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  uint32_t (*header_size)() = nullptr;
  size_t (*field_offset)(void*) = nullptr;
  const void* (*field_type)(void*) = nullptr;
  const void* (*param_type)(Il2CppMethod, uint32_t) = nullptr;
  const void* (*return_type)(Il2CppMethod) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  int (*kind)(const void*) = nullptr;
  bool (*byref)(const void*) = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  void* (*box)(void*, void*) = nullptr;
  if (!manager_type || !renderer_type || !entity || object_class(entity) != entity_type
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
      || !ResolveExport(module, "il2cpp_object_header_size", &header_size)
      || !ResolveExport(module, "il2cpp_field_get_offset", &field_offset)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_method_get_param", &param_type)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)
      || !ResolveExport(module, "il2cpp_type_is_byref", &byref)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
      || !ResolveExport(module, "il2cpp_value_box", &box))
    throw std::runtime_error("ECS material metadata unavailable");
  const auto has_entity = FindUniqueMethod(manager_type, "HasEntity", 1);
  const auto get_component = FindUniqueMethod(manager_type, "GetComponentPtrLowBits", 2);
  const auto get_mask = FindUniqueMethod(manager_type, "GetComponentMaskLow", 1);
  const auto get_material = FindUniqueMethod(class_from_name(image, "UnityEngine.HyperGryph", "HGShadingStateSystem"), "GetMaterial", 1);
  if (!has_entity || !get_component || !get_material || !get_mask
      || (flags(get_mask, nullptr) & 0x10) || kind(return_type(get_mask)) != 11
      || type_class(param_type(get_mask, 0)) != entity_type || !byref(param_type(get_mask, 0))
      || (flags(has_entity, nullptr) & 0x10) || kind(return_type(has_entity)) != 2
      || type_class(param_type(has_entity, 0)) != entity_type || byref(param_type(has_entity, 0))
      || (flags(get_component, nullptr) & 0x10) || kind(return_type(get_component)) != 15
      || type_class(param_type(get_component, 0)) != entity_type || !byref(param_type(get_component, 0))
      || kind(param_type(get_component, 1)) != 11 || byref(param_type(get_component, 1))
      || !(flags(get_material, nullptr) & 0x10) || kind(param_type(get_material, 0)) != 9
      || type_class(return_type(get_material)) != class_from_name(FindImage("UnityEngine.CoreModule.dll"), "UnityEngine", "Material")
      || !compatibility::ExecutableTarget(module, NativePointer(get_component)))
    throw std::runtime_error("ECS material method signature mismatch");
  uint32_t alignment = 0;
  const size_t header = header_size();
  const int stride = value_size(renderer_type, &alignment);
  auto handle_field = class_get_field_from_name(renderer_type, "materialHandle");
  auto geometry_field = class_get_field_from_name(renderer_type, "geometryHandle");
  auto submesh_field = class_get_field_from_name(renderer_type, "meshSubIndex");
  if (header < 16 || header > 128 || stride < 4 || stride > 256 || !handle_field
      || kind(field_type(handle_field)) != 9 || field_offset(handle_field) < header
      || field_offset(handle_field) - header + sizeof(uint32_t) > static_cast<size_t>(stride)
      || !geometry_field || kind(field_type(geometry_field)) != 9 || field_offset(geometry_field) < header
      || field_offset(geometry_field) - header + sizeof(uint32_t) > static_cast<size_t>(stride)
      || !submesh_field || kind(field_type(submesh_field)) != 5 || field_offset(submesh_field) < header
      || field_offset(submesh_field) - header + sizeof(uint8_t) > static_cast<size_t>(stride))
    throw std::runtime_error("ECS renderer layout mismatch");
  const size_t handle_offset = field_offset(handle_field) - header;
  for (const char* manager_name : {"GetRendererEntityManager", "GetGameplayEntityManager", "GetEntityManager"}) {
  movement::Root manager(movement::Call(freecam::look::Method(manager_type, manager_name, 17, true)));
  if (!manager.Get() || object_class(manager.Get()) != manager_type)
    throw std::runtime_error("ECS manager unavailable");
  void* entity_args[]{object_unbox(entity)};
  const bool exists = movement::Value<bool>(has_entity, object_unbox(manager.Get()), entity_args);
  Log(reshade::log::level::info, (std::string("Native lens probe: ") + manager_name + " has entity=" + (exists ? "yes" : "no")).c_str());
  if (!exists) continue;
  const uint64_t component_mask = movement::Value<uint64_t>(get_mask, object_unbox(manager.Get()), entity_args);
  Log(reshade::log::level::info, ("Lens renderer component mask=" + std::to_string(component_mask)).c_str());
  // Record the actual instance matrix for later comparison with GPU per-draw
  // data. Bounds centers are not object origins and cannot identify a draw.
  do {
    const char* component_name = "CommonInstanceDataComponent";
    auto component_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", component_name);
    auto base_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", "PerDrawBaseData");
    auto base_field = component_type ? class_get_field_from_name(component_type, "baseData") : nullptr;
    auto matrix_field = base_type ? class_get_field_from_name(base_type, "objectToWorld") : nullptr;
    const int size = component_type ? value_size(component_type, &alignment) : 0;
    if (size <= 0 || size > 8192 || !base_field || !matrix_field
        || type_class(field_type(base_field)) != base_type
        || type_class(field_type(matrix_field)) != class_from_name(FindImage("UnityEngine.CoreModule.dll"), "UnityEngine", "Matrix4x4")
        || value_size(type_class(field_type(matrix_field)), &alignment) != 64
        || field_offset(base_field) < header || field_offset(matrix_field) < header)
      throw std::runtime_error("ECS instance matrix layout mismatch");
    const size_t offset = field_offset(base_field) + field_offset(matrix_field) - 2 * header;
    if (offset + 64 > static_cast<size_t>(size)) throw std::runtime_error("ECS instance matrix exceeds component");
    std::vector<uint8_t> snapshot(size, 0);
    movement::Root empty(box(component_type, snapshot.data()));
    if (!empty.Get()) throw std::runtime_error("ECS instance component boxing failed");
    const int id = movement::Value<int32_t>(freecam::look::Method(component_type, "get_id", 8), object_unbox(empty.Get()));
    if (id < 0 || id >= 64) throw std::runtime_error("ECS instance component exceeds low mask");
    if (!(component_mask & (uint64_t{1} << id))) break;
    using GetComponent = void* (*)(void*, void*, uint64_t, Il2CppMethod);
    void* pointer = reinterpret_cast<GetComponent>(NativePointer(get_component))(
        object_unbox(manager.Get()), object_unbox(entity), uint64_t{1} << id, get_component);
    SIZE_T copied = 0;
    if (!pointer || !ReadProcessMemory(GetCurrentProcess(), static_cast<const uint8_t*>(pointer) + offset,
                                      snapshot.data() + offset, 64, &copied)
        || copied != 64) throw std::runtime_error("ECS instance snapshot unavailable");
    std::string line = std::string("Lens instance matrix ") + component_name + " column-major=";
    for (size_t i = 0; i < 16; ++i) {
      const float value = Read<float>(snapshot.data(), offset + i * sizeof(float));
      if (!std::isfinite(value)) throw std::runtime_error("ECS instance matrix is non-finite");
      line += (i ? "," : "") + std::to_string(value);
    }
    Log(reshade::log::level::info, line.c_str());
  } while (false);
  size_t found = 0;
  for (int capacity : {1, 2, 4, 8, 16}) {
    const std::string name = "RenderObjectK" + std::to_string(capacity) + "Component";
    auto component_type = class_from_name(image, "UnityEngine.HyperGryph.ECS", name.c_str());
    if (!component_type) throw std::runtime_error("ECS render component unavailable");
    const int size = value_size(component_type, &alignment);
    auto count_field = class_get_field_from_name(component_type, "count");
    auto renderers_field = class_get_field_from_name(component_type, "renderers");
    if (size <= 0 || size > 8192 || !count_field || !renderers_field
        || kind(field_type(count_field)) != 8
        || field_offset(count_field) < header || field_offset(renderers_field) < header
        || field_offset(count_field) - header + sizeof(int32_t) > static_cast<size_t>(size)
        || field_offset(renderers_field) - header + capacity * stride > static_cast<size_t>(size))
      throw std::runtime_error("ECS render component layout mismatch");
    std::vector<uint8_t> snapshot(size, 0);
    movement::Root empty(box(component_type, snapshot.data()));
    if (!empty.Get()) throw std::runtime_error("ECS component boxing failed");
    const int id = movement::Value<int32_t>(freecam::look::Method(component_type, "get_id", 8), object_unbox(empty.Get()));
    if (id < 0 || id >= 64) throw std::runtime_error("ECS component exceeds low mask");
    if (!(component_mask & (uint64_t{1} << id))) continue;
    if (!movement::Value<bool>(has_entity, object_unbox(manager.Get()), entity_args)) return;
    using GetComponent = void* (*)(void*, void*, uint64_t, Il2CppMethod);
    void* pointer = reinterpret_cast<GetComponent>(NativePointer(get_component))(
        object_unbox(manager.Get()), object_unbox(entity), uint64_t{1} << id, get_component);
    if (!pointer) continue;
    SIZE_T copied = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), pointer, snapshot.data(), snapshot.size(), &copied)
        || copied != snapshot.size()) throw std::runtime_error("ECS component snapshot unavailable");
    const int count = Read<int32_t>(snapshot.data(), field_offset(count_field) - header);
    if (count < 0 || count > capacity) throw std::runtime_error("ECS renderer count out of bounds");
    Log(reshade::log::level::info, ("Native lens probe: " + name + " renderers=" + std::to_string(count)).c_str());
    for (int i = 0; i < count; ++i) {
      uint32_t handle = Read<uint32_t>(snapshot.data(), field_offset(renderers_field) - header + i * stride + handle_offset);
      const auto offset = field_offset(renderers_field) - header + i * stride;
      const auto geometry = Read<uint32_t>(snapshot.data(), offset + field_offset(geometry_field) - header);
      if (geometry_candidates.size() < 512 && std::find(geometry_candidates.begin(), geometry_candidates.end(), geometry) == geometry_candidates.end())
        geometry_candidates.push_back(geometry);
      Log(reshade::log::level::info, ("Lens renderer identity: geometry="
          + std::to_string(Read<uint32_t>(snapshot.data(), offset + field_offset(geometry_field) - header))
          + " submesh=" + std::to_string(Read<uint8_t>(snapshot.data(), offset + field_offset(submesh_field) - header))
          + " material=" + std::to_string(handle)).c_str());
      void* args[]{&handle};
      movement::Root material(movement::Call(get_material, nullptr, args));
      if (material.Get() && movement::Alive(material.Get())) {
        inspect_material(nullptr, material.Get());
        ++found;
        movement::Root name(movement::Call(name_method, material.Get()));
        if (name.Get() && string_length(name.Get()) > 0 && string_length(name.Get()) <= 512
            && std::wstring(string_chars(name.Get()), string_length(name.Get())).find(L"roof") != std::wstring::npos
            && geometry_readback::candidates.size() < 2
            && std::find(geometry_readback::candidates.begin(), geometry_readback::candidates.end(), geometry) == geometry_readback::candidates.end())
          geometry_readback::candidates.push_back(geometry);
      }
    }
  }
  Log(reshade::log::level::info, ("Native lens probe: ECS materials=" + std::to_string(found)).c_str());
  }
}
}
