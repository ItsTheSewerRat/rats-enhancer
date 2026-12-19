// SPDX-License-Identifier: MIT
#pragma once
#include "player_view.hpp"

namespace silverpalace::camera {
// A character can also opt into renderer dithering on its skinned components.
// Only visit the controller pawn and the camera's two current dither sets.
// In particular, do not disable r.DitherByCamera for scenery.
struct MeshDither {
    using Id = ui_capture::Identity;
    using Session = ui_capture::Session;
    static constexpr uint8_t off = 2; // Validated against EDitherByCameraOption.
    Id method{}, character{}, skinned{}, primitive{}, scene{};
    int32_t option = 0, children = 0, mesh = 0;
    std::array<int32_t, 2> targets{};
    struct Edit { Id component; uint8_t before; };
    std::vector<Edit> edits;

    bool Resolve(Session& s, const engine::Bindings& bindings) {
        if (!bindings.mesh_dither_options) return false;
        const auto find = [&](const char* name, Id* out) {
            const auto it = s.player_.types.find(name);
            if (it == s.player_.types.end() || !s.CurrentCameraObject(it->second)) return false;
            *out = it->second;
            return true;
        };
        Id fn{};
        if (!find("Character", &character) || !find("SkinnedMeshComponent", &skinned)
            || !find("SceneComponent", &scene) || !find("PrimitiveComponent", &primitive)
            || !find("SetDitherByCameraOption", &fn) || !s.CurrentCameraObject(fn, primitive.address)
            || !s.IsA(skinned.address, primitive.address)) return false;
        const auto& args = s.Properties(fn.address);
        const auto* arg = FirstPerson::Field(args, "NewOption", "EnumProperty", 1, 1);
        if (args.size() != 1 || !arg || arg->owner != fn.address || (arg->flags & 0x580) != 0x80
            || !s.FunctionFlags(fn, bindings.mesh_dither, 1, 1, 0)) return false;
        const auto* mode = FirstPerson::Field(s.Properties(primitive.address), "DitherByCameraOption", "EnumProperty", 1, 0x100000);
        const auto* attached = FirstPerson::Field(s.Properties(scene.address), "AttachChildren", "ArrayProperty", 16, 0x100000);
        const auto& fields = s.Properties(character.address);
        const auto body = fields.find("Mesh");
        if (!mode || !attached || body == fields.end() || body->second.size != 8
            || (body->second.type != "ObjectProperty" && body->second.type != "ObjectPtrProperty")) return false;
        option = mode->offset;
        children = attached->offset;
        mesh = body->second.offset;
        method = fn;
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
            std::set<uintptr_t> actors;
            if (pawn.address && s.CurrentCameraObject(pawn)) actors.insert(pawn.address);
            for (auto offset : targets) {
                if (!offset || !s.MapEntries(s.Camera().address + offset, &entries, 128)) continue;
                for (const auto& entry : entries) if (entry.actor) actors.insert(entry.actor);
            }
            for (auto actor : actors) {
                const auto owner = PlayerView::Identity(s, actor);
                uintptr_t root = 0;
                if (!owner.address || !s.IsA(owner.type, character.address) || !s.Value(actor + mesh, &root) || !root) continue;
                std::vector<uintptr_t> pending{root};
                for (size_t i = 0; i < pending.size(); ++i) {
                    const auto id = PlayerView::Identity(s, pending[i]);
                    ui_capture::Object object{};
                    if (!id.address || !s.Live(id, &object) || object.outer != actor || !s.IsA(id.type, scene.address)) continue;
                    if (s.IsA(id.type, skinned.address)) wanted.push_back(id);
                    ui_capture::Array list{};
                    std::array<uintptr_t, 64> parts{};
                    if (!s.Value(id.address + children, &list) || list.count <= 0 || list.count > list.capacity
                        || list.count > 64 || !s.Read(list.data, parts.data(), list.count * sizeof(uintptr_t))) continue;
                    for (int j = 0; j < list.count && pending.size() < parts.size(); ++j)
                        if (parts[j] && std::find(pending.begin(), pending.end(), parts[j]) == pending.end())
                            pending.push_back(parts[j]);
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
