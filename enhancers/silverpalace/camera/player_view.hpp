// SPDX-License-Identifier: MIT
#pragma once
#include "first_person.hpp"
#include <cmath>
#include <tuple>
#include <utility>

namespace silverpalace::camera {
// All discovery and calls take place on the existing game-thread callback.
// The controller pawn and the camera proxy must agree on who owns the view.
struct PlayerView {
    using Session = ui_capture::Session;
    using Id = ui_capture::Identity;
    using Vec = FirstPerson::Vector;
    using Object = ui_capture::Object;
    using Name = uint64_t;
    using Event = FirstPerson::ProcessEvent;
    Id actor{}, proxy{}, avatar{}, body{};
    struct Mount {
        Id rider{}, horse{}, role{}, state{};
        bool detailed = false;
        bool operator==(const Mount&) const = default;
        bool Active(Session& s, Event dispatch) const {
            if (!dispatch || !s.CurrentCameraObject(role) || !s.CurrentCameraObject(state, role.type)) return false;
            // Detail returns the riding flag after its wings and grounded outputs.
            uint8_t args[3]{};
            dispatch(role.address, state.address, args);
            return args[detailed ? 2 : 0] == 1;
        }
    } mount;
    Id refreshed_for{};
    // Even a full scan can be stale if it completed before the player
    // spawned. Allow one new scan per missing pawn, never every frame.
    bool NeedsPlayerRefresh() {
        const bool missing_rider = mount.state.address && !mount.rider.address;
        const auto& owner = missing_rider ? mount.horse : actor;
        if (!owner.address || (!missing_rider && avatar.address && (proxy.address || mount.rider.address))) {
            refreshed_for = {};
            return false;
        }
        if (owner == refreshed_for) return false;
        refreshed_for = owner;
        return true;
    }
    Id socket_location{}, actor_rotation{};
    Id bone_index{}, part{}, exists{};
    std::string view_actor, view_controller;
    Id view_pose{};
    bool body_ready = false;
    bool HasOverrides() const {
        return !view_actor.empty() || !edits.empty();
    }
    Event event = nullptr;
    const char* issue = nullptr;
    bool parts_ready = false;
    static constexpr std::array keys{"head", "eyeBall_l", "eyeBall_r", "head_tip_end", "neck_01", "insideeye_l", "insideeye_r",
                                     "Ground", "thigh_l", "thigh_r", "clavicle_l", "clavicle_r", "MainBody"};
    enum Landmark : size_t { Head, Left, Right, Tip, Neck, InnerLeft, InnerRight, Ground,
                             ThighL, ThighR, ClavicleL, ClavicleR };
    bool location_ready = false;
    std::array<Name, keys.size()> names{};
    uint32_t next_block = 0, last_cursor = 0;
    uintptr_t previous_pool = 0;
    std::vector<unsigned char> buffer;

    // Look up existing FNames without adding names to the game. A bounded
    // batch runs only while acquiring the character, never on a movement tick.
    bool FindNames(Session& s, bool zoom_only = false, std::chrono::microseconds budget = std::chrono::milliseconds(2)) {
        if (previous_pool != s.pool_address_) {
            names = {};
            previous_pool = s.pool_address_;
            next_block = last_cursor = 0;
        }
        if (zoom_only ? names[Ground] != 0 : names[Head] && names[Left] && names[Right] && names[Tip] && names[Neck]
            && names[InnerLeft] && names[InnerRight] && names.back() && names[ThighL] && names[ThighR]) return true;
        // A character can finish loading after the welcome screen scan.
        // Revisit only the final partial block and newly appended blocks.
        if (last_cursor && next_block) {
            const auto previous = next_block - 1;
            if (!s.CheckPool(s.pool_address_)) return false;
            if (previous == s.pool_block_ && last_cursor == s.pool_cursor_) return true;
            next_block = (std::min)(previous, s.pool_block_);
            last_cursor = 0;
        }
        const auto stop = (std::min)(s.pool_block_ + 1, next_block + 32);
        const auto deadline = std::chrono::steady_clock::now() + budget;
        for (; next_block < stop; ++next_block) {
            uintptr_t block = 0;
            const size_t count = next_block == s.pool_block_ ? s.pool_cursor_ : 65536 * s.stride_;
            buffer.resize(count);
            if (!s.Value(s.pool_address_ + 16 + next_block * 8, &block) || !ui_capture::Pointer(block)
                || !s.Read(block, buffer.data(), count)) continue;
            for (size_t i = 0; i + s.text_offset_ <= count;) {
                const auto header = ui_capture::At<uint16_t>(buffer.data(), i + s.text_offset_ - 2);
                const size_t length = header >> s.shift_;
                const size_t bytes = length * ((header & 1) ? 2 : 1);
                const auto text = i + s.text_offset_;
                if (!length || text + bytes > count) break;
                const auto initial = buffer[text] | 32;
                if (!(header & 1) && length >= 3 && length <= 12
                    && (initial == 'g' || initial == 'h' || initial == 'm' || initial == 'e'
                        || initial == 'n' || initial == 'i' || initial == 't' || initial == 'c')) {
                    const auto id = (next_block << 16) | static_cast<uint32_t>(i / s.stride_);
                    for (size_t k = 0; k < keys.size(); ++k) {
                        if (names[k] || length != std::strlen(keys[k])
                            || _strnicmp(reinterpret_cast<const char*>(buffer.data()+text), keys[k], length)) continue;
                        const auto comparison = s.case_names_ ? ui_capture::At<uint32_t>(buffer.data(), i) : id;
                        if (!_stricmp(s.Name(comparison).c_str(), keys[k])) {
                            names[k] = comparison;
                            if (zoom_only && k == Ground) return true;
                        }
                    }
                }
                i = (text + bytes + s.stride_ - 1) / s.stride_ * s.stride_;
            }
            if (std::chrono::steady_clock::now() >= deadline) { ++next_block; break; }
        }
        if (next_block <= s.pool_block_) return false;
        last_cursor = s.pool_cursor_;
        return true;
    }

    static Id Identity(Session& s, uintptr_t address) {
        Object object{};
        ui_capture::Slot slot{};
        if (!s.Live(address, &object) || !s.GetObject(object.index, &slot, &object) || slot.object != address
            || (object.flags & 0x30)) return {};
        return {address, object.index, slot.serial, object.type};
    }
    static uintptr_t WeakField(Session& s, uintptr_t address, const FirstPerson::Fields& props, const char* child) {
        auto value = props.find(child);
        if (value == props.end() || value->second.size != 8 || value->second.type != "WeakObjectProperty") return 0;
        struct Weak { int32_t index, serial; } weak{};
        Object object{};
        ui_capture::Slot slot{};
        if (!s.Value(address + value->second.offset, &weak) || !weak.serial
            || !s.GetObject(weak.index, &slot, &object) || slot.serial != weak.serial) return 0;
        return slot.object;
    }
    static bool RefreshObjects(Session& s) {
        // Refresh on initial acquisition too. The welcome screen's cached
        // object table need not include the player or their mesh yet.
        int32_t count = 0;
        return s.Value(s.array_address_ + offsetof(ui_capture::ObjectArray, count), &count)
            && (count <= s.array_.count || s.CheckArray(s.array_address_));
    }
    // The local controller and its system registry can be created after the
    // login scan. Verify the camera in the registry before following a class.
    static Id CameraController(Session& s) {
        const auto& camera = s.Camera();
        const auto* core = Nested(s, s.Properties(camera.type), 0x100000, "CoreModule", "SPCameraCoreModule");
        if (!core) return {};
        const auto& props = s.Properties(s.player_.types.at("SPCameraCoreModule").address);
        return Identity(s, WeakField(s, camera.address + core->offset, props, "PlayerController"));
    }
    static Id GameSystem(Session& s, const char* name, const Id& cached = {}) {
        const auto type = s.player_.types.find(name);
        Object camera{};
        if (type == s.player_.types.end() || !s.CurrentCameraObject(type->second)
            || !s.Live(s.Camera(), &camera) || !camera.outer) return {};
        if (cached.type == type->second.address && s.CurrentCameraObject(cached, camera.outer)) return cached;

        struct Entry { uintptr_t type, instance; int32_t next, hash; };
        std::vector<Entry> entries;
        const auto lookup = [&](const Id& manager) -> Id {
            if (!manager.address || !s.CurrentCameraObject(manager)) return {};
            const auto& fields = s.Properties(manager.type);
            for (const char* table : {"m_mapGameSystem", "CollectedGameSystem"}) {
                const auto* map = FirstPerson::Field(fields, table, "MapProperty", 80, 0x100000);
                if (!map || !s.MapEntries(manager.address + map->offset, &entries)) continue;
                bool local = false;
                Id candidate{};
                for (const auto& entry : entries) {
                    if (entry.instance == s.Camera().address && entry.type == camera.type) local = true;
                    if (entry.type == type->second.address) candidate = Identity(s, entry.instance);
                }
                if (local && candidate.type == type->second.address) return candidate;
            }
            return {};
        };
        const auto registry = [&](const Id& owner) -> Id {
            if (!owner.address) return {};
            const auto manager = Identity(s, s.ObjectField(owner.address, s.Properties(owner.type), "GameSystemManager"));
            if (!manager.address || s.Path(manager.type) != "/Script/SPGameCore.SPGameSystemManager") return {};
            return manager;
        };
        auto live = registry(CameraController(s));
        if (!live.address) live = registry(Identity(s, camera.outer));
        if (const auto system = lookup(live); system.address) return system;
        for (const auto& manager : s.player_.managers) {
            if (manager == live) continue;
            if (const auto system = lookup(manager); system.address) return system;
        }
        Id found{};
        for (const auto& system : s.player_.systems) {
            if (system.type != type->second.address || !s.CurrentCameraObject(system, camera.outer)) continue;
            if (found.address) return {};
            found = system;
        }
        return found;
    }
    static Id ControllerPawn(Session& s, uintptr_t exclude = 0) {
        if (!RefreshObjects(s)) return {};
        const auto& camera = s.Camera();
        const auto& fields = s.Properties(camera.type);
        const auto nested = [&](uintptr_t address, const auto& members, const char* field,
                                const char* type, const char* child) -> uintptr_t {
            const auto found = s.player_.types.find(type);
            const auto it = members.find(field);
            if (found == s.player_.types.end() || it == members.end() || !s.CurrentCameraObject(found->second)
                || it->second.type != "StructProperty") return 0;
            const auto owner = found->second.address;
            int32_t size = 0;
            if (!s.Value(owner + s.super_offset_ + 0x18, &size) || it->second.size != size) return 0;
            const auto& props = s.Properties(owner);
            return WeakField(s, address + it->second.offset, props, child);
        };
        auto pawn = nested(camera.address, fields, "SystemCtx", "SPCameraSystemContext", "CurrentControllerPawn");
        if (pawn == exclude) pawn = 0;
        if (fields.contains("CoreModule") && s.player_.types.contains("SPCameraCoreModule")) {
            const auto& core = fields.at("CoreModule");
            const auto& type = s.player_.types.at("SPCameraCoreModule");
            int32_t size = 0;
            if (core.type == "StructProperty" && s.CurrentCameraObject(type)
                && s.Value(type.address + s.super_offset_ + 0x18, &size) && core.size == size) {
                const auto role = nested(camera.address + core.offset, s.Properties(type.address),
                                         "RoleSlotManageModule", "SPCameraRoleSlotManageModule", "CurrentPawn");
                if (role && role != exclude) {
                    if (pawn && pawn != role) return {};
                    pawn = role;
                }
            }
        }
        return pawn ? Identity(s, pawn) : Id{};
    }
    static Id RoleManager(Session& s, const Id& cached = {}) {
        const auto& camera = s.Camera();
        const auto& fields = s.Properties(camera.type);
        auto role = Identity(s, WeakField(s, camera.address, fields, "RoleManagerCache"));
        if (!role.address) {
            if (const auto* core = Nested(s, fields, 0x100000, "CoreModule", "SPCameraCoreModule"))
                role = Identity(s, WeakField(s, camera.address + core->offset,
                    s.Properties(s.player_.types.at("SPCameraCoreModule").address), "CachedRoleManager"));
        }
        // The camera's weak cache can be empty during vehicle possession.
        if (role.address && s.ClassName(role.type) == "SPRoleManagerSystem") return role;
        return GameSystem(s, "SPRoleManagerSystem", cached);
    }
    // The vehicle can own the controller and camera while the visible rider
    // remains the role manager's current character. Never use a horse's skull.
    static Mount Riding(Session& s, Event dispatch, const engine::Bindings& bindings) {
        if (!dispatch || !s.CameraCurrent() || !RefreshObjects(s)) return {};
        const auto role = RoleManager(s);
        if (!role.address) return {};
        Mount result{};
        result.role = role;
        // Include flying mounts when identifying the local rider.
        const auto detail = s.player_.types.find("Vr_GetRidingStateDetail");
        if (detail != s.player_.types.end() && s.CurrentCameraObject(detail->second, role.type)) {
            const auto& fn = detail->second;
            const auto& args = s.Properties(fn.address);
            const auto valid = [&](const char* name, int offset, unsigned flags) {
                const auto* arg = FirstPerson::Field(args, name, "BoolProperty", 1, 3);
                return arg && arg->owner == fn.address && arg->offset == offset && (arg->flags & 0x580) == flags;
            };
            if (args.size() == 3 && valid("Out_WithWings", 0, 0x180) && valid("Out_Grounded", 1, 0x180)
                && valid("ReturnValue", 2, 0x580) && s.FunctionFlags(fn, bindings.riding_detail, 3, 3, 0)) {
                result.state = fn;
                result.detailed = true;
                if (!result.Active(s, dispatch)) return {};
            }
        }
        const auto get = [&](const char* name, const auto& entries, const char* type, auto* result) {
            const auto it = s.player_.types.find(name);
            if (it == s.player_.types.end() || !s.CurrentCameraObject(it->second, role.type)) return false;
            const auto& args = s.Properties(it->second.address);
            const auto* ret = FirstPerson::Field(args, "ReturnValue", type, sizeof(*result), sizeof(*result));
            if (args.size() != 1 || !ret || ret->owner != it->second.address || (ret->flags & 0x580) != 0x580
                || !s.FunctionFlags(it->second, entries, 1, sizeof(*result), 0)) return false;
            dispatch(role.address, it->second.address, result);
            return true;
        };
        if (!result.detailed) {
            uint8_t riding = 0;
            if (!get("Vr_IsRidingState", bindings.riding, "BoolProperty", &riding) || riding != 1) return {};
            result.state = s.player_.types.at("Vr_IsRidingState");
        }
        uintptr_t rider = 0, horse = 0;
        if (!get("GetHorseActor", bindings.horse, "ObjectProperty", &horse) || !horse) {
            const auto subsystem = Identity(s, s.ObjectField(role.address, s.Properties(role.type), "VehicleSubsystem"));
            if (subsystem.address) horse = s.ObjectField(subsystem.address, s.Properties(subsystem.type), "CurrentVehicle");
        }
        result.horse = Identity(s, horse);
        if (!result.horse.address) return result;
        get("Ca_GetCurrentCharacter", bindings.current_character, "ObjectProperty", &rider);
        if (rider && rider != horse) result.rider = Identity(s, rider);
        if (!result.rider.address) result.rider = ControllerPawn(s, horse);
        if (result.rider.address) return result;
        // Both controller slots can point to the horse. Only accept a unique
        // local camera owner whose root is actually attached to that horse.
        for (const auto& proxy : s.player_.proxies) {
            if (!s.CurrentCameraObject(proxy)) continue;
            const auto& props = s.Properties(proxy.type);
            if (s.ObjectField(proxy.address, props, "CameraSystem") != s.Camera().address) continue;
            const auto owner = Identity(s, s.ObjectField(proxy.address, props, "OwnerCharacter"));
            if (!owner.address || owner.address == horse || !s.CurrentCameraObject(proxy, owner.address)) continue;
            const auto root = Identity(s, s.ObjectField(owner.address, s.Properties(owner.type), "RootComponent"));
            if (!root.address || !s.CurrentCameraObject(root, owner.address)) continue;
            const auto parent = Identity(s, s.ObjectField(root.address, s.Properties(root.type), "AttachParent"));
            if (!parent.address || !s.CurrentCameraObject(parent, horse)) continue;
            if (result.rider.address && result.rider != owner) { result.rider = {}; break; }
            result.rider = owner;
        }
        return result;
    }
    static bool IndoorActive(Session& s, Event dispatch, const engine::Bindings& bindings) {
        const auto it = s.player_.types.find("IsIndoorCameraActive");
        if (!dispatch || it == s.player_.types.end() || !s.CameraCurrent()
            || !s.CurrentCameraObject(it->second, s.Camera().type)) return false;
        const auto& args = s.Properties(it->second.address);
        const auto* ret = FirstPerson::Field(args, "ReturnValue", "BoolProperty", 1, 1);
        if (args.size() != 1 || !ret || ret->owner != it->second.address || (ret->flags & 0x580) != 0x580
            || !s.FunctionFlags(it->second, bindings.indoor_camera, 1, 1, 0)) return false;
        uint8_t result = 0;
        dispatch(s.Camera().address, it->second.address, &result);
        return result == 1;
    }
    struct PitchEdit {
        Id owner{}, target{};
        uintptr_t address = 0, pov = 0, target_field = 0;
        uint32_t list = 0;
        double degrees = 0;
        uintptr_t location = 0, fov = 0, aspect = 0;
        uintptr_t pending = 0, pending_target = 0, proxy_field = 0;
        Id controller{};
        // Ordinary edits are restricted to the active local POV.
        bool Matches(Session& s, uintptr_t manager, uintptr_t output) const {
            if (!address || manager != owner.address || output != pov || !s.CurrentCameraObject(owner)
                || !s.CurrentCameraObject(target)) return false;
            uintptr_t active = 0;
            return s.Value(target_field, &active) && active == target.address;
        }
        bool Apply(Session& s, uintptr_t manager, uintptr_t output) const {
            double input = 0;
            if (!Matches(s, manager, output) || !s.Value(address, &input)
                || !std::isfinite(input) || std::abs(input) > 360. || !Writable(address, sizeof(input))) return false;
            const double adjusted = Adjust(input, degrees);
            if (input == adjusted) return false;
            std::memcpy(reinterpret_cast<void*>(address), &adjusted, sizeof(adjusted));
            return true;
        }
        static double Adjust(double input, double tilt) {
            const double degrees = std::remainder(input, 360.);
            if (std::abs(degrees) >= 90.) return input;
            return input + (std::clamp(degrees + tilt, -89.99, 89.99) - degrees);
        }
    } pitch;

    const char* tilt_route = nullptr;
    uintptr_t tilt_type = 0;
    static bool CoreCamera(Session& s, uintptr_t target, const Id& controller, const Id& manager) {
        const auto& camera = s.Camera();
        const auto* core = Nested(s, s.Properties(camera.type), 0x100000, "CoreModule", "SPCameraCoreModule");
        if (!core || !s.CurrentCameraObject(controller)) return false;
        const auto& props = s.Properties(s.player_.types.at("SPCameraCoreModule").address);
        const auto base = camera.address + core->offset;
        return WeakField(s, base, props, "CameraActor") == target
            && WeakField(s, base, props, "PlayerController") == controller.address
            && WeakField(s, base, props, "PlayerCameraManager") == manager.address;
    }

    // Apply pitch to the local camera's output only. Controller rotation,
    // the spring arm, collision origin and previous frame remain game-owned.
    const char* Tilt(Session& s, const Id& pawn, double degrees, bool transition = false) {
        tilt_route = nullptr;
        pitch = {};
        if (!degrees && !mount.rider.address && !transition) return nullptr;
        if (!s.CurrentCameraObject(pawn)) return "Waiting for player view";
        auto controller = Identity(s, s.ObjectField(pawn.address, s.Properties(pawn.type), "Controller"));
        if (mount.rider.address || (transition && !controller.address)) {
            const auto local = CameraController(s);
            if (local.address) controller = local;
        }
        if (!controller.address) return "Waiting for player controller";
        const auto manager = Identity(s, s.ObjectField(controller.address, s.Properties(controller.type), "PlayerCameraManager"));
        if (!manager.address) return "Waiting for camera manager";
        const auto& fields = s.Properties(manager.type);
        if (s.ObjectField(manager.address, fields, "PCOwner") != controller.address) return "Waiting for local view";
        const auto* target = Nested(s, fields, 0x100000, "ViewTarget", "TViewTarget");
        const auto* list = FirstPerson::Field(fields, "ModifierList", "ArrayProperty", sizeof(ui_capture::Array), 0x100000);
        if (!target || !list) return "View tilt: camera modifier list unavailable";
        const auto& target_fields = s.Properties(s.player_.types.at("TViewTarget").address);
        const auto active = Identity(s, s.ObjectField(manager.address + target->offset, target_fields, "Target"));
        if (!active.address) return "Waiting for camera target";
        tilt_type = active.type;
        // The camera system can present a separate actor on behalf of the local
        // pawn. Match live owners rather than accepting every camera of its class.
        if (active.address == pawn.address) tilt_route = "Pawn";
        else if (active == mount.horse) tilt_route = "Horse";
        else if (active.address == s.ObjectField(manager.address, fields, "CameraManagerProxyActor"))
            tilt_route = "CameraManagerProxyActor";
        else if (CoreCamera(s, active.address, controller, manager)) tilt_route = "CoreModule.CameraActor";
        else {
            tilt_route = "Unmatched";
            return "View tilt paused outside player camera";
        }
        // Shipping FNames share a comparison index across spellings such as
        // POV and Pov. Preserve type, size and owner bounds.
        const auto member = [](const FirstPerson::Fields& properties, const char* name, const char* type,
                               size_t size, size_t limit) -> const ui_capture::Property* {
            for (const auto& [key, field] : properties)
                if (!_stricmp(key.c_str(), name)) return FirstPerson::Field(properties, key.c_str(), type, size, limit);
            return nullptr;
        };
        const auto* target_actor = member(target_fields, "Target", "ObjectProperty", sizeof(uintptr_t), target->size);
        if (!target_actor) target_actor = member(target_fields, "Target", "ObjectPtrProperty", sizeof(uintptr_t), target->size);
        const auto* pov = member(target_fields, "POV", "StructProperty", 0, target->size);
        if (!target_actor || !pov || pov->offset < target_actor->offset + target_actor->size)
            return "View tilt: camera POV unavailable";
        const auto info = s.player_.types.find("MinimalViewInfo");
        if (info == s.player_.types.end() || !s.CurrentCameraObject(info->second)) return "View tilt: view type unavailable";
        int32_t extent = 0;
        if (!s.Value(info->second.address + s.super_offset_ + 0x18, &extent) || extent != pov->size)
            return "View tilt: camera POV size mismatch";
        const auto& view = s.Properties(info->second.address);
        const auto* rotation = member(view, "Rotation", "StructProperty", 3 * sizeof(double), pov->size);
        if (!rotation) return "View rotation unavailable";
        const auto base = manager.address + target->offset;
        pitch = {manager, active, base + pov->offset + rotation->offset, base + pov->offset,
                 base + target_actor->offset, static_cast<uint32_t>(list->offset), degrees};
        if (mount.rider.address || transition) {
            const auto* location = member(view, "Location", "StructProperty", sizeof(FirstPerson::Vector), pov->size);
            const auto* fov = member(view, "FOV", "FloatProperty", sizeof(float), pov->size);
            if (!location || !fov || location->offset + location->size > rotation->offset
                || rotation->offset + rotation->size > fov->offset) return "Camera view fields unavailable";
            pitch.location = pitch.pov + location->offset;
            pitch.fov = pitch.pov + fov->offset;
            if (const auto* pending = Nested(s, fields, 0x100000, "PendingViewTarget", "TViewTarget");
                pending && pending->offset >= target->offset + target->size) {
                pitch.pending = manager.address + pending->offset + pov->offset;
                pitch.pending_target = manager.address + pending->offset + target_actor->offset;
                const auto proxy = fields.find("CameraManagerProxyActor");
                if (proxy != fields.end() && proxy->second.size == sizeof(uintptr_t)
                    && (proxy->second.type == "ObjectProperty" || proxy->second.type == "ObjectPtrProperty"))
                    pitch.proxy_field = manager.address + proxy->second.offset;
            }
            if (const auto* aspect = member(view, "AspectRatio", "FloatProperty", sizeof(float), pov->size))
                pitch.aspect = pitch.pov + aspect->offset;
            pitch.controller = controller;
        }
        return nullptr;
    }
    bool Current(Session& s) {
        if (!s.CameraCurrent()) return false;
        if (mount.rider.address) {
            if (mount.rider != actor || !pitch.Matches(s, pitch.owner.address, pitch.pov)) return false;
        } else if (ControllerPawn(s).address != actor.address) return false;
        if (!actor.address) return true;
        if (!s.CurrentCameraObject(actor) || (avatar.address && !s.CurrentCameraObject(avatar))
            || (body.address && !s.CurrentCameraObject(body)) || (proxy.address && !s.CurrentCameraObject(proxy))) return false;
        if (edits.empty()) return true;
        return Entries(s) && ReadBack(s);
    }

    struct Movement {
        Id root{};
        uintptr_t velocity = 0, location = 0, rotation = 0;
    } movement;
    bool Methods(Session& s, const engine::Bindings& bindings) {
        const auto method = [&](Id* id, const char* name, const std::vector<uintptr_t>& entries,
                                uint16_t extent, std::initializer_list<std::tuple<const char*, const char*, int, int>> args) {
            if (!s.player_.types.contains(name)) return false;
            *id = s.player_.types.at(name);
            if (!s.CurrentCameraObject(*id)) return false;
            const auto& fields = s.Properties(id->address);
            if (fields.size() != args.size()) return false;
            for (const auto& [label, type, offset, size] : args) {
                const auto* field = FirstPerson::Field(fields, label, type, size, extent);
                if (!field || field->owner != id->address || field->offset != offset || !(field->flags & 0x80)
                    || static_cast<bool>(field->flags & 0x400) != (std::string_view(label) == "ReturnValue")) return false;
            }
            const auto count = static_cast<uint8_t>(args.size());
            return s.FunctionFlags(*id, entries, count, extent, 0x4000000).has_value()
                || (extent == 9 && s.FunctionFlags(*id, entries, count, 12, 0x4000000).has_value())
                || (extent > 32 && s.FunctionFlags(*id, entries, count, (extent+7)&~7, 0x4000000).has_value());
        };
        parts_ready = method(&part, "GetSkeletalMeshPartComponent", bindings.mesh_part, 16,
                             {{"PartName","NameProperty",0,8},{"ReturnValue","ObjectProperty",8,8}});
        if (!method(&bone_index, "GetBoneIndex", bindings.bone_index, 12,
                    {{"BoneName","NameProperty",0,8},{"ReturnValue","IntProperty",8,4}})) bone_index = {};
        location_ready = method(&socket_location, "GetSocketLocation", bindings.socket_location, 32,
                      {{"InSocketName","NameProperty",0,8},{"ReturnValue","StructProperty",8,24}});
        if (!method(&actor_rotation, "K2_GetActorRotation", bindings.actor_rotation, 24,
                    {{"ReturnValue","StructProperty",0,24}})) actor_rotation = {};
        return method(&exists, "DoesSocketExist", bindings.socket_exists, 9,
                      {{"InSocketName","NameProperty",0,8},{"ReturnValue","BoolProperty",8,1}});
    }
    bool CanCall(Session& s, const Id& object, const Id& method) const {
        Object fn{};
        return event && object.address && method.address && s.CurrentCameraObject(object)
            && s.CurrentCameraObject(method) && s.Live(method.address, &fn) && s.IsA(object.type, fn.outer);
    }
    static Id Component(Session& s, const Id& owner, Event dispatch, const char* type,
                        const engine::Bindings& bindings = engine::bindings) {
        const auto it = s.player_.types.find(type);
        const auto method = s.player_.types.find("GetComponentByClass");
        if (!dispatch || it == s.player_.types.end() || method == s.player_.types.end()
            || !s.CurrentCameraObject(it->second) || !s.CurrentCameraObject(owner)) return {};
        const auto& fn = method->second;
        Object native{};
        if (!s.Live(fn, &native) || !s.IsA(owner.type, native.outer)) return {};
        const auto& fields = s.Properties(fn.address);
        const auto* cls = FirstPerson::Field(fields, "ComponentClass", "ClassProperty", 8, 16);
        const auto* ret = FirstPerson::Field(fields, "ReturnValue", "ObjectProperty", 8, 16);
        if (fields.size() != 2 || !cls || !ret || cls->owner != fn.address || ret->owner != fn.address
            || cls->offset != 0 || ret->offset != 8 || (cls->flags & 0x580) != 0x80 || (ret->flags & 0x580) != 0x580
            || !s.FunctionFlags(fn, bindings.component_by_class, 2, 16, 0x4000000)) return {};
        struct { uintptr_t type, result; } args{it->second.address, 0};
        dispatch(owner.address, fn.address, &args);
        const auto id = Identity(s, args.result);
        Object object{};
        if (!id.address || !s.IsA(id.type, args.type) || !s.Live(id.address, &object)
            || object.outer != owner.address) return {};
        return id;
    }
    static uintptr_t VectorField(Session& s, const Id& id, const char* name) {
        const auto* field = FirstPerson::Field(s.Properties(id.type), name, "StructProperty", sizeof(Vec), 0x100000);
        return field ? id.address + field->offset : 0;
    }
    void BindRoot(Session& s) {
        auto& m = movement;
        m.root = Identity(s, s.ObjectField(actor.address, s.Properties(actor.type), "RootComponent"));
        if (m.root.address && s.CurrentCameraObject(m.root, actor.address)) {
            m.location = VectorField(s, m.root, "RelativeLocation");
            m.velocity = VectorField(s, m.root, "ComponentVelocity");
            m.rotation = VectorField(s, m.root, "RelativeRotation");
        }
    }
    bool LocalMesh(Session& s, const Id& mesh) const {
        return mesh.address && (s.CurrentCameraObject(mesh, actor.address)
            || (avatar.address && s.CurrentCameraObject(avatar, actor.address) && s.CurrentCameraObject(mesh, avatar.address)));
    }
    static bool FitPair(const Vec& head, const Vec& tip, const Vec& left, const Vec& right,
                        FirstPerson::Settings* result) {
        Vec up{}, mid{}, across{};
        double axis = 0, width = 0;
        for (size_t i = 0; i < 3; ++i) {
            up[i] = tip[i] - head[i];
            mid[i] = (left[i] + right[i]) * .5 - head[i];
            across[i] = right[i] - left[i];
            axis += up[i]*up[i];
            width += across[i]*across[i];
        }
        axis = std::sqrt(axis);
        width = std::sqrt(width);
        if (!(axis > 3 && axis < 40 && width > 1 && width < 15)) return false;
        // Project onto the skull's own up axis so a tilted pose at equip
        // time doesn't become a permanent error in the camera height.
        double height = 0, length = 0, tilt = 0;
        for (size_t i = 0; i < 3; ++i) {
            height += mid[i]*up[i]/axis;
            tilt += across[i]*up[i]/axis;
            length += mid[i]*mid[i];
        }
        if (!(height >= -2 && height <= 16 && length <= 400 && std::abs(tilt) < width*.45)) return false;
        // A sideways shift of the eye midpoint is not forward depth.
        // Project perpendicular to the skull axis and the line between eyes.
        const Vec normal{across[1]*up[2] - across[2]*up[1],
                         across[2]*up[0] - across[0]*up[2],
                         across[0]*up[1] - across[1]*up[0]};
        const double depth = std::abs(mid[0]*normal[0] + mid[1]*normal[1] + mid[2]*normal[2])
                           / std::hypot(normal[0], normal[1], normal[2]);
        if (!(depth > 0 && depth <= 18)) return false;
        result->height = height;
        result->forward = depth;
        return true;
    }
    Vec SocketLocation(Name key, uintptr_t mesh = 0) const {
        struct { Name key; Vec point; } args{key, {}};
        event(mesh ? mesh : body.address, socket_location.address, &args);
        return args.point;
    }
    ULONGLONG gameplay_until = 0;
    bool collar = false;
    double handoff = 0;
    FirstPerson::Settings ride_fit{};
    Name ride_anchor = 0;
    // The four regular gameplay modifiers do not run on the horse or in
    // EP_EXPLORE_SPECIAL_MOVEMENT. Follow the same live anchor on those paths.
    bool ApplyView(Session& s, uintptr_t manager, uintptr_t output, const FirstPerson::Settings& settings,
                   float dt, bool dismount = false) {
        const bool riding = mount.rider.address != 0;
        const bool pending = output && output == pitch.pending;
        if (!output || manager != pitch.owner.address || (output != pitch.pov && !pending)
            || !pitch.location || !pitch.fov || !s.CameraCurrent()
            || !s.CurrentCameraObject(actor) || !s.CurrentCameraObject(body) || !event) return false;
        const bool gameplay = !riding && !dismount && gameplay_until > GetTickCount64();
        const bool anchored = riding || dismount || (pending && gameplay);
        if (gameplay && ControllerPawn(s) != actor) return false;
        if (pending && !anchored) return false;
        if (!pitch.Matches(s, manager, pitch.pov)) {
            // Possession can switch the target between the game tick and
            // this pass. Only accept another verified target of this manager.
            if (!dismount && !gameplay) return false;
            const auto previous = pitch;
            if (Tilt(s, actor, 0., true) || pitch.owner != previous.owner || pitch.pov != previous.pov
                || (pending && pitch.pending != output) || !pitch.Matches(s, manager, pitch.pov)) {
                pitch = previous;
                return false;
            }
        }
        // Traversal and dismounts can blend two POVs after the modifier
        // pass. Apply the same ownership checks to the incoming endpoint.
        if (pending) {
            uintptr_t target = 0, local_proxy = 0;
            if (!s.Value(pitch.pending_target, &target) || !target) return false;
            if (target != actor.address && target != pitch.target.address
                && !(pitch.proxy_field && s.Value(pitch.proxy_field, &local_proxy)
                     && target == local_proxy && Identity(s, target).address)
                && !CoreCamera(s, target, pitch.controller, pitch.owner)) return false;
        }
        if (dismount) {
            // Only bridge the same local character while possession returns.
            auto pawn = ControllerPawn(s, mount.horse.address);
            if (!pawn.address && mount.horse.address) pawn = ControllerPawn(s);
            if (pawn.address) {
                if (pawn != actor && pawn != mount.horse) return false;
            } else if (mount.rider != actor || (pitch.target != actor && pitch.target != mount.horse)) {
                // Between possessions, only an explicit view of the existing
                // rider or mount identifies the character unambiguously.
                return false;
            }
        } else if (riding && (actor != mount.rider || (mount.horse.address && !s.CurrentCameraObject(mount.horse))
                   || !mount.Active(s, event))) return false;
        const auto offset = output - pitch.pov;
        Vec rotation{}, eye{};
        float fov = 0;
        if (!s.Value(pitch.address + offset, &rotation) || !s.Value(pitch.location + offset, &eye)
            || !s.Value(pitch.fov + offset, &fov) || !std::isfinite(rotation[0]) || !std::isfinite(rotation[1])) return false;
        const bool sockets = location_ready && s.CurrentCameraObject(socket_location);
        const double yaw = rotation[1];
        Vec origin{};
        const auto eye_at = [yaw](Vec socket, const FirstPerson::Settings& fit) {
            const auto reach = FirstPerson::ActorOffset(fit)[0];
            socket[0] += std::cos(yaw * FirstPerson::radians) * reach;
            socket[1] += std::sin(yaw * FirstPerson::radians) * reach;
            socket[2] += fit.height;
            return socket;
        };
        if (anchored) {
            if (!anchor || !sockets) return false;
            origin = SocketLocation(anchor);
            if (origin == Vec{}) return false;
            // A fresh on-foot eye fit can differ during the dismount pose.
            // Keep the rider's calibration until the blend has handed over.
            if ((!dismount && !pending) || ride_anchor != anchor) {
                ride_fit = settings;
                ride_anchor = anchor;
            }
            const auto rider = eye_at(origin, ride_fit);
            const auto distance = std::hypot(rider[0]-eye[0], rider[1]-eye[1], rider[2]-eye[2]);
            if (!std::isfinite(distance) || distance > 2000) return false;
            // Ignore the game's third-person pullback. Once the foot profile
            // reaches the eyes, ease between two *live* poses, never a frozen frame.
            const bool near_eyes = !riding && !pending && distance < 6. && fov > 1 && fov < 179;
            if (!pending && !near_eyes) handoff = 0;
            const double t = pending ? 0. : handoff * handoff * (3. - 2. * handoff);
            if (near_eyes && dt > 0 && dt < .2f)
                handoff = std::min(1., handoff + dt / .16);
            if (t < 1.) {
                if (!Writable(pitch.location + offset, sizeof(Vec)) || !Writable(pitch.fov + offset, sizeof(float))) return false;
                for (size_t i = 0; i < eye.size(); ++i) eye[i] = std::lerp(rider[i], eye[i], t);
                fov = near_eyes ? std::lerp(static_cast<float>(ride_fit.fov), fov, static_cast<float>(t)) : static_cast<float>(ride_fit.fov);
                std::memcpy(reinterpret_cast<void*>(pitch.location + offset), &eye, sizeof(eye));
                std::memcpy(reinterpret_cast<void*>(pitch.fov + offset), &fov, sizeof(fov));
            }
            // On a mount, preserve the game's complete rotation and controls.
            if (pending || riding) return true;
        } else if (gameplay && sockets && anchor) {
            origin = SocketLocation(anchor);
            if (origin != Vec{}) {
                // The camera pass can be a pose ahead of the visible torso.
                // Follow the neck on the rendered copy through braking and
                // acceleration, retaining the calibrated eye offset.
                if (body_ready && anchor == names[Neck] && view_pose.address
                    && s.CurrentCameraObject(view_pose, actor.address)) {
                    const auto visible = SocketLocation(anchor, view_pose.address);
                    if (visible != Vec{} && std::hypot(visible[0]-origin[0], visible[1]-origin[1], visible[2]-origin[2]) < 45.)
                        origin = visible;
                }
                const auto target = eye_at(origin, settings);
                const double error = std::hypot(eye[0]-target[0], eye[1]-target[1], eye[2]-target[2]);
                if (error > (body_ready ? .001 : 1.) && error < (gameplay ? 2000. : 50.) && Writable(pitch.location, sizeof(Vec))) {
                    const auto t = body_ready ? 1. : std::min(1., (error - 1.) / 3.);
                    for (size_t i = 0; i < eye.size(); ++i) eye[i] = std::lerp(eye[i], target[i], t);
                    std::memcpy(reinterpret_cast<void*>(pitch.location), &eye, sizeof(eye));
                }
            }
        }
        return true;
    }
    void FitEyes(Session& s, FirstPerson::Settings* result) const {
        result->height = 4;
        result->forward = FirstPerson::Settings{}.forward;
        if (!location_ready || !names[Head] || !CanCall(s, body, exists) || !CanCall(s, body, socket_location))
            return;
        const auto head = SocketLocation(names[Head]);
        const bool tip = HasSocket(names[Tip]);
        if (!tip && !HasSocket(names[Neck])) return;
        auto top = SocketLocation(names[tip ? Tip : Neck]);
        if (!tip) for (size_t i = 0; i < 3; ++i) top[i] = 2*head[i]-top[i];
        const double size = std::hypot(top[0]-head[0], top[1]-head[1], top[2]-head[2]);
        if (!(size > 3 && size < 40)) return;
        // Keep the eye midpoint at its measured height. Scale only the
        // clearance in front of it with the skull, never with stance or FOV.
        const double scale = std::clamp(size / (tip ? 14. : 9.), .55, 1.5);
        if (HasSocket(names[Left]) && HasSocket(names[Right])
            && FitPair(head, top, SocketLocation(names[Left]), SocketLocation(names[Right]), result)) {
            // The eye corners measure the front of the face. They never
            // become the camera's attachment point.
            if (HasSocket(names[InnerLeft]) && HasSocket(names[InnerRight])) {
                const auto left = SocketLocation(names[InnerLeft]), right = SocketLocation(names[InnerRight]);
                FirstPerson::Settings corners{};
                const auto span = std::hypot(right[0]-left[0], right[1]-left[1], right[2]-left[2]);
                if (span > 1 && span < 7 && FitPair(head, top, left, right, &corners)
                    && corners.forward > result->forward && corners.forward < result->forward + 10
                    && std::abs(corners.height - result->height) < 3) {
                    result->forward = corners.forward + span*.25;
                    return;
                }
            }
            result->forward += 3. * scale;
            return;
        }
        result->height *= scale;
        result->forward *= scale;
    }

    // Calibrate from the skull. On some rigs it trails the torso
    // as soon as the character moves, so track the neck from the first frame.
    Id fitted_body{};
    std::optional<FirstPerson::Settings> neck_fit;

    void FitCamera(Session& s, FirstPerson::Settings* result) {
        const bool sockets = location_ready && CanCall(s, body, exists) && CanCall(s, body, socket_location);
        collar = sockets && HasSocket(names[Neck]);
        if (!CanCall(s, actor, actor_rotation)) actor_rotation = {};
        if (body != fitted_body) {
            fitted_body = body;
            neck_fit.reset();
            handoff = 0;
            ride_anchor = 0;
        }
        anchor = names[Head];
        if (!collar || !neck_fit) {
            FitEyes(s, result);
            if (!collar) return;
            const auto head = SocketLocation(names[Head]), neck = SocketLocation(names[Neck]);
            const double rise = head[2] - neck[2];
            if (head == Vec{} || neck == Vec{} || !(rise > 2 && rise < 24)) return;
            neck_fit = *result;
            neck_fit->height += rise;
        }
        anchor = names[Neck];
        result->height = neck_fit->height;
        result->forward = neck_fit->forward;
    }

    Id Mesh(Session& s, Name name) const {
        if (!name || !avatar.address || !s.CurrentCameraObject(avatar) || !s.CurrentCameraObject(part)) return {};
        struct { Name key; uintptr_t value; } args{name, 0};
        event(avatar.address, part.address, &args);
        const auto id = Identity(s, args.value);
        return LocalMesh(s, id) ? id : Id{};
    }
    bool HasSocket(Name name) const {
        if (!name) return false;
        struct { Name key; uint8_t result; } args{name, 0};
        event(body.address, exists.address, &args);
        return args.result == 1;
    }
    // Only authorize the Lua body for the rider/pawn and controller we
    // actually calibrated. A camera proxy or the horse is never the avatar.
    void BindViewBody(Session& s) {
        if (!s.CurrentCameraObject(actor) || !LocalMesh(s, body) || !s.CurrentCameraObject(pitch.controller)
            || !pitch.Matches(s, pitch.owner.address, pitch.pov)) return ReleaseViewBody();
        view_actor = s.ObjectName(actor.address);
        view_controller = s.ObjectName(pitch.controller.address);
        if (view_actor.empty() || view_controller.empty()) return ReleaseViewBody();
        if (!body_ready || (view_pose.address && s.CurrentCameraObject(view_pose, actor.address))) return;
        // The Lua body owns one poseable driver snapped to the main mesh.
        // Resolve it at maintenance time, never by enumerating the world.
        view_pose = {};
        const auto* children = FirstPerson::Field(s.Properties(body.type), "AttachChildren", "ArrayProperty", 16, 0x100000);
        ui_capture::Array list{};
        std::array<uintptr_t, 128> parts{};
        if (!children || !RefreshObjects(s) || !s.Value(body.address + children->offset, &list)
            || list.count < 1 || list.count > list.capacity || list.count > static_cast<int>(parts.size())
            || !ui_capture::Pointer(list.data) || !s.Read(list.data, parts.data(), list.count*sizeof(uintptr_t))) return;
        for (int i = 0; i < list.count; ++i) {
            const auto part = Identity(s, parts[i]);
            if (!part.address || !s.CurrentCameraObject(part, actor.address)
                || s.Path(part.type) != "/Script/Engine.PoseableMeshComponent"
                || s.ObjectField(part.address, s.Properties(part.type), "AttachParent") != body.address
                || !CanCall(s, part, socket_location)) continue;
            if (view_pose.address) { view_pose = {}; return; }
            view_pose = part;
        }
    }
    void ReleaseViewBody() {
        view_pose = {};
        view_actor.clear();
        view_controller.clear();
        body_ready = false;
    }

    // The local proxy owns a runtime TMap of entry point IDs to instanced
    // structs. Never touch the shared data asset or system-wide profiles.
    struct Slot {
        unsigned char key[16];
        uintptr_t type, instance;
        int32_t next, hash;
    };
    static_assert(sizeof(Slot) == 40);
    std::vector<Slot> slots;
    // Sprint and user zoom can blend their own camera positions over the
    // state modifier. Only change the local proxy's scalar/vector values.
    // The curve assets, collision settings and map storage stay untouched.
    struct PositionEdit {
        uintptr_t address = 0;
        size_t length = 0;
        std::array<unsigned char, sizeof(FirstPerson::Vector)> before{}, after{};
    };
    struct SocketEdit {
        uintptr_t instance, type, enabled, socket;
        Name key, before;
        uint8_t was_enabled;
        std::vector<PositionEdit> position{};
        bool indoor = false, sprint_only = false;
    };
    std::vector<SocketEdit> edits;
    struct ThirdProfile {
        bool sprint = false, indoor = false, zoom = false, unlock_pitch = false, center = false;
        std::optional<float> fov;
        std::optional<std::array<float, 2>> length;
        std::optional<std::array<Vec, 2>> framing;
        bool operator==(const ThirdProfile&) const = default;
    };
    Name indoor_zoom = 0;
    // Sample the character's original profile before installing the wider
    // pitch limits. The close camera is almost, but not exactly, centered.
    struct Framing {
        struct Point { double side = 0, limit = 0; };
        Point close{}, mid{}, distant{};
        bool ready = false;
        double weight = 0;
        double Shift(double angle, double side, double dt) {
            const auto& a = side < mid.side ? close : mid;
            const auto& b = side < mid.side ? mid : distant;
            const double zoom = b.side > a.side ? std::clamp((side-a.side)/(b.side-a.side), 0., 1.) : 1.;
            const double limit = std::lerp(a.limit, b.limit, zoom);
            const double t = std::clamp((angle-limit) / 25., 0., 1.);
            const double target = t*t*(3.-2.*t);
            weight = dt > 0 && dt < .25 ? std::lerp(weight, target, -std::expm1(-dt/.065)) : target;
            if (std::abs(weight-target) < .0001) weight = target;
            return weight * std::clamp(side-close.side, 0., distant.side-close.side);
        }
    } framing;
    bool ReadFraming(Session& s, const Slot& slot, size_t extent) {
        BindRoot(s);
        if (!movement.location) return false;
        const auto& fields = s.Properties(slot.type);
        const auto* zoom = Nested(s, fields, extent, "ZoomCfg", "SPZoomInputEntryPointExtConfig");
        if (!zoom) return false;
        const auto& zoom_fields = s.Properties(s.player_.types.at("SPZoomInputEntryPointExtConfig").address);
        const auto point = [&](const char* key, Framing::Point* result, bool standard = false) {
            const auto* basic = Nested(s, standard ? fields : zoom_fields, standard ? extent : zoom->size, key, "CameraBasicConfig");
            if (!basic) return false;
            const auto& props = s.Properties(s.player_.types.at("CameraBasicConfig").address);
            const auto* offset = FirstPerson::Field(props, "SocketOffset", "StructProperty", sizeof(Vec), basic->size);
            const auto* limits = FirstPerson::Field(props, "PitchLimit", "StructProperty", 16, basic->size);
            const auto base = slot.instance + (standard ? 0 : zoom->offset) + basic->offset;
            Vec socket{};
            std::array<double,2> range{};
            if (!offset || !limits || !s.Value(base+offset->offset, &socket) || !s.Value(base+limits->offset, &range)
                || !(range[1] > 0 && range[1] < 89.9 && socket[1] >= 0 && socket[1] < 200)) return false;
            *result = {socket[1], range[1]};
            return true;
        };
        return point("DefaultCamera", &framing.distant, true) && point("CloseCamera", &framing.close)
            && point("MidCamera", &framing.mid) && framing.close.side < framing.mid.side && framing.mid.side <= framing.distant.side;
    }

    // At steep pitch the camera's forward offset is also visible on screen.
    // Keep the native height, rotation and FOV and align the sightline with
    // the capsule centre as the camera moves directly under the character.
    void CenterView(Session& s, uintptr_t manager, uintptr_t output, double dt) {
        Vec rotation{}, eye{}, root{};
        if (!framing.ready || !pitch.location || !pitch.Matches(s,manager,output)
            || !s.CurrentCameraObject(actor) || !s.CurrentCameraObject(movement.root,actor.address)
            || !s.Value(pitch.address,&rotation) || !std::isfinite(rotation[0]) || !std::isfinite(rotation[1])) return;
        const double angle = std::remainder(rotation[0],360.);
        if (angle <= framing.close.limit && !framing.weight) return;
        if (!s.Value(pitch.location,&eye) || !s.Value(movement.location,&root)
            || !(std::hypot(eye[0]-root[0],eye[1]-root[1],eye[2]-root[2]) < 450.)) return;
        const double yaw = rotation[1] * FirstPerson::radians;
        const double x = -std::sin(yaw), y = std::cos(yaw);
        const double side = (eye[0]-root[0])*x + (eye[1]-root[1])*y;
        const double lateral = framing.Shift(angle, side, dt);
        const double t = std::clamp((angle - 65.) / (FirstPerson::pitch_limits[1] - 65.), 0., 1.);
        const double vertical = t*t*(3.-2.*t);
        const double shift = std::lerp(lateral, side, vertical);
        double advance = 0.;
        if (vertical > 0.) {
            const double forward = (eye[0]-root[0])*y - (eye[1]-root[1])*x;
            advance = vertical * ((eye[2]-root[2]) / std::tan(angle * FirstPerson::radians) - forward);
        }
        if ((!shift && !advance) || !Writable(pitch.location, sizeof(Vec))) return;
        eye[0] += advance*y - shift*x;
        eye[1] -= advance*x + shift*y;
        std::memcpy(reinterpret_cast<void*>(pitch.location), &eye, sizeof(eye));
    }
    std::ptrdiff_t bound_entries = 0;
    static constexpr float ramp_in = 1.e-10f, ramp_out = 10000.f;
    uintptr_t table = 0;
    int32_t key_offset = 0;
    Name anchor = 0;

    static const ui_capture::Property* Nested(Session& s, const FirstPerson::Fields& fields,
                                               size_t size, const char* field, const char* type) {
        const auto it = s.player_.types.find(type);
        int32_t extent = 0;
        if (it == s.player_.types.end() || !s.CurrentCameraObject(it->second)
            || !s.Value(it->second.address + s.super_offset_ + 0x18, &extent) || extent <= 0) return nullptr;
        return FirstPerson::Field(fields, field, "StructProperty", extent, size);
    }
    bool PlanPositions(Session& s, SocketEdit* entry, size_t extent, const FirstPerson::Settings& settings,
                       const ThirdProfile* third = nullptr) {
        const auto& fields = s.Properties(entry->type);
        const auto stage = [&](uintptr_t address, const auto& value) {
            PositionEdit edit{address, sizeof(value)};
            static_assert(sizeof(value) <= sizeof(edit.after));
            if (!s.Read(address, edit.before.data(), edit.length)) return false;
            if constexpr (sizeof(value) == 1) if (edit.before[0] > 1) return false;
            std::memcpy(edit.after.data(), &value, edit.length);
            entry->position.push_back(edit);
            return true;
        };
        const auto profile = [&](uintptr_t base, const FirstPerson::Fields& parent, size_t limit, const char* name,
                                 double t = 1.) {
            const auto* basic = Nested(s, parent, limit, name, "CameraBasicConfig");
            if (!basic) return false;
            const auto& props = s.Properties(s.player_.types.at("CameraBasicConfig").address);
            const auto put = [&](const char* key, const char* type, const auto& value) {
                const auto* p = FirstPerson::Field(props, key, type, sizeof(value), basic->size);
                return p && stage(base + basic->offset + p->offset, value);
            };
            if (third) {
                if (third->fov && !put("DefaultFOV", "FloatProperty", *third->fov)) return false;
                if (third->unlock_pitch && !put("PitchLimit", "StructProperty", std::array{-89.9, 89.9})) return false;
                if (third->length && !put("SpringLength", "FloatProperty",
                        std::lerp(third->length->front(), third->length->back(), static_cast<float>(t)))) return false;
                if (third->framing) {
                    auto offset = third->framing->front();
                    for (size_t i = 0; i < offset.size(); ++i)
                        offset[i] = std::lerp(offset[i], third->framing->back()[i], t);
                    if (!put("SocketOffset", "StructProperty", offset)) return false;
                }
                return true;
            }
            const auto start = entry->position.size();
            if (!put("SpringLength", "FloatProperty", 0.f)
                || !put("DefaultFOV", "FloatProperty", static_cast<float>(settings.fov))
                || !put("SocketOffset", "StructProperty", FirstPerson::Vector{})
                || !put("TargetOffset", "StructProperty", FirstPerson::Vector{})
                || !put("ActorOffset", "StructProperty", FirstPerson::ActorOffset(settings))) {
                entry->position.resize(start);
                return false;
            }
            if (entry->indoor) put("PitchLimit", "StructProperty", FirstPerson::pitch_limits);
            for (const auto* key : {"bEnableHorizontalLag", "bEnableVerticalLag", "bEnableRotLag"})
                put(key, "BoolProperty", uint8_t{0});
            return true;
        };
        if (!entry->socket && entry->enabled) {
            // The sprint entry is a continuously evaluated layer with its
            // own default activation, separate from bEnableSpeedModify.
            if (const auto* active = FirstPerson::Field(fields, "bIsDefaultRunning", "BoolProperty", 1, extent))
                stage(entry->instance + active->offset, uint8_t{0});
            // Already-running speed layers can still blend the pitch curve
            // over a zero-length arm. A zero interpolation speed may snap
            // to the target, so use a tiny positive ramp and release quickly.
            const auto* acc = FirstPerson::Field(fields, "SpeedAccInterpSpeed", "FloatProperty", sizeof(float), extent);
            const auto* dec = FirstPerson::Field(fields, "SpeedDccInterpSpeed", "FloatProperty", sizeof(float), extent);
            const auto start = entry->position.size();
            if (acc && dec && acc->offset + acc->size <= dec->offset
                && (!stage(entry->instance + acc->offset, ramp_in)
                    || !stage(entry->instance + dec->offset, ramp_out))) {
                entry->position.resize(start);
            }
        }
        if (third && !entry->indoor) return true;
        // Indoor exploration uses ECS_NONE. No state modifier will correct a
        // missing default profile, so never attach just the socket there.
        if (!profile(entry->instance, fields, extent, "DefaultCamera") && entry->indoor) return false;
        const auto* zoom = Nested(s, fields, extent, "ZoomCfg", "SPZoomInputEntryPointExtConfig");
        if (zoom) {
            const auto& props = s.Properties(s.player_.types.at("SPZoomInputEntryPointExtConfig").address);
            const auto address = entry->instance + zoom->offset;
            float mid = 1.f;
            if (third && third->zoom) {
                // The office ships with zoom off and a distinct Interior channel.
                // Let the game interpolate the three native positions on scroll.
                const auto* tag = FirstPerson::Field(props, "ZoomTag", "NameProperty", sizeof(Name), zoom->size);
                const auto* split = FirstPerson::Field(props, "ZoomMidValue", "FloatProperty", 4, zoom->size);
                if (!tag || !s.Value(address + tag->offset, &indoor_zoom) || !indoor_zoom || indoor_zoom > UINT32_MAX
                    || s.Name(static_cast<uint32_t>(indoor_zoom)) != "Interior" || !split
                    || !s.Value(address + split->offset, &mid) || !(mid >= 0.f && mid <= 1.f)) return false;
            }
            const bool close_ok = profile(address, props, zoom->size, "CloseCamera", 0.);
            const bool mid_ok = profile(address, props, zoom->size, "MidCamera", mid);
            if (third && (!close_ok || !mid_ok)) return false;
            if (!third || third->zoom) {
                const auto* on = FirstPerson::Field(props, "bZoomEnabled", "BoolProperty", 1, zoom->size);
                if ((!on || !stage(address + on->offset, static_cast<uint8_t>(third != nullptr))) && third) return false;
            }
        } else if (third && third->zoom) return false;
        if (entry->indoor) {
            if (const auto* observe = Nested(s, fields, extent, "ObserveCfg", "SPObserveCameraEntryPointExtConfig"))
                if (!profile(entry->instance + observe->offset, s.Properties(s.player_.types.at("SPObserveCameraEntryPointExtConfig").address),
                             observe->size, "ObserveCamera", 0.) && third) return false;
        }
        return true;
    }
    bool ReadBack(Session& s) const {
        // A newly streamed profile can occupy a previously empty map slot.
        if (bound_entries != std::count_if(slots.begin(), slots.end(), [](const Slot& slot) { return slot.type != 0; }))
            return false;
        for (const auto& edit : edits) {
            if (!Owns(edit)) return false;
            if (edit.indoor || edit.sprint_only) {
                // The indoor profile can reload without replacing the pawn,
                // attachment or proxy. Check the geometry in that case too.
                for (const auto& change : edit.position) {
                    auto value = change.after;
                    if (!s.Read(change.address, value.data(), change.length) || value != change.after) return false;
                }
            }
            if (!edit.enabled) continue;
            if (!edit.socket) {
                uint8_t speed = 0;
                if (edit.sprint_only && (!s.Value(edit.enabled, &speed) || speed != 0)) return false;
                continue;
            }
            Name current = 0;
            uint8_t flag = 0;
            if (!s.Value(edit.enabled, &flag) || flag != 1
                || !s.Value(edit.socket, &current) || current != anchor) return false;
        }
        return true;
    }

    static bool Gameplay(const std::string& key, bool battle) {
        if (battle) return key == "EP_IN_BATTLE_VELOCITY_STATE" || key == "EP_IN_BATTLE_STRAFE_STATE";
        return key == "EP_EXPLORE_VELOCITY_STATE" || key == "EP_EXPLORE_STRAFE_VELOCITY_STATE"
            || key == "EP_EXPLORE_STRAFE_VELOCITY_2_STATE" || key == "EP_EXPLORE_INDOOR";
    }
    bool Entries(Session& s) {
        return s.CurrentCameraObject(proxy) && s.MapEntries(table, &slots, 512);
    }
    bool Owns(const SocketEdit& edit) const {
        return std::any_of(slots.begin(), slots.end(), [&](const Slot& slot) {
            return slot.type == edit.type && slot.instance == edit.instance
                && ui_capture::At<Name>(slot.key, key_offset) == edit.key;
        });
    }
    static bool Writable(uintptr_t address, size_t count) {
        MEMORY_BASIC_INFORMATION region{};
        return VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region))
            && region.State == MEM_COMMIT && region.Type == MEM_PRIVATE && region.Protect == PAGE_READWRITE
            && count <= region.RegionSize - (address - reinterpret_cast<uintptr_t>(region.BaseAddress));
    }

    bool Attach(Session& s, const FirstPerson::Settings& settings = {}, const ThirdProfile* third = nullptr) {
        if (!edits.empty()) return false;
        framing = {};
        indoor_zoom = 0;
        if (!third && (!anchor || (anchor != names[Head] && !(neck_fit && anchor == names[Neck])))) return false;
        if (!proxy.address || !s.CurrentCameraObject(proxy) || !s.player_.types.contains("SP_EntryPointID")) return false;
        const auto key_type = s.player_.types.at("SP_EntryPointID");
        int32_t size = 0;
        if (!s.CurrentCameraObject(key_type) || !s.Value(key_type.address + s.super_offset_ + 0x18, &size)
            || size != static_cast<int32_t>(sizeof(Slot::key))) return false;
        const auto& id_fields = s.Properties(key_type.address);
        const auto* key = FirstPerson::Field(id_fields, id_fields.contains("ID") ? "ID" : "Id", "NameProperty", sizeof(Name), size);
        const auto* map = FirstPerson::Field(s.Properties(proxy.type), "EntryPointConfigMap", "MapProperty", 0, 0x100000);
        if (!key || !map || map->size < 48) return false;
        table = proxy.address + map->offset;
        key_offset = key->offset;
        if (!Entries(s)) return false;
        std::set<std::string> seen;
        std::vector<SocketEdit> pending;
        for (const auto& slot : slots) {
            const auto id = ui_capture::At<Name>(slot.key, key_offset);
            if (!id || id > UINT32_MAX) continue;
            const auto name = s.Name(static_cast<uint32_t>(id));
            const bool battle = !settings.native_combat && Gameplay(name, true);
            const bool sprint = name == "EP_EXPLORE_SPEED_MODIFY";
            const bool indoor = name == "EP_EXPLORE_INDOOR";
            const bool center = third && third->center && (third->indoor ? indoor : name == "EP_EXPLORE_VELOCITY_STATE");
            if (third ? !center && !(sprint && third->sprint) && !(indoor && third->indoor)
                      : !sprint && !battle && !Gameplay(name, false)) continue;
            if (!seen.insert(name).second || !ui_capture::Pointer(slot.instance) || !ui_capture::Pointer(slot.type)) return false;
            const auto expected = sprint ? "/Script/SPGameFramework.SPCameraSpeedModifyEntryPointConfigStruct"
                                : battle ? "/Script/SPGameFramework.SPInBattleCameraStateEntryPointConfigStruct"
                                         : "/Script/SPGameFramework.SPExploreCameraStateEntryPointConfigStruct";
            if (s.Path(slot.type) != expected || !s.Value(slot.type + s.super_offset_ + 0x18, &size)
                || size <= 0 || size > 65536 || !Writable(slot.instance, size)) {
                if (sprint) continue;
                return false;
            }
            if (center) {
                framing.ready = ReadFraming(s, slot, size);
                if (!indoor) continue;
            }
            const auto& fields = s.Properties(slot.type);
            if (third && indoor) {
                SocketEdit edit{slot.instance, slot.type, 0, 0, id, 0, 0};
                edit.indoor = true;
                if (!PlanPositions(s, &edit, size, settings, third)) return false;
                pending.push_back(std::move(edit));
                continue;
            }
            if (sprint) {
                const auto* speed = FirstPerson::Field(fields, "bEnableSpeedModify", "BoolProperty", 1, size);
                uint8_t original = 0;
                if (!speed || !s.Value(slot.instance + speed->offset, &original) || original > 1) continue;
                SocketEdit edit{slot.instance, slot.type, slot.instance + speed->offset, 0, id, 0, original};
                edit.sprint_only = third != nullptr;
                PlanPositions(s, &edit, size, settings, third);
                pending.push_back(std::move(edit));
                if (third) continue;
                // Sprint has its own attachment even when speed zoom is off.
                if (!fields.contains("bAttachToSocket") || !fields.contains("AttachSocketName")) continue;
            }
            const auto* flag = FirstPerson::Field(fields, battle ? "bAttachSocket" : "bAttachToSocket", "BoolProperty", 1, size);
            const auto* socket = FirstPerson::Field(fields, battle ? "AttachSocket" : "AttachSocketName", "NameProperty", 8, size);
            if (!flag || !socket || flag->offset >= socket->offset || socket->offset % 4) return false;
            SocketEdit edit{slot.instance, slot.type, slot.instance + flag->offset,
                            slot.instance + socket->offset, id, 0, 0};
            if (!s.Value(edit.enabled, &edit.was_enabled) || !s.Value(edit.socket, &edit.before)
                || edit.was_enabled > 1) return false;
            edit.indoor = indoor;
            if (!battle && !sprint && !PlanPositions(s, &edit, size, settings)) return false;
            pending.push_back(std::move(edit));
        }
        if (third && ((pending.empty() && (!framing.ready || third->sprint))
            || (third->indoor && !seen.contains("EP_EXPLORE_INDOOR")))) return false;
        if (!third && (!seen.contains("EP_EXPLORE_VELOCITY_STATE") || !seen.contains("EP_EXPLORE_STRAFE_VELOCITY_STATE")
            || (!settings.native_combat && (!seen.contains("EP_IN_BATTLE_VELOCITY_STATE")
                || !seen.contains("EP_IN_BATTLE_STRAFE_STATE"))))) return false;
        edits = std::move(pending);
        bound_entries = std::count_if(slots.begin(), slots.end(), [](const Slot& slot) { return slot.type != 0; });
        for (const auto& e : edits) {
            for (const auto& change : e.position)
                std::memcpy(reinterpret_cast<void*>(change.address), change.after.data(), change.length);
            if (e.socket && e.before != anchor) std::memcpy(reinterpret_cast<void*>(e.socket), &anchor, sizeof(anchor));
            const uint8_t enabled = e.socket ? 1 : 0;
            if (e.enabled && e.was_enabled != enabled) *reinterpret_cast<uint8_t*>(e.enabled) = enabled;
        }
        if (ReadBack(s)) return true;
        Detach(s);
        return false;
    }
    bool Detach(Session& s) {
        if (edits.empty()) return true;
        if (!s.CurrentCameraObject(proxy)) { edits.clear(); return true; }
        if (!Entries(s)) return false;
        std::erase_if(edits, [&](const SocketEdit& edit) {
            if (!Owns(edit)) return true;
            for (const auto& change : edit.position) {
                auto value = change.after;
                if (!s.Read(change.address, value.data(), change.length)) return false;
                if (value != change.after || value == change.before) continue;
                if (!Writable(change.address, change.length)) return false;
                std::memcpy(reinterpret_cast<void*>(change.address), change.before.data(), change.length);
            }
            if (!edit.enabled) return true;
            Name current = 0;
            uint8_t flag = 0;
            if (!s.Value(edit.enabled, &flag) || (edit.socket && !s.Value(edit.socket, &current))) return false;
            // Restore only the attachment we still own. A game-side retarget
            // owns both the new name and its activation flag.
            if (edit.socket && current != anchor) return true;
            if (edit.socket && current != edit.before && !Writable(edit.socket, sizeof(Name))) return false;
            if (flag == (edit.socket ? 1 : 0) && flag != edit.was_enabled) {
                if (!Writable(edit.enabled, 1)) return false;
                *reinterpret_cast<uint8_t*>(edit.enabled) = edit.was_enabled;
            }
            if (edit.socket && current != edit.before)
                std::memcpy(reinterpret_cast<void*>(edit.socket), &edit.before, sizeof(Name));
            return true;
        });
        return edits.empty();
    }
    bool Restore(Session& s) {
        ReleaseViewBody();
        return Detach(s);
    }
    const char* BindMainMesh(Session& s, bool has_socket_method) {
        const auto mesh = Identity(s, s.ObjectField(actor.address, s.Properties(actor.type), "Mesh"));
        if (!LocalMesh(s, mesh)) return "Waiting for the character mesh";
        if (!has_socket_method || !CanCall(s, mesh, exists) || !location_ready || !CanCall(s, mesh, socket_location))
            return "Socket method unavailable";
        // GetBoneIndex can be absent from an early scan. The live class
        // chain and the head socket check in Bind are sufficient in that case.
        if (!CanCall(s, mesh, bone_index)) {
            auto type = mesh.type;
            for (int depth = 0; ; ++depth) {
                if (!type || depth >= 32) return "Waiting for the skeletal mesh";
                if (s.Path(type) == "/Script/Engine.SkinnedMeshComponent") break;
                if (!s.Value(type + s.super_offset_, &type)) return "Waiting for the skeletal mesh";
            }
        }
        body = mesh;
        return nullptr;
    }
    const char* Bind(Session& s, const StateModifier& modifier, bool proxy_only = false) {
        event = reinterpret_cast<Event>(modifier.dispatch);
        proxy = avatar = body = {};
        parts_ready = false;
        anchor = 0;
        if (mount.state.address && !mount.rider.address)
            return mount.horse.address ? "Waiting for mounted rider" : "Waiting for the local mount";
        const auto previous = actor;
        actor = mount.rider.address ? mount.rider : ControllerPawn(s);
        if (!actor.address) return "Waiting for the local player";
        if (actor.address != previous.address || actor.serial != previous.serial) {
            // Character assets and field names may have been appended since
            // the title screen. Refresh only this view session's caches.
            if (!s.CheckPool(s.pool_address_)) {
                actor = {};
                return "Waiting for player camera data";
            }
            s.properties_.clear();
        }
        movement = {};
        const bool has_socket_method = Methods(s, engine::bindings);
        if (!mount.rider.address) proxy = Component(s, actor, event, "SPCameraProxyComponent");
        const auto local = [&](const Id& id) {
            if (!id.address || !s.CurrentCameraObject(id)) return false;
            const auto& fields = s.Properties(id.type);
            return s.ObjectField(id.address, fields, "OwnerCharacter") == actor.address
                && s.ObjectField(id.address, fields, "CameraSystem") == s.Camera().address;
        };
        if (!local(proxy)) proxy = {};
        if (!proxy.address && !mount.rider.address) {
            for (const auto& id : s.player_.proxies) {
                if (!local(id)) continue;
                if (proxy.address) return "Multiple local camera proxies";
                proxy = id;
            }
        }
        if (proxy_only) return proxy.address ? nullptr : "Local camera proxy unavailable";
        const auto type = s.player_.types.find("SPPawnAvatarComponent");
        avatar = Identity(s, WeakField(s, actor.address, s.Properties(actor.type), "PawnAvatarComponent"));
        if (!avatar.address || type == s.player_.types.end() || !s.CurrentCameraObject(type->second)
            || !s.CurrentCameraObject(avatar, actor.address) || !s.IsA(avatar.type, type->second.address))
            avatar = Component(s, actor, event, "SPPawnAvatarComponent");
        if (!avatar.address) {
            for (const auto& id : s.player_.avatars) {
                Object object{};
                if (!s.CurrentCameraObject(id) || !s.Live(id.address, &object) || object.outer != actor.address) continue;
                if (avatar.address) return "Multiple local avatars";
                avatar = id;
            }
        }
        if (parts_ready) body = Mesh(s, names.back());
        // A newly spawned pawn can have a fully animated Mesh before its
        // modular part accessor is available. Require a local skeletal owner
        // and validated socket functions before using that mesh as the anchor.
        if (!body.address) {
            if (const auto* error = BindMainMesh(s, has_socket_method)) return error;
        }
        if (!has_socket_method) return "Socket method unavailable";
        // Eye calibration requires an actual head bone.
        if (!HasSocket(names[Head])) return "Waiting for head bone";
        if (CanCall(s, body, bone_index)) {
            struct { Name key; int32_t result; } bone{names[Head],-1};
            event(body.address, bone_index.address, &bone);
            if (bone.result < 0) return "Waiting for head bone";
        }
        if (mount.rider.address && (!location_ready || !CanCall(s, body, socket_location))) return "Rider socket location unavailable";
        if (!proxy.address && !mount.rider.address) return "Local camera proxy unavailable";
        if (!avatar.address) return "Local avatar unavailable";
        return nullptr;
    }
};

// Benched characters can stay alive but reject a release until the team
// change finishes. Keep their cleanup separate from the new local camera.
struct PreviousView {
    PlayerView::Id camera;
    PlayerView player;
    FirstPerson modifier;

    static bool Separate(const PlayerView& old, const FirstPerson& view, const PlayerView::Id& current) {
        if (!old.actor.address || !current.address || current == old.actor || current == old.mount.horse) return false;
        for (size_t i = 0; i < view.handles.size(); ++i)
            if (view.handles[i] && (!old.proxy.address || view.owners[i] != old.proxy)) return false;
        return true;
    }
    bool Restore(PlayerView::Session& s) {
        const bool restored = player.Restore(s);
        const bool released = camera != s.Camera() || modifier.Release(s, player.proxy);
        return restored && released;
    }
};
}
