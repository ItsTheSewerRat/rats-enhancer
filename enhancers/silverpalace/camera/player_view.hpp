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
        bool operator==(const Mount&) const = default;
    } mount;
    Id refreshed_for{};
    // Even a full scan can be stale if it completed before the player
    // spawned. Allow one new scan per missing pawn, never every frame.
    bool NeedsPlayerRefresh() {
        if (!actor.address || (avatar.address && (proxy.address || mount.rider.address))) {
            refreshed_for = {};
            return false;
        }
        if (actor.address == refreshed_for.address && actor.serial == refreshed_for.serial
            && actor.index == refreshed_for.index && actor.type == refreshed_for.type) return false;
        refreshed_for = actor;
        return true;
    }
    Id component{}, socket_location{};
    Id hide_bone{}, show_bone{}, bone_hidden{};
    Id bone_index{};
    bool bone_ready = false, owns_head = false;
    bool HasOverrides() const { return owns_head || !hidden.empty() || !edits.empty(); }
    bool component_ready = false;
    Id part{}, visible{}, visibility{}, exists{};
    Event event = nullptr;
    const char* issue = nullptr;
    bool hide_ready = false;
    std::vector<Id> hidden;
    static constexpr std::array keys{"head", "Face", "Hair", "Hat", "Hair2",
                                     "HairWorld", "HairFight", "HairInCombat",
                                     "eyeBall_l", "eyeBall_r", "head_tip_end", "neck_01", "insideeye_l", "insideeye_r", "Ground", "MainBody"};
    enum Landmark : size_t { Head, Face, Hair, Hat, Left = 8, Right, Tip, Neck, InnerLeft, InnerRight, Ground };
    bool location_ready = false;
    std::array<Name, keys.size()> names{};
    uint32_t next_block = 0, last_cursor = 0;
    uintptr_t previous_pool = 0;
    std::vector<unsigned char> buffer;

    // Look up existing FNames without adding names to the game. A bounded
    // batch runs only while acquiring the character, never on a movement tick.
    bool FindNames(Session& s, bool zoom_only = false) {
        if (previous_pool != s.pool_address_) {
            names = {};
            previous_pool = s.pool_address_;
            next_block = last_cursor = 0;
        }
        if (zoom_only ? names[Ground] != 0 : names[Head] && names[Face] && names[Hair] && names[Hat] && names[Left] && names[Right] && names[Tip] && names[Neck]
            && names[InnerLeft] && names[InnerRight] && names.back()) return true;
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
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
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
                    && (initial == 'g' || initial == 'h' || initial == 'f' || initial == 'm' || initial == 'e' || initial == 'n' || initial == 'i')) {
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
        if (!dispatch || !s.CameraCurrent() || !s.player_.types.contains("Vr_IsRidingState")) return {};
        const auto& camera = s.Camera();
        const auto& fields = s.Properties(camera.type);
        auto role = Identity(s, WeakField(s, camera.address, fields, "RoleManagerCache"));
        if (!role.address) {
            if (const auto* core = Nested(s, fields, 0x100000, "CoreModule", "SPCameraCoreModule"))
                role = Identity(s, WeakField(s, camera.address + core->offset,
                    s.Properties(s.player_.types.at("SPCameraCoreModule").address), "CachedRoleManager"));
        }
        if (!role.address) return {};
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
        uint8_t riding = 0;
        uintptr_t rider = 0, horse = 0;
        if (!get("Vr_IsRidingState", bindings.riding, "BoolProperty", &riding) || riding != 1 || !RefreshObjects(s)
            || !get("Ca_GetCurrentCharacter", bindings.current_character, "ObjectProperty", &rider)
            || !get("GetHorseActor", bindings.horse, "ObjectProperty", &horse) || !rider || rider == horse) return {};
        const auto character = Identity(s, rider);
        return character.address ? Mount{character, Identity(s, horse), role, s.player_.types.at("Vr_IsRidingState")} : Mount{};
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
                || (extent == 9 && s.FunctionFlags(*id, entries, count, 12, 0x4000000).has_value());
        };
        const auto parts = method(&part, "GetSkeletalMeshPartComponent", bindings.mesh_part, 16,
                      {{"PartName","NameProperty",0,8},{"ReturnValue","ObjectProperty",8,8}});
        bone_ready = bindings.visual_bone_option
            && method(&hide_bone, "HideBoneByName", bindings.hide_bone, 9,
                      {{"BoneName","NameProperty",0,8},{"PhysBodyOption","ByteProperty",8,1}})
            && method(&show_bone, "UnHideBoneByName", bindings.show_bone, 8, {{"BoneName","NameProperty",0,8}})
            && method(&bone_hidden, "IsBoneHiddenByName", bindings.bone_hidden, 9,
                      {{"BoneName","NameProperty",0,8},{"ReturnValue","BoolProperty",8,1}});
        if (!method(&bone_index, "GetBoneIndex", bindings.bone_index, 12,
                    {{"BoneName","NameProperty",0,8},{"ReturnValue","IntProperty",8,4}})) bone_index = {};
        component_ready = method(&component, "GetComponentByClass", bindings.component_by_class, 16,
                      {{"ComponentClass","ClassProperty",0,8},{"ReturnValue","ObjectProperty",8,8}});
        location_ready = method(&socket_location, "GetSocketLocation", bindings.socket_location, 32,
                      {{"InSocketName","NameProperty",0,8},{"ReturnValue","StructProperty",8,24}});
        hide_ready = parts && method(&visible, "IsVisible", bindings.mesh_visible, 1, {{"ReturnValue","BoolProperty",0,1}})
            && method(&visibility, "SetVisibility", bindings.mesh_visibility, 2,
                      {{"bNewVisibility","BoolProperty",0,1},{"bPropagateToChildren","BoolProperty",1,1}});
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
    Id Component(Session& s, const char* type) const {
        const auto it = s.player_.types.find(type);
        if (!component_ready || it == s.player_.types.end() || !s.CurrentCameraObject(it->second)
            || !CanCall(s, actor, component)) return {};
        struct { uintptr_t type, result; } args{it->second.address, 0};
        event(actor.address, component.address, &args);
        const auto id = Identity(s, args.result);
        Object object{};
        if (!id.address || !s.IsA(id.type, args.type) || !s.Live(id.address, &object)
            || object.outer != actor.address) return {};
        return id;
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
    Vec SocketLocation(Name key) const {
        struct { Name key; Vec point; } args{key, {}};
        event(body.address, socket_location.address, &args);
        return args.point;
    }
    // Vehicle exploration has no EModifyCameraStateAvailableEPID. Use the
    // current frame's native rotation and the rider's animated world socket.
    bool RideView(Session& s, uintptr_t manager, uintptr_t output, const FirstPerson::Settings& settings) const {
        if (!mount.rider.address || actor != mount.rider || !anchor || !location_ready || !pitch.location || !pitch.fov
            || !pitch.Matches(s, manager, output) || !s.CameraCurrent() || !s.CurrentCameraObject(actor)
            || (mount.horse.address && !s.CurrentCameraObject(mount.horse))
            || !s.CurrentCameraObject(body) || !s.CurrentCameraObject(socket_location) || !event) return false;
        Vec rotation{}, previous{};
        if (!s.Value(pitch.address, &rotation) || !s.Value(pitch.location, &previous)
            || !std::isfinite(rotation[1]) || !Writable(pitch.location, sizeof(Vec)) || !Writable(pitch.fov, sizeof(float))) return false;
        // Dismount can happen between the periodic owner checks. Stop at
        // once even when the game retains its proxy as the live view target.
        if (!s.CurrentCameraObject(mount.role) || !s.CurrentCameraObject(mount.state, mount.role.type)) return false;
        uint8_t riding = 0;
        event(mount.role.address, mount.state.address, &riding);
        if (riding != 1) return false;
        auto eye = SocketLocation(anchor);
        if (eye == Vec{}) return false;
        const auto yaw = rotation[1] * (3.141592653589793 / 180.);
        eye[0] += std::cos(yaw) * settings.forward * .60;
        eye[1] += std::sin(yaw) * settings.forward * .60;
        eye[2] += settings.height;
        const auto distance = std::hypot(eye[0]-previous[0], eye[1]-previous[1], eye[2]-previous[2]);
        if (!std::isfinite(distance) || distance > 2000) return false;
        const auto fov = static_cast<float>(settings.fov);
        std::memcpy(reinterpret_cast<void*>(pitch.location), &eye, sizeof(eye));
        std::memcpy(reinterpret_cast<void*>(pitch.fov), &fov, sizeof(fov));
        return true;
    }
    void FitEyes(Session& s, FirstPerson::Settings* result) const {
        result->height = 4;
        result->forward = FirstPerson::Settings{}.forward;
        if (!location_ready || !anchor || anchor != names[Head] || !CanCall(s, body, exists) || !CanCall(s, body, socket_location))
            return;
        const auto head = SocketLocation(anchor);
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

    // A hidden skull can trail the animated torso on some rigs. Preserve
    // the eye fit measured before hiding it and change anchors only once.
    Id fitted_body{};
    FirstPerson::Settings neck_fit{};
    bool neck_available = false, follow_neck = false;

    bool CheckNeck(Session& s, const FirstPerson::Settings* initial = nullptr) {
        if (follow_neck || anchor != names[Head] || (!initial && !neck_available)
            || !CanCall(s, body, socket_location)) return false;
        const auto head = SocketLocation(names[Head]), neck = SocketLocation(names[Neck]);
        const double rise = head[2] - neck[2];
        if (initial) {
            if (!(rise > 2 && rise < 24)) return false;
            neck_fit = *initial;
            neck_fit.height += rise;
            neck_available = true;
        }
        const double separation = std::hypot(head[0]-neck[0], head[1]-neck[1]);
        follow_neck = separation > 16 && separation < 100 && std::abs(rise) < 30;
        return follow_neck;
    }

    void FitCamera(Session& s, FirstPerson::Settings* result) {
        if (body.address != fitted_body.address || body.serial != fitted_body.serial || body.index != fitted_body.index) {
            fitted_body = body;
            neck_available = follow_neck = false;
        }
        if (!follow_neck) {
            FitEyes(s, result);
            if (!location_ready || !CanCall(s, body, exists) || !HasSocket(names[Neck])
                || !CheckNeck(s, result)) return;
        }
        anchor = names[Neck];
        result->height = neck_fit.height;
        result->forward = neck_fit.forward;
    }

    Id Mesh(Session& s, Name name) const {
        if (!name || !avatar.address || !s.CurrentCameraObject(avatar) || !s.CurrentCameraObject(part)) return {};
        struct { Name key; uintptr_t value; } args{name, 0};
        event(avatar.address, part.address, &args);
        auto id = Identity(s, args.value);
        Object object{};
        if (!id.address || !s.Live(id.address, &object)
            || (object.outer != actor.address && object.outer != avatar.address)) return {};
        return id;
    }
    bool HasSocket(Name name) const {
        if (!name) return false;
        struct { Name key; uint8_t result; } args{name, 0};
        event(body.address, exists.address, &args);
        return args.result == 1;
    }
    bool Visible(const Id& mesh) const {
        uint8_t result = 0;
        event(mesh.address, visible.address, &result);
        return result != 0;
    }
    bool SetVisible(const Id& mesh, bool show) const {
        uint8_t args[2]{static_cast<uint8_t>(show), 0};
        event(mesh.address, visibility.address, args);
        return Visible(mesh) == show;
    }
    // Face, hair and hat are separate components. The body mesh also
    // contains vertices weighted to the skull. Leave neck_01 and the rest
    // of the hierarchy visible. PBO_None is verified in the registration table.
    std::optional<bool> HeadHidden(Session& s) const {
        if (!bone_ready || !names[Head] || !CanCall(s, body, bone_hidden)) return {};
        struct { Name bone; uint8_t result; } args{names[Head], 0xff};
        event(body.address, bone_hidden.address, &args);
        if (args.result > 1) return {};
        return args.result != 0;
    }
    void HideHead(Session& s) {
        if (HeadHidden(s) == false && CanCall(s, body, hide_bone) && CanCall(s, body, show_bone)) {
            struct { Name bone; uint8_t physics; } args{names[Head], 0};
            event(body.address, hide_bone.address, &args);
            owns_head = true;
        }
        if (!hide_ready || !body.address || !s.CurrentCameraObject(visible) || !s.CurrentCameraObject(visibility)) return;
        std::erase_if(hidden, [&](const Id& held) { return !s.CurrentCameraObject(held); });
        for (size_t i = Face; i < Left; ++i) {
            const auto mesh = Mesh(s, names[i]);
            if (!mesh.address || mesh.address == body.address) continue;
            if (!Visible(mesh)) continue;
            if (SetVisible(mesh, false) && std::none_of(hidden.begin(), hidden.end(),
                [&](const Id& held) { return held.address == mesh.address && held.serial == mesh.serial; }))
                hidden.push_back(mesh);
        }
    }
    bool RestoreHead(Session& s) {
        if (owns_head) {
            if (!s.CurrentCameraObject(body)) owns_head = false;
            else if (const auto hidden_now = HeadHidden(s)) {
                if (!*hidden_now) owns_head = false;
                else if (CanCall(s, body, show_bone)) {
                    Name bone = names[Head];
                    event(body.address, show_bone.address, &bone);
                    owns_head = HeadHidden(s) != false;
                }
            }
        }
        if (hidden.empty()) return !owns_head;
        if (!s.CurrentCameraObject(visible) || !s.CurrentCameraObject(visibility)) return false;
        std::erase_if(hidden, [&](const Id& mesh) {
            Object object{};
            return !s.CurrentCameraObject(mesh) || !s.Live(mesh.address, &object)
                || (object.outer != actor.address && object.outer != avatar.address)
                || Visible(mesh) || SetVisible(mesh, true);
        });
        return hidden.empty() && !owns_head;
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
                || !put("SocketOffset", "StructProperty", FirstPerson::SocketOffset(settings))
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
        if (!third && (!anchor || (anchor != names[Head] && !(follow_neck && anchor == names[Neck])))) return false;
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
        const auto restored = RestoreHead(s);
        return Detach(s) && restored;
    }
    const char* Bind(Session& s, const StateModifier& modifier, bool proxy_only = false) {
        event = reinterpret_cast<Event>(modifier.dispatch);
        proxy = avatar = body = {};
        hide_ready = false;
        anchor = 0;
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
        const bool has_socket_method = Methods(s, engine::bindings);
        if (!mount.rider.address) proxy = Component(s, "SPCameraProxyComponent");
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
        avatar = Component(s, "SPPawnAvatarComponent");
        if (!avatar.address) {
            for (const auto& id : s.player_.avatars) {
                Object object{};
                if (!s.CurrentCameraObject(id) || !s.Live(id.address, &object) || object.outer != actor.address) continue;
                if (avatar.address) return "Multiple local avatars";
                avatar = id;
            }
        }
        if (hide_ready) body = Mesh(s, names.back());
        if (!body.address) body = Identity(s, s.ObjectField(actor.address, s.Properties(actor.type), "Mesh"));
        if (!body.address) return "Waiting for the character mesh";
        if (!has_socket_method) return "Socket method unavailable";
        // Start on the skull for eye calibration. FitCamera selects the tracking bone.
        if (!HasSocket(names[Head])) return "Waiting for head bone";
        if (CanCall(s, body, bone_index)) {
            struct { Name key; int32_t result; } bone{names[Head],-1};
            event(body.address, bone_index.address, &bone);
            if (bone.result < 0) return "Waiting for head bone";
        }
        anchor = names[Head];
        if (mount.rider.address && (!location_ready || !CanCall(s, body, socket_location))) return "Rider socket location unavailable";
        if (!proxy.address && !mount.rider.address) return "Local camera proxy unavailable";
        if (!avatar.address) return "Local avatar unavailable";
        if (!hide_ready) return "Avatar visibility method unavailable";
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
