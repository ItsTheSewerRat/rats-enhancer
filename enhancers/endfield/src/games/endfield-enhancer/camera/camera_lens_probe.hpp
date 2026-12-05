#pragma once
#include "camera_lens_readback.hpp"
#include "camera_lens_ecs.hpp"
#include "camera_lens_spatial.hpp"
// Temporary, explicitly requested native-material inspection; no material writes.
namespace lens_probe {
inline std::atomic_bool requested{false};
inline void Inspect(Vec3 camera, Vec3 target, void* character_transform) {
  if (!requested.exchange(false)) return;
  if (geometry_readback::active.load(std::memory_order_acquire)) {
    Log(reshade::log::level::warning, "Lens geometry capture already pending");
    return;
  }
  geometry_candidates.clear();
  geometry_readback::candidates.clear();
  try {
    const auto module = GetModuleHandleW(L"GameAssembly.dll");
    const auto core = FindImage("UnityEngine.CoreModule.dll");
    const auto physics = FindImage("UnityEngine.PhysicsModule.dll");
    uint32_t (*header_size)() = nullptr;
    int32_t (*value_size)(void*, uint32_t*) = nullptr;
    int32_t (*element_size)(void*) = nullptr;
    void (*class_init)(void*) = nullptr;
    const void* (*param_type)(Il2CppMethod, uint32_t) = nullptr;
    void* (*type_class)(const void*) = nullptr;
    if (!ResolveExport(module, "il2cpp_array_object_header_size", &header_size)
        || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
        || !ResolveExport(module, "il2cpp_array_element_size", &element_size)
        || !ResolveExport(module, "il2cpp_runtime_class_init", &class_init)
        || !ResolveExport(module, "il2cpp_method_get_param", &param_type)
        || !ResolveExport(module, "il2cpp_class_from_type", &type_class)) throw std::runtime_error("inspection metadata unavailable");
    const size_t header = header_size();
    if (header < 16 || header > 128 || header % sizeof(void*)) throw std::runtime_error("invalid array header");
    auto ray = FindMethod(physics, "UnityEngine", "Physics", "RaycastAll", 5);
    auto hit_type = class_from_name(physics, "UnityEngine", "RaycastHit");
    uint32_t alignment = 0;
    const int hit_size = hit_type ? value_size(hit_type, &alignment) : 0;
    if (!ray || hit_size < 16 || hit_size > 128
        || type_class(param_type(ray, 0)) != class_from_name(core, "UnityEngine", "Vector3")
        || type_class(param_type(ray, 1)) != class_from_name(core, "UnityEngine", "Vector3")) throw std::runtime_error("raycast signature unavailable");
    const Vec3 delta = target + camera * -1.f;
    float length = std::hypot(delta.x, delta.y, delta.z);
    if (!Finite(camera) || !Finite(target) || length < .01f) throw std::runtime_error("invalid ray");
    Vec3 direction = delta * (1.f / length);
    int mask = ~0, triggers = 1;
    void* args[]{&camera, &direction, &length, &mask, &triggers};
    movement::Root hits(movement::Call(ray, nullptr, args));
    if (!hits.Get() || element_size(object_class(hits.Get())) != hit_size) throw std::runtime_error("raycast array mismatch");
    const size_t count = motion::array_length(hits.Get());
    if (count > 128) throw std::runtime_error("too many raycast hits");
    const auto collider = FindMethod(physics, "UnityEngine", "RaycastHit", "get_collider", 0);
    const auto is_ecs = freecam::look::Method(hit_type, "get_IsECSCollider", 2);
    const auto ecs_id = freecam::look::Method(hit_type, "get_ecsId", 8);
    const auto ecs_version = freecam::look::Method(hit_type, "get_ecsVersion", 9);
    const auto hit_distance = freecam::look::Method(hit_type, "get_distance", 12);
    const auto component_index = freecam::look::Method(hit_type, "get_componentIndex", 8);
    const auto get_go = FindMethod(core, "UnityEngine", "Component", "get_gameObject", 0);
    const auto components = FindComponentsInChildren(core);
    const auto materials = FindMethod(core, "UnityEngine", "Renderer", "get_sharedMaterials", 0);
    const auto shader = FindMethod(core, "UnityEngine", "Material", "get_shader", 0);
    const auto child_of = FindMethod(core, "UnityEngine", "Transform", "IsChildOf", 1);
    auto material_type = class_from_name(core, "UnityEngine", "Material");
    Il2CppMethod has_property = nullptr;
    void* iterator = nullptr;
    // Select the integer overload; the string overload has the same arity.
    void* (*next_method)(void*, void**) = nullptr;
    const char* (*method_name)(Il2CppMethod) = nullptr;
    uint32_t (*param_count)(Il2CppMethod) = nullptr;
    if (!ResolveExport(module, "il2cpp_class_get_methods", &next_method)
        || !ResolveExport(module, "il2cpp_method_get_name", &method_name)
        || !ResolveExport(module, "il2cpp_method_get_param_count", &param_count)) throw std::runtime_error("material metadata unavailable");
    while (auto method = next_method(material_type, &iterator)) {
      if (std::strcmp(method_name(method), "HasProperty") || param_count(method) != 1
          || type_class(param_type(method, 0)) != class_from_name(FindImage("mscorlib.dll"), "System", "Int32")) continue;
      if (has_property) throw std::runtime_error("ambiguous material method");
      has_property = method;
    }
    auto dissolve = class_from_name(FindImage("Gameplay.Beyond.dll"), "Beyond.Gameplay.View", "EntityVFXDissolveController");
    if (!collider || !get_go || !components || !materials || !shader || !has_property || !dissolve || !child_of) throw std::runtime_error("inspection method unavailable");
    class_init(dissolve);
    const char* names[]{"s_DissolveTex", "s_DissolveTex_ST", "s_DissolveEdgeSharp", "s_DissolveUseViewUV", "s_DissolveUVSet", "s_DissolveScheduleOffset"};
    std::array<int, 6> ids{};
    for (size_t i = 0; i < ids.size(); ++i) {
      auto field = class_get_field_from_name(dissolve, names[i]);
      if (!field) throw std::runtime_error("dissolve property unavailable");
      static_get(field, &ids[i]);
    }
    auto string_text = [](void* name) {
      if (!name || string_length(name) < 0 || string_length(name) > 512) return std::string("?");
      std::wstring wide(string_chars(name), string_length(name));
      const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
      std::string result(size, 0);
      WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), result.data(), size, nullptr, nullptr);
      return result;
    };
    auto text = [&](void* object) { return string_text(object ? Invoke(name_method, object) : nullptr); };
    std::vector<std::string> inspected_shaders;
    auto inspect_material = [&](void* renderer, void* mat) {
      if (!mat) return;
      movement::Root sh(movement::Call(shader, mat));
      std::string line = "Native lens probe: renderer=" + text(renderer) + " material=" + text(mat) + " shader=" + text(sh.Get()) + " properties=";
      for (size_t n = 0; n < ids.size(); ++n) {
        void* property_args[]{&ids[n]};
        line += std::string(names[n]) + ":" + (movement::Value<bool>(has_property, mat, property_args) ? "yes " : "no ");
      }
      Log(reshade::log::level::info, line.c_str());
      const std::string shader_name = text(sh.Get());
      if ((shader_name == "HGRP/Lit" || shader_name == "HGRP/LitHLOD" || shader_name == "HGRP/LitTransparent")
          && std::find(inspected_shaders.begin(), inspected_shaders.end(), shader_name) == inspected_shaders.end()) {
        inspected_shaders.push_back(shader_name);
        // These managed wrappers are stripped, but the named Unity bindings
        // remain registered. Their object/index ABI was checked offline.
        void* (*icall)(const char*) = nullptr;
        if (!ResolveExport(module, "il2cpp_resolve_icall", &icall)) throw std::runtime_error("shader binding resolver unavailable");
        auto property_count = reinterpret_cast<int32_t (*)(void*)>(icall("UnityEngine.Shader::GetPropertyCount"));
        auto property_name = reinterpret_cast<void* (*)(void*, int32_t)>(icall("UnityEngine.Shader::GetPropertyName"));
        const auto unity_module = GetModuleHandleW(L"UnityPlayer.dll");
        if (!property_count || !property_name
            || !compatibility::ExecutableTarget(unity_module, reinterpret_cast<void*>(property_count))
            || !compatibility::ExecutableTarget(unity_module, reinterpret_cast<void*>(property_name)))
          throw std::runtime_error("named shader introspection bindings unavailable");
        const int count = property_count(sh.Get());
        if (count < 0 || count > 512) throw std::runtime_error("shader property count out of bounds");
        std::string properties = "Native lens probe: shader properties " + shader_name + ":";
        for (int i = 0; i < count; ++i) {
          movement::Root property(property_name(sh.Get(), i));
          if (!property.Get() || object_class(property.Get()) != class_from_name(FindImage("mscorlib.dll"), "System", "String"))
            throw std::runtime_error("shader property name type mismatch");
          properties += " " + string_text(property.Get());
        }
        Log(reshade::log::level::info, properties.c_str());
        // Query support, not the currently enabled state. This does not enable
        // keywords or change a material/global mask.
        auto keyword_type = class_from_name(core, "UnityEngine.Rendering", "LocalKeyword");
        auto keyword_count = FindUniqueMethod(keyword_type, "GetShaderKeywordCount", 1);
        auto keyword_index = FindUniqueMethod(keyword_type, "GetShaderKeywordIndex", 2);
        const void* (*return_type)(Il2CppMethod) = nullptr;
        uint32_t (*method_flags)(Il2CppMethod, uint32_t*) = nullptr;
        if (!ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
            || !ResolveExport(module, "il2cpp_method_get_flags", &method_flags)
            || !keyword_count || !keyword_index)
          throw std::runtime_error("shader keyword metadata unavailable");
        auto string_type = class_from_name(FindImage("mscorlib.dll"), "System", "String");
        auto uint_type = class_from_name(FindImage("mscorlib.dll"), "System", "UInt32");
        for (auto method : {keyword_count, keyword_index}) {
          if (!(method_flags(method, nullptr) & 0x10)
              || type_class(return_type(method)) != uint_type
              || type_class(param_type(method, 0)) != class_from_name(core, "UnityEngine", "Shader"))
            throw std::runtime_error("shader keyword signature mismatch");
        }
        if (type_class(param_type(keyword_index, 1)) != string_type)
          throw std::runtime_error("shader keyword name signature mismatch");
        const auto render_pipeline = FindImage("HG.RenderPipelines.Runtime.dll");
        auto keywords = render_pipeline ? class_from_name(render_pipeline, "HG.Rendering.Runtime", "HGShaderKeyWords") : nullptr;
        auto mask_keyword_field = keywords ? class_get_field_from_name(keywords, "s_EnableFoliageOccluderMask") : nullptr;
        if (!mask_keyword_field) throw std::runtime_error("native foliage keyword unavailable");
        class_init(keywords);
        void* mask_keyword = nullptr;
        static_get(mask_keyword_field, &mask_keyword);
        movement::Root rooted_keyword(mask_keyword);
        if (!rooted_keyword.Get() || object_class(rooted_keyword.Get()) != string_type)
          throw std::runtime_error("native foliage keyword type mismatch");
        void* keyword_args[]{sh.Get(), rooted_keyword.Get()};
        const uint32_t total_keywords = movement::Value<uint32_t>(keyword_count, nullptr, keyword_args);
        if (total_keywords > 4096) throw std::runtime_error("shader keyword count out of bounds");
        const uint32_t index = movement::Value<uint32_t>(keyword_index, nullptr, keyword_args);
        Log(reshade::log::level::info, ("Native lens probe: shader keyword " + shader_name + " "
            + string_text(rooted_keyword.Get()) + " declared=" + (index < total_keywords ? "yes" : "no")
            + " index=" + std::to_string(index) + " count=" + std::to_string(total_keywords)
            + "; read-only capability query, not proof of circular clipping").c_str());
      }

    };
    auto inspect_materials = [&](void* renderer, void* material_array) {
      movement::Root mats(material_array);
      if (!mats.Get()) return;
      if (element_size(object_class(mats.Get())) != sizeof(void*)) throw std::runtime_error("material array mismatch");
      const auto slots = motion::array_length(mats.Get());
      if (slots > 32) throw std::runtime_error("too many material slots");
      for (size_t k = 0; k < slots; ++k)
        inspect_material(renderer, Read<void*>(mats.Get(), header + k * sizeof(void*)));
    };
    Log(reshade::log::level::info, ("Native lens probe: ray hits=" + std::to_string(count)).c_str());
    movement::Root renderer_type(motion::type_object(motion::class_type(class_from_name(core, "UnityEngine", "Renderer"))));
    std::vector<void*> visited;
    std::vector<uint64_t> scenery_entities;
    size_t ecs_count = 0, missing_colliders = 0;
    for (size_t i = 0; i < count; ++i) {
      void* hit_value = static_cast<uint8_t*>(hits.Get()) + header + i * hit_size;
      if (movement::Value<bool>(is_ecs, hit_value)) {
        ++ecs_count;
        Log(reshade::log::level::info, ("Native lens probe: ECS scenery hit id="
            + std::to_string(movement::Value<int32_t>(ecs_id, hit_value))
            + " version=" + std::to_string(movement::Value<uint32_t>(ecs_version, hit_value))
            + " component=" + std::to_string(movement::Value<int32_t>(component_index, hit_value))
            + " distance=" + std::to_string(movement::Value<float>(hit_distance, hit_value))).c_str());
        const auto graphics = FindImage("UnityEngine.HGGraphicsModule.dll");
        if (!graphics) throw std::runtime_error("scenery graphics module unavailable");
        auto proxy_type = class_from_name(physics, "UnityEngine", "ECSColliderResultProxy");
        auto entity_type = class_from_name(graphics, "UnityEngine.HyperGryph.ECS", "Entity");
        movement::Root proxy(movement::Call(freecam::look::Method(hit_type, "get_colliderProxy", 17), hit_value));
        if (!proxy.Get() || object_class(proxy.Get()) != proxy_type
            || !movement::Value<bool>(freecam::look::Method(proxy_type, "IsValid", 2), object_unbox(proxy.Get()))) continue;
        movement::Root entity(movement::Call(freecam::look::Method(proxy_type, "get_colliderEntity", 17), object_unbox(proxy.Get())));
        if (!entity.Get() || object_class(entity.Get()) != entity_type
            || !movement::Value<bool>(freecam::look::Method(entity_type, "Valid", 2), object_unbox(entity.Get()))) continue;
        const auto id = movement::Value<uint64_t>(freecam::look::Method(entity_type, "get_id", 11), object_unbox(entity.Get()));
        if (std::find(scenery_entities.begin(), scenery_entities.end(), id) == scenery_entities.end()) {
          scenery_entities.push_back(id);
          InspectEcs(entity.Get(), inspect_material);
        }
        Log(reshade::log::level::info, ("Native lens probe: collision entity=" + std::to_string(id)).c_str());
        continue;
      }
      movement::Root hit(movement::Call(collider, hit_value));
      if (!hit.Get()) { ++missing_colliders; continue; }
      movement::Root transform(movement::Call(movement::component_transform, hit.Get()));
      void* child_args[]{character_transform};
      if (character_transform && transform.Get()
          && movement::Value<bool>(child_of, transform.Get(), child_args)) {
        Log(reshade::log::level::info, ("Native lens probe: character collider skipped=" + text(hit.Get())).c_str());
        continue;
      }
      Log(reshade::log::level::info, ("Native lens probe: collider=" + text(hit.Get())).c_str());
      for (int parent = 0; parent < 6 && transform.Get(); ++parent) {
        movement::Root go(movement::Call(get_go, transform.Get()));
        bool inactive = false;
        void* component_args[]{renderer_type.Get(), &inactive};
        movement::Root renderers(movement::Call(components, go.Get(), component_args));
        const auto size = renderers.Get() ? motion::array_length(renderers.Get()) : 0;
        Log(reshade::log::level::info, ("Native lens probe: ancestor=" + text(go.Get())
            + " depth=" + std::to_string(parent) + " renderers=" + std::to_string(size)).c_str());
        if (size > 64) break;
        for (size_t j = 0; j < size; ++j) {
          void* renderer = Read<void*>(renderers.Get(), header + j * sizeof(void*));
          if (!renderer || std::find(visited.begin(), visited.end(), renderer) != visited.end()) continue;
          movement::Root renderer_transform(movement::Call(movement::component_transform, renderer));
          if (character_transform && renderer_transform.Get()
              && movement::Value<bool>(child_of, renderer_transform.Get(), child_args)) continue;
          visited.push_back(renderer);
          inspect_materials(renderer, movement::Call(materials, renderer));
        }
        if (size) break;
        transform = movement::Root(movement::Call(movement::parent_transform, transform.Get()));
      }
    }
    InspectSpatial(camera, target, inspect_material);
    InspectGeometryMeshes();
    Log(reshade::log::level::info, ("Native lens probe: inspected renderers=" + std::to_string(visited.size())
        + " ECS hits=" + std::to_string(ecs_count) + " unresolved ordinary colliders=" + std::to_string(missing_colliders)
        + "; no material changes applied").c_str());
  } catch (const std::exception& error) {
    Log(reshade::log::level::warning, (std::string("Native lens probe: ") + error.what()).c_str());
  }
}
}
