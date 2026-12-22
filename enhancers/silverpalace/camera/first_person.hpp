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
    static constexpr char shadows_key[] = "Camera.FirstPerson.SelfShadows";
    static constexpr char combat_key[] = "Camera.FirstPerson.NativeDuringCombat";
    static constexpr std::array pitch_limits{-65., 89.9};
    static constexpr double yaw_limit = 85.;
    static constexpr double radians = std::numbers::pi / 180.;
    struct Settings {
        int fov = 90;
        double height = 4, forward = 6;
        int self_shadows = 2; // Off, body and clothing, full character
        bool native_combat = false;
        // Leave the native view in place until the combat state is known.
        bool UseGameCamera(std::optional<bool> combat) const { return native_combat && combat.value_or(true); }
        void Clamp() {
            fov = std::clamp(fov, 60, 120);
            self_shadows = std::clamp(self_shadows, 0, 2);
        }
    } settings;
    struct Shoulder {
        double angle = 0, start = 0, target = 0, elapsed = 0;
        double speed = 0, initial_speed = 0;
        // Ease the mesh only. The view and movement input stay immediate.
        double Update(double travel, double dt, bool hold = false) {
            const double degrees = std::abs(travel);
            const double side = std::copysign(45., travel);
            // A small dead band either side of the sector boundaries avoids
            // rapidly swapping shoulders as velocity trails a direction change.
            const double edge = target == 0 ? 26. : 19.;
            double next = 0;
            if (degrees > edge && degrees < 180. - edge)
                next = degrees > (target == side ? 116. : target == -side ? 109. : 112.5) ? -side : side;
            // Complete the current turn during a jump or a short input gap.
            if (!hold && next != target) {
                start = angle;
                initial_speed = speed;
                target = next;
                elapsed = 0;
            }
            if ((angle != target || speed != 0.) && dt > 0) {
                elapsed += std::min(dt, .05);
                // Allow about 300 ms from a strafe to straight ahead. A full
                // shoulder reversal gets more time without delaying input.
                const double duration = .225 + std::abs(target - start) / 590.;
                const double t = std::min(1., elapsed / duration);
                // Hermite interpolation carries the current angular velocity
                // through a rapid retarget, then arrives at rest. Keep the
                // first control point inside the shoulder's allowed arc.
                const double limit = std::max(45., std::abs(start));
                const double tangent = std::clamp(initial_speed * duration, -3.*(limit + start), 3.*(limit - start));
                angle = std::lerp(start, target, t*t*(3. - 2.*t)) + tangent*t*(1.-t)*(1.-t);
                speed = (1.-t) * (6.*t*(target-start) + tangent*(1.-3.*t)) / duration;
            }
            return angle;
        }
    };
    struct Look {
        double last_side = 0, lower_limit = 0;
        Vector offset{};
        bool tracking = false;
        std::optional<double> output;
        double input = 0;
        // Keep the body at the shoulder when turning beyond the free-look arc.
        double Facing(double yaw, double body) const {
            const double side = output ? std::remainder(*output - body, 360.) + std::remainder(yaw - *output, 360.)
                                       : std::remainder(yaw - body, 360.);
            return std::remainder(body + side - std::clamp(side, -yaw_limit, yaw_limit), 360.);
        }
        void Follow(double yaw, double body) {
            input = yaw;
            output = yaw;
            last_side = std::remainder(yaw - body, 360.);
        }
        // Consume excess input at the stop, even across a wrap or a fast flick.
        double Yaw(double yaw, std::optional<double> heading) {
            const double prior = output ? *output - last_side : yaw;
            const double center = heading.value_or(prior);
            const double turn = std::remainder(center - prior, 360.);
            const double delta = std::remainder(yaw - input, 360.);
            const double relative = output ? last_side + delta - turn : std::remainder(yaw - center, 360.);
            input = yaw;
            last_side = std::clamp(relative, -yaw_limit, yaw_limit);
            output = std::abs(std::remainder(center + last_side - yaw, 360.)) < .00001
                ? yaw : std::remainder(center + last_side, 360.);
            return *output;
        }
        // Filter only small head motion relative to the moving pawn. Never
        // put the player's movement, mouse input or a teleport through a lag.
        void Stabilize(Vector* eye, const Vector& root, double dt) {
            Vector sample{};
            for (size_t i = 0; i < 3; ++i) sample[i] = (*eye)[i] - root[i];
            const double distance = std::hypot(sample[0]-offset[0], sample[1]-offset[1], sample[2]-offset[2]);
            if (!tracking || !(dt > 0 && dt < .1) || !(distance < 4.)) {
                offset = sample;
                tracking = true;
                return;
            }
            const double weight = std::clamp((std::abs(last_side)-40.) / 35., 0., 1.);
            const double keep = std::min(std::exp(-dt / .055), .9 / std::max(distance, .001));
            for (size_t i = 0; i < 3; ++i) {
                offset[i] = std::lerp(sample[i], offset[i], keep);
                (*eye)[i] += weight * (offset[i] - sample[i]);
            }
        }
        // Ease the animated collar limit, never the requested pitch.
        static constexpr double minimum_down = -53.;
        double Pitch(double pitch, double yaw, const Vector& eye, const Vector& neck, double fov, double aspect, double dt) {
            double lower = pitch_limits[0];
            const double down = eye[2] - neck[2];
            if (neck != Vector{} && down > 1. && down < 40.) {
                const double along = (neck[0]-eye[0])*std::cos(yaw*radians) + (neck[1]-eye[1])*std::sin(yaw*radians);
                const double distance = std::hypot(down, along);
                if (distance > 2. && distance < 45.) {
                    if (!(aspect > .5 && aspect < 5.)) aspect = 16./9.;
                    if (!(fov > 1 && fov < 179)) fov = 90.;
                    const double half_view = std::atan(std::tan(fov * .5 * radians) / aspect);
                    const double clearance = std::asin(std::min(5. / distance, .85));
                    lower = std::clamp((half_view + clearance - std::atan2(down, along)) / radians - 5., lower, minimum_down);
                }
            }
            if (!lower_limit || !(dt > 0 && dt < .2)) lower_limit = lower;
            else if (std::abs(lower - lower_limit) > .75)
                lower_limit += std::clamp((lower - lower_limit) * (1. - std::exp(-dt / .12)), -60.*dt, 60.*dt);
            return std::clamp(pitch, lower_limit, pitch_limits[1]);
        }
    };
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
