#pragma once

// Read the conversation virtual camera before the brain's outgoing-camera blend.
// Do not advance its simulation or alter the game's transition timing.
inline bool ConversationPose(void* controller, FreeCameraView* view, float* fov) {
  try {
    movement::Root camera(movement::Call(freecam::look::Method(object_class(controller), "get_virtualCamera", 0), controller));
    if (!camera.Get() || !movement::Alive(camera.Get())) return false;
    movement::Root state(movement::Call(freecam::look::Method(object_class(camera.Get()), "get_State", 17), camera.Get()));
    if (!state.Get()) return false;
    auto type = object_class(state.Get());
    const HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
    void* (*field_object)(void*, void*) = nullptr;
    const void* (*result_type)(Il2CppMethod) = nullptr;
    void* (*type_class)(const void*) = nullptr;
    int32_t (*value_size)(void*, uint32_t*) = nullptr;
    if (!ResolveExport(module, "il2cpp_field_get_value_object", &field_object)
        || !ResolveExport(module, "il2cpp_method_get_return_type", &result_type)
        || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
        || !ResolveExport(module, "il2cpp_class_value_size", &value_size)) return false;
    const auto position = freecam::look::Method(type, "get_FinalPosition", 17);
    const auto rotation = freecam::look::Method(type, "get_FinalOrientation", 17);
    uint32_t alignment = 0;
    if (value_size(type_class(result_type(position)), &alignment) != sizeof(Vec3)
        || value_size(type_class(result_type(rotation)), &alignment) != sizeof(Quat)) return false;
    auto lens_field = class_get_field_from_name(type, "Lens");
    if (!lens_field) return false;
    movement::Root lens(field_object(lens_field, state.Get()));
    if (!lens.Get()) return false;
    auto fov_field = class_get_field_from_name(object_class(lens.Get()), "FieldOfView");
    if (!fov_field) return false;
    movement::Root boxed_fov(field_object(fov_field, lens.Get()));
    if (!boxed_fov.Get() || object_class(boxed_fov.Get()) != class_from_name(FindImage("mscorlib.dll"), "System", "Single")) return false;
    const FreeCameraView target{movement::Value<Vec3>(position, object_unbox(state.Get())),
                                movement::Value<Quat>(rotation, object_unbox(state.Get()))};
    const float target_fov = *static_cast<float*>(object_unbox(boxed_fov.Get()));
    if (!Finite(target.position) || !Unit(target.rotation) || !std::isfinite(target_fov) || target_fov <= 0 || target_fov >= 180) return false;
    *view = target; *fov = target_fov;
    return true;
  } catch (...) {
    return false;
  }
}
