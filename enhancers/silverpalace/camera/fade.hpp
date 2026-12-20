// SPDX-License-Identifier: MIT
#pragma once
#include "player_view.hpp"

namespace silverpalace::camera {
// Story and case inspection disable the character material collection through
// SilverUtility. This mask is independent of the camera's collision requests.
struct MaterialDither {
    bool active = false;
    bool Update(ui_capture::Session& s, const engine::Bindings& bindings, bool suppress, FirstPerson::ProcessEvent event) {
        if (!suppress && !active) return true;
        const auto& types = s.player_.types;
        const auto receiver = types.find("Default__SilverUtility");
        const auto method = types.find("SetCameraDitherState");
        if (!event || !bindings.material_reason || receiver == types.end() || method == types.end()) return false;
        const auto& object = receiver->second;
        const auto& fn = method->second;
        ui_capture::Slot slot{};
        ui_capture::Object live{};
        if (!s.GetObject(object.index, &slot, &live) || slot.object != object.address || slot.serial != object.serial
            || live.type != object.type || !(live.flags & 0x10) || !s.CurrentCameraObject(fn, object.type)) return false;
        const auto& args = s.Properties(fn.address);
        const auto* state = FirstPerson::Field(args, "State", "BoolProperty", 1, 2);
        const auto* reason = FirstPerson::Field(args, "Reason", "EnumProperty", 1, 2);
        if (args.size() != 2 || !state || !reason || state->owner != fn.address || reason->owner != fn.address
            || state->offset != 0 || reason->offset != 1 || (state->flags & 0x580) != 0x80
            || (reason->flags & 0x8000582) != 0x8000182
            || !s.FunctionFlags(fn, bindings.material_dither, 2, 2, 0x4000000 | 0x2000)) return false;
        // The native bool is positive: false suppresses, true releases our bit.
        std::array<uint8_t, 2> params{static_cast<uint8_t>(!suppress), bindings.material_reason};
        event(object.address, fn.address, params.data());
        active = suppress;
        return true;
    }
};

// A character can also opt into renderer dithering on its skinned components.
// Only visit the controller pawn and the camera's two current dither sets.
// In particular, do not disable r.DitherByCamera for scenery.
struct MeshDither {
    using Id = ui_capture::Identity;
    using Session = ui_capture::Session;
    static constexpr uint8_t off = 2; // Validated against EDitherByCameraOption.
    Id method{}, character{}, skinned{}, primitive{}, scene{}, avatar_type{}, scene_npc{}, crowd{};
    int32_t option = 0, children = 0, mesh = 0;
    std::array<int32_t, 2> targets{};
    struct Edit { Id component; uint8_t before; };
    std::vector<Edit> edits;
    const char* issue = nullptr;

    bool Resolve(Session& s, const engine::Bindings& bindings) {
        issue = "option values";
        if (!bindings.mesh_dither_options) return false;
        const auto find = [&](const char* name, Id* out) {
            const auto it = s.player_.types.find(name);
            if (it == s.player_.types.end() || !s.CurrentCameraObject(it->second)) { issue = name; return false; }
            *out = it->second;
            return true;
        };
        Id fn{};
        issue = "component ownership";
        if (!find("Character", &character) || !find("SkinnedMeshComponent", &skinned)
            || !find("SceneComponent", &scene) || !find("PrimitiveComponent", &primitive)
            || !find("SetDitherByCameraOption", &fn) || !s.CurrentCameraObject(fn, primitive.address)
            || !s.IsA(skinned.address, primitive.address)) return false;
        const auto& args = s.Properties(fn.address);
        issue = "setter parameters";
        const auto* arg = FirstPerson::Field(args, "NewOption", "EnumProperty", 1, 1);
        if (args.size() != 1 || !arg || arg->owner != fn.address || (arg->flags & 0x580) != 0x80) return false;
        issue = "setter registration";
        if (!s.FunctionFlags(fn, bindings.mesh_dither, 1, 1, 0)) return false;
        const auto* mode = FirstPerson::Field(s.Properties(primitive.address), "DitherByCameraOption", "EnumProperty", 1, 0x100000);
        const auto* attached = FirstPerson::Field(s.Properties(scene.address), "AttachChildren", "ArrayProperty", 16, 0x100000);
        if (!mode || !attached) { issue = !mode ? "DitherByCameraOption" : "AttachChildren"; return false; }
        option = mode->offset;
        children = attached->offset;
        // Shipping FNames can use a different spelling of Mesh. A missing
        // optional body pointer must not disable unrelated NPC components.
        mesh = 0;
        for (const auto& [key, body] : s.Properties(character.address))
            if (!_stricmp(key.c_str(), "Mesh") && body.size == 8
                && (body.type == "ObjectProperty" || body.type == "ObjectPtrProperty")) mesh = body.offset;
        method = fn;
        find("SPPawnAvatarComponent", &avatar_type);
        find("SceneNPCActor", &scene_npc);
        find("HumanFlowActor", &crowd);
        issue = nullptr;
        const auto* core = PlayerView::Nested(s, s.Properties(s.Camera().type), 0x100000, "CoreModule", "SPCameraCoreModule");
        if (!core) return true;
        const auto* collision = PlayerView::Nested(s, s.Properties(s.player_.types.at("SPCameraCoreModule").address),
                                                  core->size, "CollisionModule", "SPCameraCollisionModule");
        if (!collision) return true;
        const auto& props = s.Properties(s.player_.types.at("SPCameraCollisionModule").address);
        constexpr std::array names{"ActorsNeedDitherBody", "ActorsNeedDitherArm"};
        for (size_t i = 0; i < names.size(); ++i)
            if (const auto* set = FirstPerson::Field(props, names[i], "SetProperty", 80, collision->size))
                targets[i] = core->offset + collision->offset + set->offset;
        return true;
    }

    bool Update(Session& s, const Id& pawn, bool enable, FirstPerson::ProcessEvent event) {
        if (!method.address) return true;
        if (!event || !s.CurrentCameraObject(method, primitive.address) || !s.CurrentCameraObject(primitive)
            || !s.CurrentCameraObject(skinned) || !s.CurrentCameraObject(character) || !s.CurrentCameraObject(scene))
            return edits.empty();
        const auto set = [&](const Id& id, uint8_t value) {
            auto arg = value;
            event(id.address, method.address, &arg);
            uint8_t result = 0;
            return s.CurrentCameraObject(id) && s.Value(id.address + option, &result) && result == value;
        };
        std::vector<Id> wanted;
        if (enable && s.CameraCurrent()) {
            struct ActorSlot { uintptr_t actor; int32_t next, hash; };
            std::vector<ActorSlot> entries;
            std::vector<uintptr_t> actors, pending;
            if (pawn.address && s.CurrentCameraObject(pawn)) actors.push_back(pawn.address);
            for (auto offset : targets) {
                if (!offset || !s.MapEntries(s.Camera().address + offset, &entries, 128)) continue;
                for (const auto& entry : entries) if (entry.actor) actors.push_back(entry.actor);
            }
            std::sort(actors.begin(), actors.end());
            actors.erase(std::unique(actors.begin(), actors.end()), actors.end());
            for (auto actor : actors) {
                const auto owner = PlayerView::Identity(s, actor);
                if (!owner.address) continue;
                const bool standard = s.IsA(owner.type, character.address);
                const bool npc = (scene_npc.address && s.CurrentCameraObject(scene_npc) && s.IsA(owner.type, scene_npc.address))
                    || (crowd.address && s.CurrentCameraObject(crowd) && s.IsA(owner.type, crowd.address));
                if (!standard && !npc) continue;
                pending.clear();
                const auto add = [&](uintptr_t part) {
                    if (part && pending.size() < 96 && std::find(pending.begin(), pending.end(), part) == pending.end())
                        pending.push_back(part);
                };
                const auto add_list = [&](uintptr_t address) {
                    ui_capture::Array list{};
                    std::array<uintptr_t, 64> parts{};
                    if (!s.Value(address, &list) || list.count <= 0 || list.count > list.capacity
                        || list.count > 64 || !s.Read(list.data, parts.data(), list.count * sizeof(uintptr_t))) return;
                    for (int j = 0; j < list.count; ++j) add(parts[j]);
                };
                // Clothing and the rendered body may be siblings of the skeletal
                // root, or owned by the avatar component instead of the actor.
                const auto& fields = s.Properties(owner.type);
                add(s.ObjectField(actor, fields, "RootComponent"));
                if (npc) {
                    const auto leader = s.ObjectField(actor, fields, "LeaderMesh");
                    add(leader ? leader : PlayerView::Component(s, owner, event, "SkinnedMeshComponent").address);
                    if (const auto* follow = FirstPerson::Field(fields, "FollowMeshes", "ArrayProperty", 16, 0x100000))
                        add_list(actor + follow->offset);
                }
                uintptr_t avatar = 0, root = 0;
                if (standard) {
                    if (mesh && s.Value(actor + mesh, &root)) add(root);
                    if (!root) add(PlayerView::Component(s, owner, event, "SkinnedMeshComponent").address);
                    avatar = PlayerView::WeakField(s, actor, fields, "PawnAvatarComponent");
                    if (!avatar) avatar = s.ObjectField(actor, fields, "PawnAvatarComponent");
                    if (!avatar) avatar = PlayerView::Component(s, owner, event, "SPPawnAvatarComponent").address;
                }
                ui_capture::Object component{};
                if (avatar && avatar_type.address && s.CurrentCameraObject(avatar_type) && s.Live(avatar, &component)
                    && component.outer == actor && s.IsA(component.type, avatar_type.address)) {
                    add(s.ObjectField(avatar, s.Properties(component.type), "CharaMeshComp"));
                } else avatar = 0;
                for (size_t i = 0; i < pending.size(); ++i) {
                    ui_capture::Object object{};
                    const auto id = PlayerView::Identity(s, pending[i], &object);
                    if (!id.address || (object.outer != actor && (!avatar || object.outer != avatar))
                        || !s.IsA(id.type, scene.address)) continue;
                    if (s.IsA(id.type, skinned.address)) wanted.push_back(id);
                    add_list(id.address + children);
                }
            }
        }
        std::erase_if(edits, [&](const Edit& edit) {
            const auto& id = edit.component;
            if (!s.CurrentCameraObject(id)) return true;
            uint8_t value = 0;
            if (!s.Value(id.address + option, &value)) return false;
            if (value != off) return true; // A game-side change supersedes the old baseline.
            if (std::any_of(wanted.begin(), wanted.end(), [&](const Id& other) { return id == other; })) return false;
            return set(id, edit.before);
        });
        for (const auto& id : wanted) {
            uint8_t value = 0;
            if (!s.CurrentCameraObject(id) || !s.Value(id.address + option, &value) || value >= off) continue;
            // Retain the original even if readback was interrupted. Release
            // still requires a matching identity and our exact override.
            set(id, off);
            edits.push_back({id, value});
        }
        return enable || edits.empty();
    }
};

// City pedestrians also fade in the NPC simulation, including walkers drawn
// as VAT instances without a skinned component in the camera collision sets.
struct PedestrianFade {
    using Id = ui_capture::Identity;
    enum class Kind { Walkers, Groups };
    Kind kind = Kind::Walkers;
    const char* waiting = nullptr;
    struct Edit { Id owner; uintptr_t address; float before; };
    std::vector<Edit> edits{};

    template<class Write>
    bool Update(ui_capture::Session& s, bool enable, const Write& write) {
        const bool groups = kind == Kind::Groups;
        // The flow manager owns the asset. Its data and display managers
        // hold weak references and may switch to a new asset on different ticks.
        std::array<Id, 3> configs{};
        size_t count = 0;
        Id manager{};
        waiting = groups ? "stationary group manager" : "walker manager";
        if (enable && s.CameraCurrent() && PlayerView::RefreshObjects(s)) {
            // A district switch can replace the registered system while its old
            // instance is still alive. Resolve the current registration each time.
            manager = PlayerView::GameSystem(s, groups ? "NPCCrowdManager" : "NPCFlowManager");
            if (manager.address) waiting = groups ? "stationary group config" : "walker config";
            const auto type = s.player_.types.find(groups ? "NPCCrowdConfig" : "NPCFlowConfig");
            if (manager.address && type != s.player_.types.end() && s.CurrentCameraObject(type->second)) {
                const auto reference = [&](const Id& owner, const char* name) {
                    const auto& fields = s.Properties(owner.type);
                    auto address = s.ObjectField(owner.address, fields, name);
                    if (!address) address = PlayerView::WeakField(s, owner.address, fields, name);
                    return PlayerView::Identity(s, address);
                };
                const auto collect = [&](const Id& system) {
                    const auto config = reference(system, groups ? "CrowdConfig" : "NPCFlowConfig");
                    if (!config.address || !s.IsA(config.type, type->second.address)) return;
                    for (size_t i = 0; i < count; ++i) if (configs[i] == config) return;
                    configs[count++] = config;
                };
                collect(manager);
                if (!groups) for (const auto* name : {"NPCDataManager", "NPCShowManager"}) {
                    const auto system = reference(manager, name);
                    if (system.address && s.ClassName(system.type) == name) collect(system);
                }
            }
        }
        // Never restore through an obsolete serial, or overwrite a newer
        // game setting. Retry a failed restoration without blocking other NPCs.
        std::erase_if(edits, [&](const Edit& edit) {
            if (!s.CurrentCameraObject(edit.owner)) return true;
            if (groups && count && edit.owner == manager) return false;
            for (size_t i = 0; i < count; ++i) if (configs[i] == edit.owner) return false;
            float value = 0;
            return s.Value(edit.address, &value) && (value != 0.f || write(edit.address, edit.before));
        });
        if (!enable) return edits.empty();
        if (!count) return false;
        const auto suppress = [&](const Id& owner, const char* name) {
            const auto* field = FirstPerson::Field(s.Properties(owner.type), name, "FloatProperty", 4, 0x100000);
            if (!field || field->offset < 0x28 || field->offset % 4) return false;
            const auto address = owner.address + field->offset;
            float value = 0;
            if (!s.Value(address, &value) || !std::isfinite(value) || value < 0.f) return false;
            if (value == 0.f) return true;
            const auto edit = std::find_if(edits.begin(), edits.end(), [&](const Edit& e) {
                return e.owner == owner && e.address == address;
            });
            if (!write(address, 0.f)) return false;
            if (edit == edits.end()) edits.push_back({owner, address, value});
            else edit->before = value;
            return s.Value(address, &value) && value == 0.f;
        };
        if (groups) {
            // Leave group visibility and streaming distances alone.
            waiting = "stationary group fade distance";
            return FirstPerson::Field(s.Properties(manager.type), "CameraFadeCrowdIDs", "MapProperty", 80, 0x100000)
                && suppress(manager, "CachedCrowdToCameraDistanceSq");
        }
        // NPCDataManager's on-foot and riding collision fades are separate
        // from the camera hide test. These radii only govern visual fading.
        waiting = "walker fade radii";
        bool ready = true;
        for (size_t i = 0; i < count; ++i)
            for (const char* name : {"CameraHideCheckRadius", "CollisionFadeRadius", "HorseCollisionFadeRadius"})
                ready &= suppress(configs[i], name);
        return ready;
    }
};

// The renderer-facing request belongs to the active camera. It is independent
// of the player pawn, crowds, plot handles and the camera's trace settings.
struct FadeOverride {
    bool active = false, first_person = false;
    ui_capture::Identity pawn{};
    uint64_t renew_at = 0;
    bool Matches(const ui_capture::Identity& current, bool view, uint64_t now) const {
        return active && pawn == current && first_person == view && now < renew_at;
    }
    const char* status = "Off";

    template<class SetDither>
    bool Update(ui_capture::Session& session, bool enable, const SetDither& set,
                const ui_capture::Identity& current = {}, bool view = false, uint64_t now = 0) {
        if (!session.CameraCurrent()) {
            status = active ? "Previous camera retired" : "No unique active camera";
            active = false;
            return false;
        }
        // Camera state can reset without replacing the pawn or the camera.
        // Renew only our own reason, never clear other camera state.
        if (enable ? Matches(current, view, now) : !active) return true;
        if (!session.CameraSignature()) {
            status = "Camera dither function no longer valid";
            return false;
        }
        set(session.Camera().address, session.CameraFunction().address, enable);
        pawn = current;
        first_person = view;
        active = enable;
        // ClearIgnoreMasks can run without a pawn or camera identity change.
        renew_at = enable ? now + 250 : 0;
        status = enable ? "Camera dither suppression requested" : "Camera dither override released";
        return true;
    }
};
}
