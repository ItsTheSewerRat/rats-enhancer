// SPDX-License-Identifier: MIT
#pragma once
#include "transition.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>

namespace silverpalace::camera {
struct ThirdPerson : StateModifier {
    static constexpr char key[] = "Camera.ThirdPerson.Enabled";
    static constexpr char dynamic_key[] = "Camera.Dynamic.Enabled";
    static constexpr char unlock_key[] = "Camera.ThirdPerson.UnlockPitch";
    struct Range {
        int close, distant;
        double At(double zoom) const { return close + (distant - close) * zoom; }
        void Reset(bool near_end, Range defaults, bool ordered) {
            if (near_end) close = defaults.close;
            else distant = defaults.distant;
            if (ordered && close > distant) *this = defaults;
        }
        bool operator==(const Range&) const = default;
    };
    struct Settings {
        bool fov_enabled = false, distance = false, framing = false, tilt = false;
        bool native_combat = false, prevent_sprint = false, unlock_pitch = false;
        int fov = 90;
        Range length{150, 220}, height{}, side{}, pitch{};
        bool operator==(const Settings&) const = default;
        Settings Gameplay(bool custom) const {
            return custom ? *this : Settings{.unlock_pitch = unlock_pitch};
        }
        bool NeedsZoom() const {
            if (distance) return length.close != length.distant;
            return (framing && (height.close != height.distant || side.close != side.distant))
                || (tilt && pitch.close != pitch.distant);
        }
        // Tilt and sprint are independent of the installed camera modifiers.
        // Compare only values the engine receives, including float rounding.
        bool SameModifier(const Settings& other, double zoom, double previous) const {
            if (previous < 0 || native_combat != other.native_combat || fov_enabled != other.fov_enabled
                || unlock_pitch != other.unlock_pitch || distance != other.distance || framing != other.framing
                || (fov_enabled && fov != other.fov)) return false;
            if (distance && static_cast<float>(length.At(zoom)) != static_cast<float>(other.length.At(previous))) return false;
            return !framing || (side.At(zoom) == other.side.At(previous) && height.At(zoom) == other.height.At(previous));
        }
        bool Tilting() const { return tilt && (pitch.close || pitch.distant); }
        bool Enabled() const { return prevent_sprint || Tilting() || UsesModifier(); }
        bool UsesModifier() const { return fov_enabled || distance || framing || unlock_pitch; }
        PlayerView::ThirdProfile Profile(bool indoors) const {
            PlayerView::ThirdProfile result{};
            result.sprint = prevent_sprint;
            result.center = unlock_pitch && !framing;
            if (!indoors || (!UsesModifier() && !NeedsZoom())) return result;
            result.indoor = true;
            result.unlock_pitch = unlock_pitch;
            result.zoom = NeedsZoom();
            if (fov_enabled) result.fov = static_cast<float>(fov);
            if (distance) result.length = {static_cast<float>(length.close), static_cast<float>(length.distant)};
            if (framing) {
                const double end = result.zoom ? 1. : 0.;
                result.framing = {Vector{0., side.At(0.), height.At(0.)}, Vector{0., side.At(end), height.At(end)}};
            }
            return result;
        }
    };
    // The Lua bridge also reports when only cutscene bars are enabled.
    // A movement sample must belong to the current period of observation.
    struct Activity {
        std::atomic<bool> watch{};
        std::atomic<uint64_t> sampled{};
        std::atomic<int> mode{-1};
        uint64_t started = 0;

        bool Fresh(uint64_t now, bool movement) const {
            const auto last = sampled.load();
            return last && last <= now && now - last <= 500 && (!movement || (watch && last > started));
        }
        int Current(uint64_t now) const {
            return Fresh(now, true) ? std::max(0, mode.load()) : 0;
        }
        int Select(uint64_t now, bool enabled) {
            if (enabled != watch.load()) {
                started = now;
                watch = enabled;
            }
            return enabled ? Current(now) : 0;
        }
    };
    struct Route {
        enum { Default, Native, Custom, First };
        int mode = Default;
        Settings custom;
        Settings Resolve(const Settings& base, bool base_enabled) const {
            if (mode == Native) return base.Gameplay(false);
            if (mode != Custom) return base.Gameplay(base_enabled);
            auto cfg = custom;
            cfg.unlock_pitch = base.unlock_pitch;
            cfg.native_combat = false;
            return cfg;
        }
    };
    struct Axis {
        Range Settings::*field;
        const char *label, *close_key, *distant_key;
        int minimum, maximum;
    };
    static constexpr Axis axes[]{
        {&Settings::length, "Distance (cm)", "Camera.Zoom.Near", "Camera.Zoom.Far", 40, 1200},
        {&Settings::height, "Height (cm)", "Camera.Height.Near", "Camera.Height.Far", -600, 600},
        {&Settings::side, "Shoulder offset (cm)", "Camera.Side.Near", "Camera.Side.Far", -200, 200},
        {&Settings::pitch, "View tilt (degrees)", "Camera.ThirdPerson.Pitch.Near", "Camera.ThirdPerson.Pitch.Far", -60, 60},
    };
    static void Clamp(Settings* cfg) {
        cfg->fov = std::clamp(cfg->fov, 45, 120);
        for (const auto& axis : axes) {
            auto& range = cfg->*axis.field;
            range.close = std::clamp(range.close, axis.minimum, axis.maximum);
            range.distant = std::clamp(range.distant, axis.minimum, axis.maximum);
        }
        cfg->length.distant = std::max(cfg->length.distant, cfg->length.close);
    }

    // APlayerCameraManager::ApplyCameraModifiers(float, FMinimalViewInfo&).
    // Only accept the modifier-list traversal that forwards both frame time
    // and the same output view to a modifier. Other list methods add/remove
    // entries or look up a modifier by class.
    static bool ModifierPass(const unsigned char* bytes, size_t count, uint32_t list) {
        bool data = false, size = false, view = false, delta = false;
        int self = 1, saved_view = -1, saved_delta = -1;
        for (size_t i = 0; i < count;) {
            hde64s op{};
            const auto length = hde64_disasm(bytes+i, &op);
            if (!length || length > count-i || (op.flags & F_ERROR) || op.opcode == 0xcc) break;
            i += length;
            const int reg = op.modrm_reg + 8*op.rex_r, rm = op.modrm_rm + 8*op.rex_b;
            if (op.modrm_mod == 2 && (rm == self || rm == 1)) {
                data |= op.disp.disp32 == list && op.rex_w && (op.opcode == 0x8b || op.opcode == 0x8d);
                size |= op.disp.disp32 == list+8 && (op.opcode == 0x8b || op.opcode == 0x63
                    || op.opcode == 0x83 || op.opcode == 0x39 || op.opcode == 0x3b);
            }
            if (op.modrm_mod == 3 && op.rex_w && (op.opcode == 0x89 || op.opcode == 0x8b)) {
                const int to = op.opcode == 0x89 ? rm : reg, from = op.opcode == 0x89 ? reg : rm;
                if (to == 3 || to == 5 || to == 6 || to == 7 || to >= 12) {
                    if (from == 1 && self == 1) self = to;
                    if (from == 8 && saved_view < 0) saved_view = to;
                }
                if (to == 8) view = from == saved_view;
            }
            if (op.modrm_mod == 3 && op.opcode == 0x0f && (op.opcode2 == 0x28 || op.opcode2 == 0x10)) {
                if (reg >= 6 && rm == 1 && saved_delta < 0) saved_delta = reg;
                if (reg == 1) delta = rm == saved_delta;
            }
            if (op.opcode == 0xff && op.modrm_reg == 2) {
                if (data && size && view && delta) return true;
                view = delta = false;
            }
            if (op.opcode == 0xe8) view = delta = false;
        }
        return false;
    }

    static uintptr_t FindModifierPass(uintptr_t table, uint32_t list) {
        std::array<uintptr_t, 512> methods{};
        if (!list || !engine::bindings.data.Contains(table, sizeof(methods))
            || !engine::Read(table, methods.data(), sizeof(methods))) return 0;
        uintptr_t result = 0;
        for (const auto method : methods) {
            if (!engine::bindings.code.Contains(method)) break;
            DWORD64 base = 0;
            const auto entry = RtlLookupFunctionEntry(method, &base, nullptr);
            if (!entry || base != engine::image || base + entry->BeginAddress != method
                || entry->EndAddress <= entry->BeginAddress) continue;
            std::array<unsigned char, 1536+16> bytes{};
            const auto n = (std::min<size_t>)(1536, entry->EndAddress-entry->BeginAddress);
            if (!engine::bindings.code.Contains(method,n) || !engine::Read(method,bytes.data(),n)
                || !ModifierPass(bytes.data(),n,list)) continue;
            if (result && result != method) return 0;
            result = method;
        }
        return result;
    }

    bool ZoomSignature(Session& s, const engine::Bindings& bindings, uint32_t flags) const {
        if (!s.ZoomCurrent() || !s.ViewSignature(Session::Zoom, 3)) return false;
        const auto& props = s.ViewProperties(Session::Zoom);
        const auto* tag = Field(props, "ZoomTag", "NameProperty", 8, 16);
        const auto* fallback = Field(props, "Default", "FloatProperty", 4, 16);
        const auto* result = Field(props, "ReturnValue", "FloatProperty", 4, 16);
        return tag && tag->offset == 0 && fallback && fallback->offset == 8 && result && result->offset == 12
            && s.ViewFlags(Session::Zoom, bindings.zoom_info, *result) == flags;
    }
    // Ground outdoors, or the tag of the bound indoor profile.
    std::optional<float> Zoom(Session& s, uint64_t tag) const {
        if (!dispatch || !tag || !s.CameraCurrent() || !s.ZoomCurrent()) return {};
        struct { uint64_t tag; float fallback, result; } args{tag, -1.f, -1.f};
        reinterpret_cast<ProcessEvent>(dispatch)(s.Camera().address, s.View(Session::Zoom).address, &args);
        if (!(args.result >= 0.f && args.result <= 1.f)) return {};
        return args.result;
    }

    // Ground reports the game's zoom target. Smooth wheel steps in real time
    // and share the same position across distance and all framing axes.
    struct Scroll {
        using Clock = std::chrono::steady_clock;
        Clock::time_point previous{};
        double position = -1.;
        double Sample(double target, Clock::time_point now) {
            const double dt = std::chrono::duration<double>(now - previous).count();
            previous = now;
            if (position == target || position < 0. || dt >= .25) return position = target;
            // Ground ZoomCfg.ZoomInterpSpeed in both exploration profiles.
            // Integrate the remaining distance with the same rate at any frame rate.
            constexpr double speed = 3.;
            position += (target - position) * -std::expm1(-dt * speed);
            if (std::abs(target - position) < .00005) position = target;
            return position;
        }
    } scroll;

    const char* Prepare(Session& s, const engine::Bindings& bindings, uint32_t* flags, const Settings& cfg, double zoom) {
        return PrepareState(s, bindings, flags, [&](auto enable, auto set) -> const char* {
            if (cfg.fov_enabled && (!enable("bCameraFOVOverride")
                || !set("CameraFOV", "FloatProperty", static_cast<float>(cfg.fov)))) return "FOV override unavailable";
            if (cfg.unlock_pitch && !UnlockPitch(enable, set)) return "Camera pitch limits unavailable";
            if (!cfg.distance && !cfg.framing) return nullptr;
            const double t = cfg.NeedsZoom() ? std::clamp(zoom, 0., 1.) : 0.;
            const double length = cfg.distance ? cfg.length.At(t) : 0.;
            if (cfg.distance && (!enable("bSpringArmLengthOverride")
                || !set("SpringArmLength", "FloatProperty", static_cast<float>(length))))
                return "Camera distance override unavailable";
            if (cfg.framing && (!enable("bSocketOffsetOverride")
                || !set("SocketOffset", "StructProperty", Vector{0., cfg.side.At(t), cfg.height.At(t)})))
                return "Camera framing unavailable";
            return nullptr;
        }, cfg.native_combat);
    }
};
}
