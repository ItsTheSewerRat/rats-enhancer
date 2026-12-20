// SPDX-License-Identifier: MIT
#pragma once
#include "state_modifier.hpp"
#include <cmath>
#include <numbers>
#include <optional>

namespace silverpalace::camera {
// The four modifier IDs cover outdoor exploration and combat. PlayerView
// also fits the independent indoor profile without entering photo mode.
struct FirstPerson : StateModifier {
    static constexpr char key[] = "Camera.FirstPerson";
    static constexpr char fov_key[] = "Camera.FirstPerson.FOV";
    static constexpr char shadows_key[] = "Camera.FirstPerson.HairAccessoryShadows";
    static constexpr std::array pitch_limits{-89.9, 89.9};
    static constexpr double radians = std::numbers::pi / 180.;
    struct Settings {
        int fov = 90;
        double height = 4, forward = 6;
        bool head_shadows = true, native_combat = false;
        void Clamp() { fov = std::clamp(fov, 60, 120); }
    } settings;
    // Keep the entire eye offset in actor space. A spring-arm socket offset
    // rotates with pitch and would move the eye forward when looking down.
    static Vector ActorOffset(const Settings& values) {
        return {values.forward * .60, 0, values.height};
    }
    // Keep input within the outer stops where the game supports them. The
    // final POV can tighten these bounds as the character turns or leans.
    const char* Prepare(Session& session, const engine::Bindings& bindings, uint32_t* flags) {
        return PrepareState(session, bindings, flags, [&](auto enable, auto set) -> const char* {
            settings.Clamp();
            if (!enable("bSocketOffsetOverride") || !set("SocketOffset", "StructProperty", Vector{})
                || !enable("bTargetOffsetOverride") || !set("TargetOffset", "StructProperty", Vector{})
                || !enable("bActorOffsetOverride") || !set("ActorOffset", "StructProperty", ActorOffset(settings))
                || !enable("bSpringArmLengthOverride") || !set("SpringArmLength", "FloatProperty", 0.f)
                || !enable("bCameraFOVOverride") || !set("CameraFOV", "FloatProperty", static_cast<float>(settings.fov))
                || !enable("bPitchLimitOverride") || !set("PitchLimit", "StructProperty", pitch_limits))
                return "First-person camera fields not recognized";
            // Apply the yaw stops in PlayerView. The native relative limit
            // follows the travel-facing capsule and spins on backward input.
            // The attachment follows the animated bone. Do not smooth that movement a second time.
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
        }, settings.native_combat);
    }
    const char* Resolve(Session& session) {
        uint32_t flags = 0;
        if (const auto error = Prepare(session, engine::bindings, &flags)) return error;
        return Bind(session.Camera().address, session.View(Session::Start).address, flags);
    }
};
}
