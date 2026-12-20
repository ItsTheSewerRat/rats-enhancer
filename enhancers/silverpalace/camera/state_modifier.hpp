// SPDX-License-Identifier: MIT
#pragma once
#include "method.hpp"

namespace silverpalace::camera {
// Use only the four gameplay entry points. Photo mode also takes over input,
// hides the pawn and owns a separate camera lifecycle.
struct StateModifier : CameraEvent {
    using Session = ui_capture::Session;
    using Fields = std::map<std::string, ui_capture::Property>;
    using ProcessEvent = void (*)(uintptr_t, uintptr_t, void*);
    using Handle = uint64_t;
    using Vector = std::array<double, 3>;
    // Match the native first-person range without crossing either vertical pole.
    static bool UnlockPitch(const auto& enable, const auto& set) {
        return enable("bPitchLimitOverride") && set("PitchLimit", "StructProperty", std::array{-89.9, 89.9});
    }

    std::array<Handle, 4> handles{};
    struct ProxyHandle {
        Handle handle;
        int32_t index, serial, next, hash;
    };
    std::array<ui_capture::Identity, 4> owners{};
    std::array<uint8_t, 4> states{};
    size_t state_count = 0;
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

    const char* PrepareState(Session& session, const engine::Bindings& bindings, uint32_t* flags, auto configure, bool exploration_only = false) {
        if (!session.ViewCurrent()) return "Gameplay camera methods unavailable";
        states = bindings.view_states;
        // The first two registered entries are VELOCITY_EXPLORE and EXPLORE_STRAFE.
        state_count = exploration_only ? 2 : states.size();
        if (!bindings.view_tag) return "Gameplay camera tag unavailable";
        for (size_t i = 0; i < state_count; ++i) {
            if (!states[i] || std::find(states.begin(), states.begin() + i, states[i]) != states.begin() + i)
                return "Gameplay camera states unavailable";
        }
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
        return configure(enable, set);
    }
    bool Active() const {
        return std::any_of(handles.begin(), handles.end(), [](Handle id) { return id != 0; });
    }
    // Team changes can invalidate individual handles without replacing the
    // camera system. Track only mappings confirmed when we acquired them.
    bool ProxyHandles(Session& s, std::vector<ProxyHandle>* entries) const {
        const auto* map = Field(s.Properties(s.Camera().type), "CameraProxyHandleMap", "MapProperty", 80, 0x100000);
        return map && s.MapEntries(s.Camera().address + map->offset, entries);
    }
    bool Release(Session& session, const ui_capture::Identity& proxy = {}) {
        if (!Active()) return true;
        if (!dispatch || !session.ViewCurrent()) return false;
        std::vector<ProxyHandle> proxies;
        const bool mapped = ProxyHandles(session, &proxies);
        for (size_t i = 0; i < handles.size(); ++i) {
            auto& id = handles[i];
            if (!id) continue;
            if (!session.ViewCurrent()) return false;
            const auto& owner = owners[i];
            // A team swap can destroy the proxy before the camera system.
            // Never send its retired IDs to a replacement character.
            if (!owner.address && proxy.address && !session.CurrentCameraObject(proxy)
                && mapped && std::none_of(proxies.begin(), proxies.end(), [&](const ProxyHandle& entry) { return entry.handle == id; })) {
                id = 0;
                continue;
            }
            if (owner.address && (!session.CurrentCameraObject(owner)
                || (mapped && std::none_of(proxies.begin(), proxies.end(), [&](const ProxyHandle& entry) {
                    return entry.handle == id && entry.index == owner.index && entry.serial == owner.serial;
                })))) {
                id = 0;
                continue;
            }
            alignas(16) unsigned char args[16]{};
            std::memcpy(args + release_at, &id, sizeof(id));
            reinterpret_cast<ProcessEvent>(dispatch)(session.Camera().address, session.View(Session::Stop).address, args);
            if (args[result_at]) id = 0;
        }
        return !Active();
    }
    bool Apply(Session& session) {
        if (!dispatch || !state_count || Active()) return false;
        owners = {};
        for (size_t i = 0; i < state_count; ++i) {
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
        std::vector<ProxyHandle> proxies;
        const auto type = session.player_.types.find("SPCameraProxyComponent");
        if (type != session.player_.types.end() && session.CurrentCameraObject(type->second) && ProxyHandles(session, &proxies)) {
            for (const auto& entry : proxies) {
                if (!entry.handle || !entry.serial) continue;
                const auto it = std::find(handles.begin(), handles.end(), entry.handle);
                ui_capture::Slot slot{};
                ui_capture::Object object{};
                if (it != handles.end() && session.GetObject(entry.index, &slot, &object)
                    && slot.serial == entry.serial && session.IsA(object.type, type->second.address))
                    owners[it - handles.begin()] = {slot.object, entry.index, slot.serial, object.type};
            }
        }
        return true;
    }
};
}
