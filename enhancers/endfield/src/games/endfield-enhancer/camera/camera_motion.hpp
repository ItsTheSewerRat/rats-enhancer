#pragma once

namespace motion {
using CameraTick = void (*)(void*, float, MethodInfo*);
inline Il2CppMethod get_blackboard = nullptr;
inline CameraTick tail_tick = nullptr, input_tick = nullptr;
inline Il2CppMethod output_camera, frame_number, get_components, get_bones, get_mesh, get_bindposes;
inline Il2CppMethod set_view_matrix, reset_view_matrix;
inline void* skin_class = nullptr;
inline const void* (*class_type)(void*) = nullptr;
inline void* (*type_object)(const void*) = nullptr;
inline uintptr_t (*array_length)(void*) = nullptr;
inline void (*set_position)(void*, const Vec3*) = nullptr;
inline void (*set_rotation)(void*, const Quat*) = nullptr;
inline uint32_t camera_root = 0, body_root = 0;
inline int captured_frame = -1;
inline bool keep_direction = false, head_axes = false, body_axes = false, tried_axes = false;
inline Quat input_view{0, 0, 0, 1};
inline bool isometric_capture = false;
inline FreeCameraView isometric_render{};
inline FreeCameraView rendered_view{};
inline bool rendered_view_valid = false;
inline Quat animation_offset{0, 0, 0, 1};
inline bool wrote_view = false;
inline bool wrote_isometric_rotation = false;
inline double motion_time = 0;
inline int motion_frame = -1;
inline Quat frame_start_offset{0, 0, 0, 1};
inline Quat rotation_lag{0, 0, 0, 1}, frame_start_rotation_lag{0, 0, 0, 1};
inline float frame_alpha = 0.f, frame_lag_weight = 0.f;
inline bool interaction_aligned = false;
inline Vec3 head_forward{}, head_up{}, body_forward{}, body_up{};
inline Il2CppMethod get_lens_occlusion = nullptr, set_lens_occlusion = nullptr;
inline bool lens_occlusion_owned = false;

inline bool RestoreLensOcclusion() {
  if (!lens_occlusion_owned) return true;
  try {
    void* camera = camera_root ? gc_target(camera_root) : nullptr;
    if (movement::Alive(camera) && !movement::Value<bool>(get_lens_occlusion, camera)) {
      bool enabled = true;
      void* args[]{&enabled};
      movement::Call(set_lens_occlusion, camera, args);
      if (!movement::Value<bool>(get_lens_occlusion, camera)) return false;
    }
    lens_occlusion_owned = false;
    return true;
  } catch (...) {
    return false;
  }
}

inline void RestoreControlView() {
  if (!wrote_view) return;
  if (!camera_root) return;
  void* camera = gc_target(camera_root);
  if (wrote_isometric_rotation) {
    void* transform = Invoke(movement::component_transform, camera);
    if (!transform) return;
    set_rotation(transform, &input_view);
    wrote_isometric_rotation = false;
  }
  Invoke(reset_view_matrix, camera);
  wrote_view = false;
}

inline void Reset() {
  if (!native_obstruction::Release()) return;
  if (!RestoreLensOcclusion()) return;
  RestoreControlView();
  if (camera_root) gc_free(camera_root);
  if (body_root) gc_free(body_root);
  camera_root = body_root = 0;
  captured_frame = -1;
  rendered_view_valid = false;
  head_axes = body_axes = tried_axes = false;
  animation_offset = rotation_lag = {0, 0, 0, 1};
  motion_time = 0;
  motion_frame = -1;
  interaction_aligned = false;
}

#include "./camera_interaction.hpp"

inline void Capture(void* brain, bool active, bool preserve_direction, const Quat& control_view, const FreeCameraView* isometric_view = nullptr) {
  if (!RestoreLensOcclusion()) return;
  isometric_capture = isometric_view != nullptr;
  if (isometric_view) isometric_render = *isometric_view;
  captured_frame = -1;
  if (!active) { rendered_view_valid = false; return; }
  void* camera = Invoke(output_camera, brain);
  void* frame = Invoke(frame_number, nullptr);
  if (!camera || !frame) return;
  if (!camera_root || gc_target(camera_root) != camera) {
    if (!RestoreLensOcclusion()) return;
    RestoreControlView();
    if (camera_root) gc_free(camera_root);
    camera_root = gc_new(camera, false);
  }
  if (!camera_root) return;


  input_view = control_view;
  if (!Unit(input_view)) return;
  captured_frame = *static_cast<int*>(object_unbox(frame));
  keep_direction = preserve_direction;
}

inline void ResolveAxes() {
  tried_axes = true;
  using movement::Root;
  Root ancestor(Invoke(movement::parent_transform, gc_target(head_root)));
  for (int depth = 0; ancestor.Get() && depth < 8; ++depth) {
    void* name = Invoke(name_method, ancestor.Get());
    std::wstring token;
    if (name && string_length(name) > 0 && string_length(name) < 256) {
      token.assign(string_chars(name), string_length(name));
      std::transform(token.begin(), token.end(), token.begin(), [](wchar_t c) { return std::towlower(c); });
    }
    if (token.find(L"spine") != std::wstring::npos || token == L"chest") {
      body_root = gc_new(ancestor.Get(), false);
      break;
    }
    ancestor = Root(Invoke(movement::parent_transform, ancestor.Get()));
  }
  Root type(type_object(class_type(skin_class)));
  bool inactive = true;
  void* args[]{type.Get(), &inactive};
  Root renderers(type.Get() ? Invoke(get_components, gc_target(model_root), args) : nullptr);
  Root model_transform(Invoke(transform_method, gc_target(model_root)));
  if (!renderers.Get() || !model_transform.Get()) return;
  const Quat model_rotation = movement::Value<Quat>(movement::world_rotation, model_transform.Get());
  for (uintptr_t i = 0; i < std::min<uintptr_t>(array_length(renderers.Get()), 256) && !(head_axes && body_axes); ++i) {
    Root renderer(Read<void*>(renderers.Get(), 0x20 + i * sizeof(void*)));
    if (!renderer.Get()) continue;
    Root bones(Invoke(get_bones, renderer.Get()));
    Root mesh(Invoke(get_mesh, renderer.Get()));
    Root poses(mesh.Get() ? Invoke(get_bindposes, mesh.Get()) : nullptr);
    Root transform(Invoke(movement::component_transform, renderer.Get()));
    if (!bones.Get() || !poses.Get() || !transform.Get()) continue;
    const uintptr_t count = array_length(bones.Get());
    if (count > 512 || count != array_length(poses.Get())) continue;
    const Quat r = movement::Value<Quat>(movement::world_rotation, transform.Get());
    if (!Unit(r) || !Unit(model_rotation)) continue;
    const Quat model_to_mesh = Quat{-r.x, -r.y, -r.z, r.w} * model_rotation;
    for (uintptr_t j = 0; j < count; ++j) {
      void* bone = Read<void*>(bones.Get(), 0x20 + j * sizeof(void*));
      const bool head = bone == gc_target(head_root);
      const bool body = body_root && bone == gc_target(body_root);
      if ((!head || head_axes) && (!body || body_axes)) continue;
      const auto bind = Read<std::array<float, 16>>(poses.Get(), 0x20 + j * 64);
      const auto direction = [&](Vec3 v) {
        v = Rotate(model_to_mesh, v);
        return Vec3{bind[0] * v.x + bind[4] * v.y + bind[8] * v.z,
                    bind[1] * v.x + bind[5] * v.y + bind[9] * v.z,
                    bind[2] * v.x + bind[6] * v.y + bind[10] * v.z};
      };
      const Vec3 forward = direction({0, 0, 1}), up = direction({0, 1, 0});
      Quat check{};
      if (!FacingRotation(forward, up, &check)) continue;
      if (head) {
        head_forward = forward;
        head_up = up;
        head_axes = true;
      }
      if (body) {
        body_forward = forward;
        body_up = up;
        body_axes = true;
      }
    }
  }
}

inline void ApplyView(void* camera, const Vec3& position, const Quat& view) {
  const Vec3 forward = Rotate(view, {0, 0, 1});
    void* transform = Invoke(movement::component_transform, camera);
    if (!transform || !Unit(view) || !Finite(position)) return;
    set_position(transform, &position);
    // Rendering/culling consumers must see the same tilted isometric camera as
    // the view matrix. Restore horizontal controls before the next input tick.
    // First-person animation still keeps its independent control orientation.
    set_rotation(transform, isometric_capture ? &view : &input_view);
    wrote_isometric_rotation = isometric_capture;
    const Vec3 right = Rotate(view, {1, 0, 0}), up = Rotate(view, {0, 1, 0});
    // Unity matrices are column-major, with negative Z forward in camera space.
    std::array<float, 16> matrix{
        right.x, up.x, -forward.x, 0,
        right.y, up.y, -forward.y, 0,
        right.z, up.z, -forward.z, 0,
        -(right.x * position.x + right.y * position.y + right.z * position.z),
        -(up.x * position.x + up.y * position.y + up.z * position.z),
        forward.x * position.x + forward.y * position.y + forward.z * position.z, 1};
    void* args[]{matrix.data()};
    movement::Call(set_view_matrix, camera, args);
    wrote_view = true;
    rendered_view = {position, view};
    rendered_view_valid = true;
}

inline void Apply(void* camera) {
  if (!camera_root || gc_target(camera_root) != camera || captured_frame < 0) return;
  const Values v = ReadValues();
  if ((!v.first_person && !v.isometric) || !Context(v)) return;
  void* frame = Invoke(frame_number, nullptr);
  if (!frame || *static_cast<int*>(object_unbox(frame)) != captured_frame) return;
  try {
    if (isometric_capture) {
      if (v.isometric) ApplyView(camera, isometric_render.position, isometric_render.rotation);
      return;
    }
    void* head = head_root ? gc_target(head_root) : nullptr;
    if (!movement::Alive(head)) return;
    Vec3 eyes{};
    position_injected(head, &eyes);
    if (!Finite(eyes)) return;
    if (!keep_direction && (v.body_facing || v.head_facing || v.realism) && !tried_axes) ResolveAxes();
    bool full_motion = false;
    Quat offset{0, 0, 0, 1};
    const bool use_head = v.head_facing || v.realism;
    if (!keep_direction && (use_head ? head_axes : v.body_facing && body_axes)) {
      const Quat bone = movement::Value<Quat>(movement::world_rotation, use_head ? head : gc_target(body_root));
      Quat facing{};
      if (Unit(bone) && FacingRotation(Rotate(bone, use_head ? head_forward : body_forward), Rotate(bone, use_head ? head_up : body_up), &facing)) {
        // Sample the reference from the same hierarchy as the tracked bone.
        // held_yaw is a control target, which need not match the evaluated pose
        // during animation updates. Subtracting it leaks root turns into tracking.
        void* reference = movement::attached ? movement::visual_transform.Get()
                                            : Invoke(transform_method, gc_target(model_root));
        const Quat reference_rotation = movement::Value<Quat>(movement::world_rotation, reference);
        if (!Unit(reference_rotation)) return;
        const Vec3 reference_forward = Rotate(reference_rotation, {0, 0, 1});
        if (std::hypot(reference_forward.x, reference_forward.z) <= .001f) return;
        facing = AxisAngle({0, 1, 0}, -std::atan2(reference_forward.x, reference_forward.z) * 57.295779513f) * facing;
        const Vec3 forward = Rotate(facing, {0, 0, 1});
        const float yaw = std::atan2(forward.x, forward.z) * 57.295779513f;
        const float pitch = use_head ? -std::atan2(forward.y, std::hypot(forward.x, forward.z)) * 57.295779513f : 0.f;
        full_motion = v.realism;
        offset = BlendRotation({0, 0, 0, 1}, full_motion ? facing : AxisAngle({0, 1, 0}, yaw) * AxisAngle({1, 0, 0}, pitch), v.animation_motion);
      }
    }
    const Quat tracked_offset = offset;
    if (keep_direction || !(v.body_facing || v.head_facing || v.realism) || v.animation_motion <= 0.f) {
      animation_offset = rotation_lag = {0, 0, 0, 1};
      motion_time = 0;
      motion_frame = -1;
    } else {
      if (motion_frame != captured_frame) {
        const double now = movement::ClockSeconds();
        const float dt = motion_time ? std::clamp(float(now - motion_time), 0.f, .1f) : 0.f;
        frame_start_offset = animation_offset;
        frame_start_rotation_lag = rotation_lag;
        frame_alpha = -std::expm1(-20.f * dt);
        frame_lag_weight = 20.f * dt * std::exp(-20.f * dt);
        motion_time = now;
        motion_frame = captured_frame;
      }

      // Two continuous smoothing stages keep shake active from the first
      // sample without a velocity jump when the animation changes direction.
      // Reuse frame-start state for early/late samples; advance only once.
      rotation_lag = BlendRotation(frame_start_rotation_lag, offset, frame_alpha);
      animation_offset = BlendRotation(
          BlendRotation(frame_start_offset, frame_start_rotation_lag,
                        frame_lag_weight / (1.f - frame_alpha + frame_lag_weight)),
          offset, frame_alpha - frame_lag_weight);
    }

    const Quat view = input_view * animation_offset;
    const Vec3 forward = Rotate(view, {0, 0, 1});
    const float length = std::hypot(forward.x, forward.z);
    const Vec3 planar = length > .001f ? Vec3{forward.x / length, 0, forward.z / length} : Vec3{0, 0, 1};
    // Stay attached to this frame's animated head, including startup and
    // reversal clips. Filtering its position separates the eyes from the neck.
    const Vec3 position = eyes + (full_motion ? Rotate(view, {0, v.eye_height, v.eye_forward}) : Vec3{0, v.eye_height, 0} + planar * v.eye_forward) + Vec3{0, v.height, 0}
                          + Rotate(view, {1, 0, 0}) * v.horizontal;
    ApplyView(camera, position, view);
  } catch (...) {
    static bool reported = false;
    if (!reported) {
      reported = true;
      Log(reshade::log::level::warning, "Endfield enhancer: animated head camera update rejected a managed call");
    }
  }
}

inline void HookedTailTick(void* manager, float dt, MethodInfo* method) {
  efmi::Restore();
  tail_tick(manager, dt, method);
  void* active_manager = nullptr;
  void* controller = Context(ReadValues(), &active_manager);
  if (!controller || active_manager != manager) return;

  if (movement::attached && movement::effects::animator_root.Get()) {
    try {
      movement::RefreshVisualFacing();

      movement::Root animator(movement::effects::animator_root.Get());
      movement::Root model(movement::Call(movement::component_transform, animator.Get()));
      movement::effects::Update(animator.Get(), model.Get());
    } catch (...) {
      static bool reported = false;
      if (!reported) {
        reported = true;
        Log(reshade::log::level::warning, "Endfield enhancer: late animation attachment refresh rejected");
      }
    }
  }
  if (camera_root && captured_frame >= 0) Apply(gc_target(camera_root));
  efmi::Apply();
}

inline void HookedInputTick(void* manager, float dt, MethodInfo* method) {
  efmi::Restore();
  freecam::Maintain();

  RestoreControlView();
  movement::RestoreSimulationPose();
  input_tick(manager, dt, method);
}

inline bool Resolve(Il2CppImage unity, Il2CppImage cine, ResolveICall icall) {
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  get_blackboard = FindMethod(FindImage("Gameplay.Beyond.dll"), "Beyond.Gameplay.View", "ComplexAnimatorComponent", "get_blackboard", 0);
  if (!get_blackboard) {
    Log(reshade::log::level::warning, "Endfield camera motion: animation blackboard metadata missing or ambiguous");
    return false;
  }
  output_camera = FindMethod(cine, "Cinemachine", "CinemachineBrain", "get_OutputCamera", 0);
  set_view_matrix = FindMethod(unity, "UnityEngine", "Camera", "set_worldToCameraMatrix", 1);
  reset_view_matrix = FindMethod(unity, "UnityEngine", "Camera", "ResetWorldToCameraMatrix", 0);
  frame_number = FindMethod(unity, "UnityEngine", "Time", "get_frameCount", 0);
  get_components = FindComponentsInChildren(unity);
  get_bones = FindMethod(unity, "UnityEngine", "SkinnedMeshRenderer", "get_bones", 0);
  get_mesh = FindMethod(unity, "UnityEngine", "SkinnedMeshRenderer", "get_sharedMesh", 0);
  get_bindposes = FindMethod(unity, "UnityEngine", "Mesh", "get_bindposes", 0);
  skin_class = class_from_name(unity, "UnityEngine", "SkinnedMeshRenderer");
  set_position = reinterpret_cast<decltype(set_position)>(icall("UnityEngine.Transform::set_position_Injected(UnityEngine.Vector3&)"));
  set_rotation = reinterpret_cast<decltype(set_rotation)>(icall("UnityEngine.Transform::set_rotation_Injected(UnityEngine.Quaternion&)"));
  for (const auto& method : std::array<std::pair<const char*, Il2CppMethod>, 8>{{
           {"CinemachineBrain.get_OutputCamera", output_camera}, {"Camera.set_worldToCameraMatrix", set_view_matrix},
           {"Camera.ResetWorldToCameraMatrix", reset_view_matrix}, {"Time.get_frameCount", frame_number},
           {"GameObject.GetComponentsInChildren(Type, Boolean)", get_components}, {"SkinnedMeshRenderer.get_bones", get_bones},
           {"SkinnedMeshRenderer.get_sharedMesh", get_mesh}, {"Mesh.get_bindposes", get_bindposes}}}) {
    if (!method.second) {
      std::string message = "Endfield camera motion: method missing or ambiguous: ";
      message += method.first;
      Log(reshade::log::level::warning, message.c_str());
    }
  }
  return output_camera && set_view_matrix && reset_view_matrix && frame_number && get_components && get_bones && get_mesh && get_bindposes && skin_class
         && set_position && set_rotation
         && ResolveExport(module, "il2cpp_class_get_type", &class_type)
         && ResolveExport(module, "il2cpp_type_get_object", &type_object)
         && ResolveExport(module, "il2cpp_array_length", &array_length);
}
}
