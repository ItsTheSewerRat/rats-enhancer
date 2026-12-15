// SPDX-License-Identifier: MIT
#pragma once
#include "method.hpp"

namespace silverpalace::camera {
// Use only the four gameplay entry points. Photo mode also takes over input,
// hides the pawn and owns a separate camera lifecycle.
struct FirstPerson : CameraEvent {
    using Session = ui_capture::Session;
    using Fields = std::map<std::string, ui_capture::Property>;
    using ProcessEvent = void (*)(uintptr_t, uintptr_t, void*);
    using Handle = uint64_t;
    static constexpr char key[] = "Camera.FirstPerson";
    static constexpr char fov_key[] = "Camera.FirstPerson.FOV";
    struct Settings {
        int fov = 90;
        double height = 4, forward = 6;
        void Clamp() { fov = std::clamp(fov, 60, 120); }
    } settings;
    using Vector = std::array<double, 3>;
    // Keep 60% of measured face depth in actor space. Rotate only the upward
    // part of the eye offset: negative pitch carries it forward over the
    // collar instead of rotating the face depth down through the chest.
    static Vector SocketOffset(const Settings& values) {
        return {0, 0, std::clamp(values.height, 0., values.forward * .30)};
    }
    static Vector ActorOffset(const Settings& values) {
        return {values.forward * .60, 0, values.height - SocketOffset(values)[2]};
    }
    std::array<Handle, 4> handles{};
    std::array<uint8_t, 4> states{};
    alignas(16) std::array<unsigned char, 1024> parameters{};
    size_t state_at = 0, handle_at = 0, release_at = 0, result_at = 0;

    static const ui_capture::Property* Field(const Fields& fields, const char* name, const char* type,
                                              size_t size, size_t limit) {
        const auto it = fields.find(name);
        if (it == fields.end()) return nullptr;
        const auto& p = it->second;
        if (p.type != type || p.offset < 0 || p.size <= 0 || (size && size != static_cast<size_t>(p.size))
            || static_cast<size_t>(p.offset) + p.size > limit) return nullptr;
        return &p;
    }

    // Mirror EP_PHOTO_STATE_FIRST_PERSON's geometry in a temporary state
    // modifier. Leave yaw, collision, dither and transition overrides unset.
    const char* Prepare(Session& session, const engine::Bindings& bindings, uint32_t* flags) {
        if (!session.ViewCurrent()) return "Gameplay camera methods unavailable";
        states = bindings.view_states;
        if (!bindings.view_tag || std::find(states.begin(), states.end(), 0) != states.end()
            || std::set<uint8_t>(states.begin(), states.end()).size() != states.size())
            return "Gameplay camera states unavailable";
        if (!session.ViewSignature(Session::Start, 5) || !session.ViewSignature(Session::Stop, 2))
            return "Camera modifier signature unavailable";

        const auto& start = session.ViewProperties(Session::Start);
        const auto& stop = session.ViewProperties(Session::Stop);
        const auto* ep = Field(start, "EPType", "EnumProperty", 1, parameters.size());
        const auto* tag = Field(start, "Tag", "EnumProperty", 1, parameters.size());
        const auto* config = Field(start, "ModifyConfig", "StructProperty", 0, parameters.size());
        const auto* priority = Field(start, "Priority", "ByteProperty", 1, parameters.size());
        const auto* handle = Field(start, "ReturnValue", "StructProperty", sizeof(Handle), parameters.size());
        const auto* id = Field(stop, "ModifyID", "StructProperty", sizeof(Handle), 16);
        const auto* result = Field(stop, "ReturnValue", "BoolProperty", 1, 16);
        if (!ep || !tag || !config || !priority || !handle || !id || !result
            || ep->offset >= tag->offset || tag->offset >= config->offset
            || config->offset + config->size > priority->offset || priority->offset >= handle->offset
            || id->offset + id->size > result->offset)
            return "Camera modifier parameters not recognized";
        const auto begin = session.ViewFlags(Session::Start, bindings.add_view, *handle);
        const auto end = session.ViewFlags(Session::Stop, bindings.remove_view, *result);
        if (!begin || begin != end) return "Camera modifier registration mismatch";
        *flags = *begin;
        const auto* bone = Field(session.ViewProperties(Session::Config), "BoneOverrideConfig",
                                  "StructProperty", 0, config->size);
        if (!bone || !session.ViewSize(Session::Config, config->size) || !session.ViewSize(Session::Bone, bone->size))
            return "Camera configuration layout unavailable";

        state_at = ep->offset;
        handle_at = handle->offset;
        release_at = id->offset;
        result_at = result->offset;
        parameters.fill(0);
        // Exploration speed blends and attack blends both compete with the view.
        parameters[tag->offset] = bindings.high_priority_view_tag ? bindings.high_priority_view_tag : bindings.view_tag;
        parameters[priority->offset] = UINT8_MAX;
        const auto& fields = session.ViewProperties(Session::Bone);
        auto* data = parameters.data() + config->offset + bone->offset;
        const auto set = [&](const char* name, const char* type, const auto& value) {
            const auto* field = Field(fields, name, type, sizeof(value), bone->size);
            if (!field) return false;
            std::memcpy(data + field->offset, &value, sizeof(value));
            return true;
        };
        const auto enable = [&](const char* name) { return set(name, "BoolProperty", uint8_t{1}); };
        settings.Clamp();
        if (!enable("bSocketOffsetOverride") || !set("SocketOffset", "StructProperty", SocketOffset(settings))
            || !enable("bTargetOffsetOverride") || !set("TargetOffset", "StructProperty", Vector{})
            || !enable("bActorOffsetOverride") || !set("ActorOffset", "StructProperty", ActorOffset(settings))
            || !enable("bSpringArmLengthOverride") || !set("SpringArmLength", "FloatProperty", 0.f)
            || !enable("bCameraFOVOverride") || !set("CameraFOV", "FloatProperty", static_cast<float>(settings.fov))
            || !enable("bPitchLimitOverride") || !set("PitchLimit", "StructProperty", std::array{-89.9, 89.9}))
            return "First-person camera fields not recognized";
        // The attachment provides head translation. Do not smooth that movement a second time.
        for (const auto* axis : {"Horizontal", "Vertical", "Rot"}) {
            const std::string lag = std::string(axis) + "Lag";
            if (!enable(("bEnable" + lag + "Override").c_str())
                || !set((lag + "Speed").c_str(), "FloatProperty", 1000.f)
                || !enable(("bEnable" + lag + "DelayOverride").c_str())
                || !set((lag + "DelayTime").c_str(), "FloatProperty", 0.f)
                || (lag != "RotLag" && !set((lag + "MaxDistance").c_str(), "FloatProperty", 0.01f)))
                return "Camera lag parameters not recognized";
        }
        return nullptr;
    }
    const char* Resolve(Session& session) {
        uint32_t flags = 0;
        if (const auto error = Prepare(session, engine::bindings, &flags)) return error;
        return Bind(session.Camera().address, session.View(Session::Start).address, flags);
    }
    bool Active() const {
        return std::any_of(handles.begin(), handles.end(), [](Handle id) { return id != 0; });
    }
    bool Release(Session& session) {
        for (auto& id : handles) {
            if (!id) continue;
            if (!dispatch || !session.ViewCurrent()) return false;
            alignas(16) unsigned char args[16]{};
            std::memcpy(args + release_at, &id, sizeof(id));
            reinterpret_cast<ProcessEvent>(dispatch)(session.Camera().address, session.View(Session::Stop).address, args);
            if (args[result_at]) id = 0;
        }
        return !Active();
    }
    bool Apply(Session& session) {
        if (!dispatch || Active()) return false;
        for (size_t i = 0; i < states.size(); ++i) {
            if (!session.ViewCurrent()) { Release(session); return false; }
            alignas(16) auto args = parameters;
            args[state_at] = states[i];
            reinterpret_cast<ProcessEvent>(dispatch)(session.Camera().address, session.View(Session::Start).address, args.data());
            const auto id = ui_capture::At<Handle>(args.data(), handle_at);
            if (!id || id == UINT64_MAX || std::find(handles.begin(), handles.end(), id) != handles.end()) {
                Release(session);
                return false;
            }
            handles[i] = id;
        }
        return true;
    }
};
}
