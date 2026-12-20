// SPDX-License-Identifier: MIT
#pragma once
#include "player_view.hpp"

namespace silverpalace::camera {
// The engine still owns the live destination. Decay the difference at the
// handoff instead of following a moving character with a second spring arm.
struct Transition {
    using Session = PlayerView::Session;
    using Vec = PlayerView::Vec;
    struct Frame {
        Vec position{};
        double pitch = 0, yaw = 0;
        float fov = 0;
    };
    double duration = .28;
    PlayerView::PitchEdit target{};
    PlayerView::Id camera{};
    Frame from{}, delta{};
    Vec last{};
    double elapsed = 0, remaining = 0, travelled = 0;
    bool started = false;
    bool Active() const { return target.pov != 0; }

    // The game can ease its own spring arm too. Prefer actual clearance to
    // estimating the head position from our part of the movement alone.
    bool NearHead(Session& s, const PlayerView& player, double limit, bool fallback) const {
        Vec eye{};
        if (!player.anchor || !player.location_ready || !player.CanCall(s, player.body, player.socket_location)
            || !target.Matches(s, target.owner.address, target.pov) || !s.Value(target.location, &eye)) return fallback;
        const auto head = player.SocketLocation(player.anchor);
        if (head == Vec{}) return fallback;
        return std::hypot(eye[0]-head[0], eye[1]-head[1], eye[2]-head[2]) <= limit;
    }

    static bool Read(Session& s, const PlayerView::PitchEdit& binding, Frame* frame) {
        return s.Value(binding.location, &frame->position) && s.Value(binding.fov, &frame->fov)
            && s.Value(binding.address, &frame->pitch) && std::isfinite(frame->pitch) && std::abs(frame->pitch) <= 360.
            && s.Value(binding.address + sizeof(double), &frame->yaw) && std::isfinite(frame->yaw)
            && frame->fov > 1 && frame->fov < 179
            && std::all_of(frame->position.begin(), frame->position.end(), [](double v) { return std::isfinite(v); });
    }
    bool Begin(Session& s, const PlayerView::PitchEdit& binding) {
        *this = {};
        if (!binding.location || !binding.fov || !s.CameraCurrent()
            || !binding.Matches(s, binding.owner.address, binding.pov)) return false;
        target = binding;
        camera = s.Camera();
        if (!Read(s, target, &from)) { target = {}; return false; }
        last = from.position;
        return true;
    }

    void Apply(Session& s, uintptr_t manager, uintptr_t output, float dt) {
        // Ignore secondary views, including the other side of a native blend.
        if (!Active() || manager != target.owner.address || output != target.pov) return;
        Frame current{};
        if (s.Camera() != camera || !s.CameraCurrent() || !target.Matches(s, manager, output)
            || !(dt > 0 && dt < .2f) || !Read(s, target, &current)) {
            target = {};
            return;
        }
        const auto& p = current.position;
        const double step = std::hypot(p[0]-last[0], p[1]-last[1], p[2]-last[2]);
        // Never pan across teleports or carry the previous view through a cut.
        if (step > (started ? 500. : 1600.)) { target = {}; return; }
        last = p;
        if (!started) {
            for (size_t i = 0; i < p.size(); ++i) delta.position[i] = from.position[i] - p[i];
            // Pitch crosses the horizon, never a pole. Yaw takes the short
            // arc even when one view uses 0..360 and the other uses +/-180.
            delta.pitch = std::remainder(from.pitch, 360.) - std::remainder(current.pitch, 360.);
            delta.yaw = std::remainder(from.yaw - current.yaw, 360.);
            delta.fov = from.fov - current.fov;
            // Native entry changes can take a frame to reach the camera.
            const double arc = std::max(std::abs(delta.pitch), std::abs(delta.yaw));
            if (step < .1 && arc < .01 && std::abs(delta.fov) < .01) return;
            duration += .16 * std::clamp((arc - 45.) / 135., 0., 1.);
            started = true;
        }
        if ((elapsed += dt) >= duration) { target = {}; return; }
        const double t = elapsed / duration;
        const double weight = 1. - t*t*(3. - 2.*t);
        const double distance = std::hypot(delta.position[0], delta.position[1], delta.position[2]);
        remaining = distance * weight;
        travelled = distance - remaining;
        for (size_t i = 0; i < p.size(); ++i) current.position[i] += delta.position[i] * weight;
        current.fov = std::clamp(current.fov + static_cast<float>(delta.fov * weight), 1.f, 179.f);
        current.pitch = std::clamp(std::remainder(current.pitch, 360.) + delta.pitch * weight, -89.99, 89.99);
        current.yaw += delta.yaw * weight;
        if (!PlayerView::Writable(target.location, sizeof(Vec)) || !PlayerView::Writable(target.address, 2 * sizeof(double))
            || !PlayerView::Writable(target.fov, sizeof(float))) { target = {}; return; }
        std::memcpy(reinterpret_cast<void*>(target.location), &current.position, sizeof(Vec));
        std::memcpy(reinterpret_cast<void*>(target.address), &current.pitch, sizeof(double));
        if (delta.yaw) std::memcpy(reinterpret_cast<void*>(target.address + sizeof(double)), &current.yaw, sizeof(double));
        std::memcpy(reinterpret_cast<void*>(target.fov), &current.fov, sizeof(float));
    }
};
}
