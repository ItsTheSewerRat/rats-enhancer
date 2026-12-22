// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace silverpalace::camera { struct PlayerView; struct StateModifier; struct MeshDither; struct MaterialDither; struct PedestrianFade; struct Transition; }

namespace silverpalace::ui_capture {
using ReadMemory = bool (*)(uintptr_t, void*, size_t);
struct Range { uintptr_t address; size_t size; };
struct ObjectArray { uintptr_t chunks, preallocated; int32_t capacity, count, max_chunks, num_chunks; };
struct Slot {
    uintptr_t object;
    uint32_t flags;
    int32_t cluster, serial;
    uint32_t padding;
    bool Reachable() const { return !(flags & ((1u << 28) | (1u << 29))); }
};
struct Object {
    uintptr_t table = 0, type = 0, outer = 0;
    uint32_t flags = 0, name = 0, number = 0;
    int32_t index = 0;
    bool operator==(const Object&) const = default;
};
struct Identity {
    uintptr_t address;
    int32_t index, serial;
    uintptr_t type;
    bool operator==(const Identity&) const = default;
};
struct PhotoScreen {
    Identity service{}, photo{}, panel{}, viewport{};
    uint64_t request{}, listener{};
    bool operator==(const PhotoScreen&) const = default;
};
struct Property { std::string type; int32_t offset = 0, size = 0; uintptr_t owner = 0; uint64_t flags = 0; };
struct Array { uintptr_t data; int32_t count, capacity; };
struct RootBinding {
    uintptr_t object_array = 0;
    Identity manager{}, widget{};
    Object manager_header{}, widget_header{};
    int32_t main_widget_offset = 0, visibility_offset = 0, opacity_offset = 0;
    bool case_names = false;
    bool operator==(const RootBinding&) const = default;
};
struct Edge {
    uintptr_t field = 0, target = 0;
    uintptr_t count_field = 0;
    int32_t minimum_count = 0;
    bool operator==(const Edge&) const = default;
};
struct WidgetBinding {
    RootBinding root;
    Identity widget{};
    Object header{};
    std::vector<Edge> edges; // Manager root -> WidgetTree / panel slots -> widget.
};
struct WidgetNode {
    WidgetBinding binding;
    std::string name, type, type_path;
    uintptr_t parent = 0;
    uintptr_t active_index_field = 0;
    int32_t active_index = 0;
};
struct ImageResource { std::string path; std::vector<Edge> edges; };
static_assert(sizeof(Slot) == 24 && sizeof(ObjectArray) == 32 && sizeof(Array) == 16);

inline bool Pointer(uintptr_t value) { return value >= 0x10000 && value < 0x0000800000000000ull && value % 8 == 0; }
template<class T> T At(const unsigned char* data, size_t offset) { T value{}; std::memcpy(&value, data + offset, sizeof(value)); return value; }
inline std::string Hex(uintptr_t value) { char text[24]{}; std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(value)); return text; }

// Only reads supplied memory. No UObject calls, setters, ProcessEvent or extra hooks.
// Layout candidates are admitted by live identities, names and reflected ownership.
class Session {
public:
    Session(ReadMemory reader, const std::vector<Range>& ranges, uintptr_t image, size_t image_size, bool root_only = false)
        : read_(reader), ranges_(ranges), image_(image), image_size_(image_size), root_only_(root_only) {}
    // Reuse identities from a completed UI scan, never the UI's session lifetime.
    // If gameplay replaced the camera, keep only the validated reflection roots.
    void BeginCameraBinding(const Session* source = nullptr, bool view = false, bool reuse_objects = true) {
        view_only_ = view;
        binding_only_ = true;
        if (!source || !(source->root_scan_complete_ || source->camera_complete_) || source->image_ != image_
            || !CheckPair(source->array_address_, source->pool_address_, source->case_names_)) return;
        stage_ = Stage::Objects;
        // The layout belongs to the validated reflection tables, even
        // when all instance identities need to be reacquired.
        super_offset_ = source->super_offset_;
        if (!reuse_objects || source->camera_count_ != 1) return;
        view_objects_ = source->view_objects_;
        player_ = source->player_;
        camera_ = source->camera_;
        dither_function_ = source->dither_function_;
        camera_complete_ = true;
        if ((view ? ViewCurrent() : CameraFunctionCurrent() && ObjectName(dither_function_.address) == "SetIgnoreDither")
            && Path(camera_.type) == "/Script/SPGameFramework.SPCameraGameSystem") {
            camera_count_ = 1;
            Finish("Reused camera identities");
            return;
        }
        camera_complete_ = false;
        camera_ = dither_function_ = {};
        view_objects_ = {};
        player_ = {};
    }
    const Identity& Camera() const { return camera_; }
    bool CameraCurrent() {
        return camera_.address && CurrentCameraObject(camera_);
    }
    const Identity& CameraFunction() const { return dither_function_; }
    bool CameraFunctionCurrent() {
        return CameraCurrent() && dither_function_.address && CurrentCameraObject(dither_function_, camera_.type);
    }
    enum ViewObject : size_t { Start, Stop, Config, Bone, Zoom, ViewCount };
    const Identity& View(ViewObject role) const { return view_objects_[role]; }
    bool ViewCurrent() {
        if (!CameraCurrent()) return false;
        for (size_t i = 0; i < Zoom; ++i) {
            const auto& id = view_objects_[i];
            if (!id.address || !CurrentCameraObject(id, i <= Stop ? camera_.type : 0)) return false;
        }
        return true;
    }
    void RefreshPlayerObjects(const Session& fresh) {
        if (fresh.camera_complete_ && camera_ == fresh.camera_ && CameraCurrent()
            && fresh.image_ == image_ && fresh.array_address_ == array_address_ && fresh.pool_address_ == pool_address_
            && CheckArray(array_address_) && CheckPool(pool_address_)) {
            player_ = fresh.player_;
            properties_.clear();
            classes_.clear();
        }
    }
    bool ZoomCurrent() {
        const auto& id = View(Zoom);
        return id.address && CurrentCameraObject(id, camera_.type);
    }
    const auto& ViewProperties(ViewObject role) { return Properties(View(role).address); }
    bool ViewSize(ViewObject role, int32_t expected) {
        int32_t size = 0;
        return Value(View(role).address + super_offset_ + 0x18, &size) && size == expected;
    }
    bool ViewSignature(ViewObject role, size_t count) {
        const auto& fields = ViewProperties(role);
        if (fields.size() != count) return false;
        for (const auto& [name, field] : fields) {
            constexpr uint64_t parameter = 0x80, output = 0x100, result = 0x400, reference = 0x8000000, constant = 0x2;
            if (field.owner != View(role).address || !(field.flags & parameter)) return false;
            if (name == "ReturnValue") {
                if ((field.flags & (result | output | reference)) != (result | output)) return false;
            } else if ((field.flags & result) || ((field.flags & (output | reference)) && !(field.flags & constant))) return false;
        }
        return true;
    }
    std::optional<uint32_t> ViewFlags(ViewObject role, const std::vector<uintptr_t>& entries, const Property& result) {
        const auto end = static_cast<uint16_t>(result.offset + result.size);
        const auto count = static_cast<uint8_t>(ViewProperties(role).size());
        // UFunction can exclude tail padding from ParmsSize.
        constexpr uint32_t has_out = 0x400000;
        auto flags = FunctionFlags(View(role), entries, count, end, role == Zoom ? 0u : has_out);
        if (!flags && (end % 8)) flags = FunctionFlags(View(role), entries, count, static_cast<uint16_t>((end+7)&~7), has_out);
        uint16_t offset = 0;
        if (!flags || !Value(View(role).address + *flags + 8, &offset) || offset != result.offset) return {};
        return flags;
    }
    bool CameraSignature() {
        if (!CameraFunctionCurrent()) return false;
        const auto& fields = Properties(dither_function_.address);
        if (fields.size() != 2 || !fields.contains("In_IgnoreDither") || !fields.contains("Reason")) return false;
        const auto& flag = fields.at("In_IgnoreDither");
        const auto& reason = fields.at("Reason");
        constexpr uint64_t parameter = 0x80, output = 0x100, result = 0x400, reference = 0x8000000, constant = 0x2;
        return flag.owner == dither_function_.address && flag.type == "BoolProperty" && flag.offset == 0 && flag.size == 1
            && (flag.flags & (parameter | output | result | reference)) == parameter
            && reason.owner == flag.owner && reason.offset == 1 && reason.size == 1 && reason.type == "EnumProperty"
            && (reason.flags & (parameter | result)) == parameter
            && (!(reason.flags & (output | reference)) || (reason.flags & constant));
    }
    // Read the UFunction's own reflected extent. Its native entry must be one
    // of the camera registrations, never the same-named metadata constructor.
    std::optional<uint32_t> CameraFunctionFlagsOffset(const std::vector<uintptr_t>& entries) {
        if (!CameraSignature()) return {};
        return FunctionFlags(dither_function_, entries, 2, 2, 0x4000000);
    }
    std::optional<uint32_t> FunctionFlags(const Identity& fn, const std::vector<uintptr_t>& entries,
                                          uint8_t count, uint16_t extent, uint32_t extra) {
        int32_t size = 0;
        std::array<unsigned char, 512> bytes{};
        if (!Value(fn.type + super_offset_ + 0x18, &size)
            || size <= 0 || static_cast<size_t>(size) > bytes.size()
            || !Read(fn.address, bytes.data(), size)) return {};
        std::optional<uint32_t> offset;
        bool native = false;
        for (uint32_t i = super_offset_ + 0x20; i + 8 <= static_cast<uint32_t>(size); i += 4) {
            // Require public native methods. State modifiers return a handle or bool
            // and lack the BlueprintCallable flag used by the dither method.
            const uint32_t required = 0x400 | 0x20000 | extra;
            const auto flags = At<uint32_t>(bytes.data(), i);
            if ((flags & (required | 0x2000 | 0x40 | 0x800)) == required
                && bytes[i+4] == count && At<uint16_t>(bytes.data(), i+6) == extent) {
                if (offset) return {};
                offset = i;
            }
            if (!offset || i % sizeof(uintptr_t) || i <= *offset) continue;
            const auto entry = At<uintptr_t>(bytes.data(), i);
            if (entry && std::find(entries.begin(), entries.end(), entry) != entries.end()) {
                if (native) return {};
                native = true;
            }
        }
        return native ? offset : std::nullopt;
    }
    bool Done() const { return stage_ == Stage::Done; }
    const std::string& Status() const { return status_; }
    std::vector<std::string> TakeLines() { return std::move(lines_); }
    std::optional<RootBinding> MainWidget() const { return Done() && root_scan_complete_ && managers_ == 1 ? root_binding_ : std::nullopt; }

    std::optional<RootBinding> RefreshMainWidget() {
        if (!MainWidget()) return std::nullopt;
        calls_ = bytes_ = 0; exhausted_ = false;
        const auto saved = *root_binding_;
        Slot slot{}; Object object{};
        if (!CheckArray(array_address_) || !CheckPool(pool_address_) || !GetObject(saved.manager.index, &slot, &object)
            || slot.object != saved.manager.address || slot.serial != saved.manager.serial || object.type != saved.manager.type
            || object.table != saved.manager_header.table || object.name != saved.manager_header.name
            || object.number != saved.manager_header.number || object.outer != saved.manager_header.outer) return std::nullopt;
        const auto current = BindMainWidget(saved.manager, object);
        if (current) root_binding_ = current;
        return current;
    }

    // Reuse the validated reflection tables for bounded hierarchy refreshes.
    // These functions never enumerate GUObjectArray again or invoke game code.
    void BeginWidgetRead() { calls_ = bytes_ = 0; exhausted_ = false; CheckArray(array_address_); CheckPool(pool_address_); }
    // The font callback can run outside the HUD scan. Borrow only its
    // validated lookup roots, never a widget, cursor or session lifetime.
    bool BindTextLayout(const Session& source) {
        if (!source.MainWidget() || source.image_ != image_ ||
            !CheckPair(source.array_address_, source.pool_address_, source.case_names_)) return false;
        super_offset_ = source.super_offset_;
        return true;
    }

    uintptr_t TextLayoutWidget(uintptr_t handle, uintptr_t outer_handle, int32_t height_offset,
                               int32_t snap_offset = 0, int32_t wrap_offset = 0) {
        // The font reader spans page opens. Start a fresh batch before
        // reading either handle, since an exhausted Read rejects both.
        if (BatchFull()) BeginWidgetRead();
        // UnLua stores a UObject reference in each userdata. Accept only a
        // live instance with the same live outer and the native layout fields.
        uintptr_t address = 0, outer = 0;
        Object widget{}, parent{};
        if (!Pointer(handle) || !Pointer(outer_handle) || !Value(handle, &address) || !Value(outer_handle, &outer)
            || !Pointer(address) || !Pointer(outer)) return 0;
        // A newly opened view can grow the array between style edits.
        int32_t index = 0;
        if (!Value(address + 12, &index)) return 0;
        if (index >= array_.count) BeginWidgetRead();
        if (!Live(address, &widget) || (widget.flags & 0x30) || widget.outer != outer || !Live(outer, &parent)) return 0;
        const auto& fields = Properties(widget.type);
        const auto height = fields.find("LineHeightPercentage"), bottom = fields.find("ApplyLineHeightToBottomLine");
        if (height == fields.end() || bottom == fields.end() || height->second.type != "FloatProperty"
            || height->second.offset != height_offset || height->second.size != sizeof(float)
            || bottom->second.type != "BoolProperty" || height->second.owner != bottom->second.owner
            || Path(height->second.owner) != "/Script/UMG.TextLayoutWidget") return 0;
        if (wrap_offset) {
            const auto wrap = fields.find("WrapTextAt");
            float current = 0.f;
            if (wrap == fields.end() || wrap->second.owner != height->second.owner
                || wrap->second.type != "FloatProperty" || wrap->second.size != sizeof(float)
                || wrap->second.offset != wrap_offset || wrap_offset != height_offset - 20
                || !Value(address+wrap_offset, &current) || !std::isfinite(current) || current < 0.f || current > 32768.f)
                return 0;
        }
        if (snap_offset) {
            const auto snap = fields.find("PixelSnapping"), opacity = fields.find("RenderOpacity");
            uint8_t current = 0;
            if (snap == fields.end() || opacity == fields.end() || snap->second.type != "EnumProperty"
                || snap->second.size != 1 || snap->second.offset != snap_offset || opacity->second.type != "FloatProperty"
                || opacity->second.size != 4 || opacity->second.offset+4 != snap_offset
                || snap->second.owner != opacity->second.owner || Path(snap->second.owner) != "/Script/UMG.Widget"
                || !Value(address+snap_offset, &current) || current > 2) return 0;
        }
        return address;
    }
    std::optional<WidgetNode> DescribeWidget(const RootBinding& root, uintptr_t address, uintptr_t parent, const std::vector<Edge>& edges) {
        Object object{}; Slot slot{};
        if (!Live(address, &object) || !IsA(object.type, native_["Widget"]) || (object.flags & (0x10 | 0x20))
            || !GetObject(object.index, &slot, &object) || slot.object != address) return std::nullopt;
        return WidgetNode{{root, {address, object.index, slot.serial, object.type}, object, edges}, Name(object.name),
            ClassName(object.type), Path(object.type), parent};
    }
    std::vector<WidgetNode> Children(const WidgetNode& node) {
        std::vector<WidgetNode> result;
        Object object{};
        if (!Live(node.binding.widget.address, &object) || object.type != node.binding.widget.type) return result;
        const auto address = node.binding.widget.address;
        const auto& props = Properties(object.type);
        const auto tree = ObjectField(address, props, "WidgetTree"); Object tree_object{};
        if (tree && Live(tree, &tree_object) && IsA(tree_object.type, native_["WidgetTree"])) {
            const auto& tree_props = Properties(tree_object.type);
            const auto child = ObjectField(tree, tree_props, "RootWidget");
            if (child) {
                auto edges = node.binding.edges;
                edges.push_back({address + props.at("WidgetTree").offset, tree});
                edges.push_back({tree + tree_props.at("RootWidget").offset, child});
                if (auto described = DescribeWidget(node.binding.root, child, address, edges)) result.push_back(std::move(*described));
            }
        }
        const auto slots = props.find("Slots");
        if (IsA(object.type, native_["PanelWidget"]) && slots != props.end() && slots->second.type == "ArrayProperty" && slots->second.size == 16) {
            Array children{};
            if (Value(address + slots->second.offset, &children) && children.count >= 0 && children.count <= 1024
                && children.capacity >= children.count && children.capacity <= 4096 && (children.count == 0 || Pointer(children.data)))
                for (int32_t i = 0; i < children.count; ++i) {
                    uintptr_t child_slot = 0; Object child_object{};
                    if (!Value(children.data + i * sizeof(uintptr_t), &child_slot) || !Live(child_slot, &child_object) || !IsA(child_object.type, native_["PanelSlot"])) continue;
                    const auto& child_props = Properties(child_object.type);
                    if (ObjectField(child_slot, child_props, "Parent") != address) continue;
                    const auto child = ObjectField(child_slot, child_props, "Content");
                    if (!child) continue;
                    auto edges = node.binding.edges;
                    edges.push_back({address + slots->second.offset, children.data, address + slots->second.offset + 8, i + 1});
                    edges.push_back({children.data + i * sizeof(uintptr_t), child_slot});
                    edges.push_back({child_slot + child_props.at("Parent").offset, address});
                    edges.push_back({child_slot + child_props.at("Content").offset, child});
                    if (auto described = DescribeWidget(node.binding.root, child, address, edges)) {
                        if (native_.contains("WidgetSwitcher") && IsA(object.type, native_.at("WidgetSwitcher"))) {
                            const auto active = props.find("ActiveWidgetIndex");
                            if (active == props.end() || active->second.type != "IntProperty" || active->second.size != 4) continue;
                            described->active_index_field = address + active->second.offset;
                            described->active_index = i;
                        }
                        result.push_back(std::move(*described));
                    }
                }
        }
        // UniFallView and ListView entries are pooled UUserWidgets, not panel
        // Slots. Only ActiveWidgets belong to the displayed list; inactive
        // pooled instances must never receive overrides or reveal signals.
        const auto pool = props.find("EntryWidgetPool");
        if (pool != props.end()) if (const auto active = StructMember(pool->second, "UserWidgetPool", "ActiveWidgets")) {
            Array entries{};
            const auto field = address + pool->second.offset + active->offset;
            if (active->type == "ArrayProperty" && active->size == 16 && Value(field, &entries)
                && entries.count >= 0 && entries.count <= 1024 && entries.capacity >= entries.count && entries.capacity <= 4096
                && (entries.count == 0 || Pointer(entries.data))) for (int32_t i = 0; i < entries.count; ++i) {
                uintptr_t child = 0; Object child_object{};
                if (!Value(entries.data + i * sizeof(uintptr_t), &child) || !Live(child, &child_object)
                    || !IsA(child_object.type, native_["UserWidget"])) continue;
                auto edges = node.binding.edges;
                edges.push_back({field, entries.data, field + 8, i + 1});
                edges.push_back({entries.data + i * sizeof(uintptr_t), child});
                if (auto described = DescribeWidget(node.binding.root, child, address, edges)) result.push_back(std::move(*described));
            }
        }
        return result;
    }
    std::optional<ImageResource> WidgetImageResource(const WidgetNode& node, const char* field_name) {
        const auto& props = Properties(node.binding.widget.type);
        const auto image = ObjectField(node.binding.widget.address, props, field_name);
        Object object{};
        if (!image || !Live(image, &object) || !IsA(object.type, native_["Widget"])) return std::nullopt;
        const auto& image_props = Properties(object.type);
        const auto brush = image_props.find("Brush");
        if (brush == image_props.end()) return std::nullopt;
        const auto resource = StructMember(brush->second, "SlateBrush", "ResourceObject");
        uintptr_t texture = 0;
        if (!resource || resource->type != "ObjectProperty" || resource->size != 8
            || !Value(image + brush->second.offset + resource->offset, &texture) || !Live(texture, &object)) return std::nullopt;
        return ImageResource{Path(texture), {{node.binding.widget.address + props.at(field_name).offset, image},
            {image + brush->second.offset + resource->offset, texture}}};
    }
    std::optional<Property> WidgetProperty(const WidgetNode& node, const char* name) {
        const auto& props = Properties(node.binding.widget.type);
        const auto field = props.find(name);
        return field == props.end() ? std::nullopt : std::optional<Property>(field->second);
    }

    // Like the HUD controller, select the role system belonging to this
    // game-system manager. A preview world must never drive combat reveals.
    std::optional<Identity> RoleManager() {
        const auto root = MainWidget();
        if (!root || !root->manager_header.outer) return std::nullopt;
        Slot slot{}; Object object{};
        if (!GetObject(root->manager.index, &slot, &object) || slot.object != root->manager.address
            || slot.serial != root->manager.serial || object.type != root->manager.type
            || object.outer != root->manager_header.outer) return std::nullopt;
        std::optional<Identity> result;
        for (const auto& candidate : roles_) {
            if (!GetObject(candidate.index, &slot, &object) || slot.object != candidate.address
                || slot.serial != candidate.serial || object.type != candidate.type
                || object.outer != root->manager_header.outer || (object.flags & (0x10 | 0x20))) continue;
            if (result) return std::nullopt;
            result = candidate;
        }
        return result;
    }

    // The photo panel can be created long after the HUD was resolved.
    // Reuse only the reflection roots and collect current instances on demand.
    void BeginPhotoBinding(const Session* source) {
        photo_only_ = true;
        if (source && source->root_scan_complete_ && source->image_ == image_
            && CheckPair(source->array_address_, source->pool_address_, source->case_names_))
            stage_ = Stage::Objects;
    }

    const std::vector<Range>& PhotoRanges() const { return ranges_; }

    struct AlbumStatus { bool visible{}, saving{}, success{}; };
    std::optional<AlbumStatus> Album(const PhotoScreen& shot) {
        BeginWidgetRead();
        Object object{};
        const auto root = MainWidget();
        if (!root || !Live(shot.photo, &object) || object.outer != root->manager_header.outer) return {};
        const auto& fields = Properties(shot.photo.type);
        const auto flag = [&](const char* name, uint8_t* value) {
            const auto field = fields.find(name);
            return field != fields.end() && field->second.type == "BoolProperty" && field->second.size == 1 &&
                   Value(shot.photo.address + field->second.offset, value);
        };
        uint8_t saving{}, success{};
        if (!flag("bSavingPhoto", &saving) || !flag("bLastSaveSuccess", &success)) return {};
        AlbumStatus status{false, saving != 0, success != 0};
        for (const auto& id : photo_objects_) {
            if (Live(id, &object) && ClassName(id.type) == "UMG_PhotoUI_Share_C" && VisiblePanel(*root, id)) {
                status.visible = true;
                break;
            }
        }
        return status;
    }

    std::optional<PhotoScreen> ActivePhoto() {
        const auto root = RefreshMainWidget();
        if (!root || !root->manager_header.outer) return {};
        PhotoScreen screen;
        for (const auto& id : photo_objects_) {
            Object obj{};
            if (!Live(id, &obj)) continue;
            const auto kind = ClassName(id.type);
            if (kind == "SPScreenshotSystem" || kind == "SPPhotoSystem") {
                if (obj.outer != root->manager_header.outer || Path(obj.type) != "/Script/SPGameFramework." + kind) continue;
                auto& target = kind == "SPPhotoSystem" ? screen.photo : screen.service;
                if (target.address) return {};
                target = id;
            } else if (kind.ends_with("GameViewportClient")) {
                const auto& props = Properties(id.type);
                const auto world = ObjectField(id.address, props, "World");
                const auto game = ObjectField(id.address, props, "GameInstance");
                Object active{};
                if (!game || !world || !Live(world, &active) || Path(active.type) != "/Script/Engine.World"
                    || ObjectField(world, Properties(active.type), "OwningGameInstance") != game) continue;
                if (screen.viewport.address) return {};
                screen.viewport = id;
            } else if (IsA(id.type, native_.at("UserWidget")) && VisiblePanel(*root, id)) {
                if (kind == "UMG_PhotoUI_Share_C" || screen.panel.address) return {};
                screen.panel = id;
            }
        }
        if (!screen.service.address || !screen.photo.address || !screen.panel.address || !screen.viewport.address) return {};
        const auto& fields = Properties(screen.photo.type);
        const auto saving = fields.find("bSavingPhoto"), target = fields.find("RenderTarget");
        uint8_t busy{};
        if (saving == fields.end() || saving->second.type != "BoolProperty" || saving->second.size != 1
            || !Value(screen.photo.address + saving->second.offset, &busy) || busy) return {};
        // The middle handle between the render target and the saving flag
        // becomes nonzero when the native shutter accepts a photo.
        std::array<uint64_t,3> handles{};
        if (target == fields.end() || target->second.type != "ObjectProperty" || target->second.size != 8
            || saving->second.offset - target->second.offset != int(8 + sizeof(handles))
            || !Value(screen.photo.address + target->second.offset + 8, &handles) || handles[2]) return {};
        screen.request = handles[1];
        const auto& service_fields = Properties(screen.service.type);
        const auto texture = service_fields.find("SavingScreenshotTexture");
        int32_t size{};
        // The screenshot service holds two native delegate handles at the
        // end of its private state. Only the first matches the photo list.
        if (texture == service_fields.end() || texture->second.type != "ObjectProperty" || texture->second.size != 8
            || !Value(screen.service.type + super_offset_ + 0x18, &size) || size - texture->second.offset != 64
            || !Value(screen.service.address + size - 16, &screen.listener) || !screen.listener) return {};
        return screen;
    }

    std::optional<Identity> NavigationManager() {
        if (!MainWidget()) return std::nullopt;
        // The selection changes every frame. Reuse the reflected field while
        // the manager, main widget and navigation object are still the same.
        if (navigation_.address) {
            calls_ = bytes_ = 0; exhausted_ = false;
            const auto& root = *root_binding_;
            ObjectArray array{};
            const auto current = [&](const Identity& id, const Object& saved) {
                uintptr_t chunk = 0;
                Slot slot{}; Object live{};
                return id.index >= 0 && id.index < array.count && id.index / 65536 < array.num_chunks
                    && static_cast<size_t>(id.index / 65536) < chunks_.size()
                    && Value(array.chunks + (id.index / 65536) * sizeof(uintptr_t), &chunk)
                    && chunk == chunks_[id.index / 65536] && GetObject(id.index, &slot, &live)
                    && slot.object == id.address && slot.serial == id.serial && live == saved;
            };
            uintptr_t widget = 0, manager = 0;
            if (Value(root.object_array, &array) && array.chunks == array_.chunks
                && current(root.manager, root.manager_header) && current(root.widget, root.widget_header)
                && Value(root.manager.address + root.main_widget_offset, &widget) && widget == root.widget.address
                && Value(root.manager.address + navigation_offset_, &manager) && manager == navigation_.address
                && current(navigation_, navigation_header_)) return navigation_;
            navigation_ = {};
        }
        const auto root = RefreshMainWidget();
        if (!root) return std::nullopt;
        const auto& props = Properties(root->manager.type);
        const auto address = ObjectField(root->manager.address, props, "NavigationManager");
        Object object{}; Slot slot{};
        if (!address || !Live(address, &object) || Path(object.type) != "/Script/SPGameUINavigation.UINavigationManager"
            || !GetObject(object.index, &slot, &object) || slot.object != address) return std::nullopt;
        navigation_offset_ = props.at("NavigationManager").offset;
        navigation_header_ = object;
        navigation_ = {address, object.index, slot.serial, object.type};
        return navigation_;
    }

    // Use a dedicated session. Stream one copy of each validated name block
    // without keeping engine pointers or enumerating gameplay objects.
    bool VisitNames(auto visit) {
        while (stage_==Stage::Discover && !exhausted_) DiscoverPage();
        if (stage_!=Stage::Roots || exhausted_ || pools_.size()!=1 || !CheckPool(pools_.front())) return false;
        return VisitNameBlocks(visit);
    }

    template<class Clock = std::chrono::steady_clock>
    void Step(std::chrono::microseconds budget = std::chrono::milliseconds(3)) {
        if (Done()) return;
        // A paused inspector may not call Step again for minutes. Charge only
        // discovery work. Yield between complete batches so no object is skipped.
        const auto start = Clock::now();
        calls_ = bytes_ = 0;
        exhausted_ = false;
        do {
            switch (stage_) {
            case Stage::Discover: DiscoverPage(); break;
            case Stage::Roots: ChooseRoots(); break;
            case Stage::Objects: EnumerateBatch(); break;
            case Stage::Metadata: ResolveMetadata(); break;
            case Stage::Widgets: CaptureObject(); break;
            case Stage::Hierarchy: CaptureWidget(); break;
            case Stage::Done: return;
            }
        } while (!Done() && !BatchFull()
                 && Clock::now() - start < budget);
        scan_time_ += Clock::now() - start;
        // The hard read guards also protect callers outside Step. Never
        // publish a partial binding if a single batch hits one of them.
        if (exhausted_) {
            root_scan_complete_ = camera_complete_ = false;
            Finish(calls_ > max_reads ? "Capture incomplete: read count limit reached (2,000,000)"
                                      : "Capture incomplete: read size limit reached (256 MiB)");
        } else if (!Done() && scan_time_ >= std::chrono::seconds(45)) {
            Finish("Capture incomplete: active scan time limit reached (45 s)");
        }
    }

private:
    enum class Stage { Discover, Roots, Objects, Metadata, Widgets, Hierarchy, Done };
    ReadMemory read_;
    std::vector<Range> ranges_;
    uintptr_t image_, array_address_ = 0, pool_address_ = 0;
    size_t image_size_, range_index_ = 0, range_offset_ = 0, visited_ = 0, object_cursor_ = 0;
    size_t calls_ = 0, bytes_ = 0;
    bool exhausted_ = false, case_names_ = false;
    bool camera_complete_ = false;
    bool photo_only_ = false;
    std::vector<Identity> photo_objects_;
    Identity camera_{}, dither_function_{};
    unsigned camera_count_ = 0, dither_count_ = 0;
    friend struct FontNames;
    friend struct silverpalace::camera::PlayerView;
    friend struct silverpalace::camera::StateModifier;
    friend struct silverpalace::camera::MeshDither;
    friend struct silverpalace::camera::MaterialDither;
    friend struct silverpalace::camera::PedestrianFade;
    friend struct silverpalace::camera::Transition;
    template<class Entry> bool MapEntries(uintptr_t table, std::vector<Entry>* out, int32_t limit = 4096) {
        auto& slots = *out;
        ui_capture::Array array{};
        if (!table || !Value(table, &array)
            || array.count < 0 || array.count > limit || array.capacity < array.count || array.capacity > 4096) return false;
        if (!array.count) { slots.clear(); return true; }
        if (!Pointer(array.data)) return false;
        // TSparseArray stores an inline allocation bitmap with four words.
        // Skip free slots, including stale data from a previous owner.
        struct Allocation { uint32_t bits[4]; uintptr_t extra; int32_t count, capacity; } used{};
        if (!Value(table + sizeof(array), &used) || used.count != array.count
            || used.capacity < used.count || used.capacity > 65536) return false;
        uint32_t bits[128]{};
        if (used.extra) {
            if (!ui_capture::Pointer(used.extra) || !Read(used.extra, bits, (used.count+31)/32 * sizeof(uint32_t))) return false;
        } else {
            if (used.count > 128) return false;
            std::memcpy(bits, used.bits, sizeof(used.bits));
        }
        slots.resize(array.count);
        if (!Read(array.data, slots.data(), slots.size()*sizeof(Entry))) return false;
        for (size_t i = 0; i < size_t(array.count); ++i)
            if (!(bits[i/32] & (1u << (i%32)))) slots[i] = {};
        return true;
    }
    struct PlayerObjects {
        std::map<std::string, Identity> types;
        std::vector<Identity> proxies, avatars, systems, managers;
    } player_;
    bool binding_only_ = false, view_only_ = false;
    std::array<Identity, ViewCount> view_objects_{};
    std::array<unsigned, ViewCount> view_counts_{};
    uintptr_t camera_class_ = 0;
    bool CurrentCameraObject(const Identity& id, uintptr_t owner = 0) {
        if (!camera_complete_) return false;
        calls_ = bytes_ = 0;
        Slot slot{}; Object object{};
        return GetObject(id.index, &slot, &object) && slot.object == id.address
            && slot.serial == id.serial && object.type == id.type && !(object.flags & 0x30)
            && (!owner || object.outer == owner);
    }
    bool root_only_ = false, root_scan_complete_ = false;
    std::optional<RootBinding> root_binding_;
    Identity navigation_{};
    Object navigation_header_{};
    int32_t navigation_offset_ = 0;
    std::deque<Identity> hierarchy_;
    std::set<uintptr_t> queued_widgets_;
    uint32_t pool_block_ = 0, pool_cursor_ = 0, text_offset_ = 0, stride_ = 0, shift_ = 0;
    uint32_t super_offset_ = 0;
    ObjectArray array_{};
    std::vector<uintptr_t> chunks_, arrays_, pools_;
    std::vector<Identity> objects_, roles_;
    std::unordered_map<uint32_t, std::string> names_;
    std::unordered_map<uintptr_t, std::string> classes_;
    std::map<std::string, uintptr_t> native_;
    std::map<uintptr_t, std::map<std::string, Property>> properties_;
    uintptr_t manager_type_ = 0;
    const char* manager_issue_ = nullptr;
    std::unordered_map<uintptr_t, bool> ui_types_;
    std::vector<std::string> lines_;
    unsigned managers_ = 0, widgets_ = 0, changed_ = 0, tree_links_ = 0;
    Stage stage_ = Stage::Discover;
    std::string status_ = "Finding Unreal reflection tables";
    std::chrono::steady_clock::duration scan_time_{};
    static constexpr size_t max_reads = 2000000;
    static constexpr size_t max_bytes = 256 * 1024 * 1024;
    bool BatchFull() const { return exhausted_ || calls_ >= 16384 || bytes_ >= 4 * 1024 * 1024; }

    bool Read(uintptr_t address, void* output, size_t size) {
        if (address < 0x10000 || address >= 0x0000800000000000ull || size > 0x0000800000000000ull - address) return false;
        if (++calls_ > max_reads || (bytes_ += size) > max_bytes) { exhausted_ = true; return false; }
        return read_(address, output, size);
    }
    template<class T> bool Value(uintptr_t address, T* output) { return Read(address, output, sizeof(T)); }
    bool InImage(uintptr_t address) const { return address >= image_ && address - image_ < image_size_; }
    void Finish(const std::string& message) {
        status_ = message;
        stage_ = Stage::Done;
    }
    bool ReadHeader(uintptr_t address, Object* object) {
        std::array<unsigned char, 48> bytes{};
        if (!Pointer(address) || !Read(address, bytes.data(), case_names_ ? 48 : 40)) return false;
        object->table = At<uintptr_t>(bytes.data(), 0);
        object->flags = At<uint32_t>(bytes.data(), 8);
        object->index = At<int32_t>(bytes.data(), 12);
        object->type = At<uintptr_t>(bytes.data(), 16);
        object->name = At<uint32_t>(bytes.data(), case_names_ ? 28 : 24);
        object->number = At<uint32_t>(bytes.data(), case_names_ ? 32 : 28);
        object->outer = At<uintptr_t>(bytes.data(), case_names_ ? 40 : 32);
        return Pointer(object->type) && object->index >= 0 && object->index < array_.count
            && !(object->flags & (0x8000 | 0x10000));
    }
    bool RawObject(uintptr_t address, Object* object) {
        return ReadHeader(address, object) && InImage(object->table);
    }
    bool ReadSlot(int32_t index, const Slot& slot, Object* object) {
        return slot.Reachable() && RawObject(slot.object, object) && object->index == index;
    }
    bool GetSlot(int32_t index, Slot* slot) {
        return index >= 0 && index < array_.count && static_cast<size_t>(index / 65536) < chunks_.size()
            && Value(chunks_[index / 65536] + (index % 65536) * sizeof(Slot), slot);
    }
    bool GetObject(int32_t index, Slot* slot, Object* object) {
        return GetSlot(index, slot) && ReadSlot(index, *slot, object);
    }
    bool Live(uintptr_t address, Object* object, Slot* slot) {
        Object initial{};
        return RawObject(address, &initial) && GetObject(initial.index, slot, object) && slot->object == address
            && initial.type == object->type && initial.name == object->name && initial.outer == object->outer;
    }
    bool Live(uintptr_t address, Object* object) {
        Slot slot{};
        return Live(address, object, &slot);
    }
    bool Live(const Identity& id, Object* object) {
        Slot slot{};
        return GetObject(id.index, &slot, object) && slot.object == id.address && slot.serial == id.serial &&
               object->type == id.type && !(object->flags & 0x30);
    }
    bool VisiblePanel(const RootBinding& root, const Identity& id) {
        uint8_t visibility{};
        if (!Value(id.address + root.visibility_offset, &visibility) || visibility == 1 ||
            visibility == 2 || visibility > 4) return false;
        const auto parent = ObjectField(id.address, Properties(id.type), "Slot");
        Object owner{};
        return parent && Live(parent, &owner) && ObjectField(parent, Properties(owner.type), "Content") == id.address;
    }
    std::string Name(uint32_t id, uint32_t number = 0) {
        if (!names_.contains(id)) {
            const uint32_t block = id >> 16, offset = (id & 65535) * stride_;
            uintptr_t data = 0; uint16_t header = 0;
            if (block > pool_block_ || !Value(pool_address_ + 16 + block * 8, &data) || !Pointer(data)) return {};
            const uint32_t end = block == pool_block_ ? pool_cursor_ : 65536 * stride_;
            if (offset > end || text_offset_ > end - offset || !Value(data + offset + text_offset_ - 2, &header)) return {};
            const uint32_t length = header >> shift_, bytes = length * ((header & 1) ? 2 : 1);
            if (!length || length > 1023 || bytes > end - offset - text_offset_) return {};
            std::string name;
            if (header & 1) {
                std::vector<uint16_t> chars(length);
                if (!Read(data + offset + text_offset_, chars.data(), bytes)) return {};
                for (auto ch : chars) {
                    if (ch >= 32 && ch < 127) name += static_cast<char>(ch);
                    else { char escaped[8]{}; std::snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned>(ch)); name += escaped; }
                }
            } else {
                name.resize(length);
                if (!Read(data + offset + text_offset_, name.data(), bytes)) return {};
                for (unsigned char ch : name) if (ch < 32 || ch >= 127) return {};
            }
            names_[id] = std::move(name);
        }
        auto result = names_.at(id);
        if (number) result += "_" + std::to_string(number - 1);
        return result;
    }
    std::string ObjectName(uintptr_t address) { Object object{}; return Live(address, &object) ? Name(object.name, object.number) : std::string{}; }
    std::string ClassName(uintptr_t address) {
        if (!classes_.contains(address)) classes_[address] = ObjectName(address);
        return classes_.at(address);
    }
    std::string Path(uintptr_t address) {
        std::string result; std::set<uintptr_t> seen;
        for (unsigned depth = 0; address && depth < 24; ++depth) {
            Object object{};
            if (!seen.insert(address).second || !Live(address, &object)) return "<retired>";
            const auto part = Name(object.name, object.number);
            if (part.empty()) return "<unresolved>";
            result = part + (result.empty() ? "" : "." + result);
            address = object.outer;
        }
        return address ? "<depth limit>" : result;
    }
    bool CheckArray(uintptr_t address) {
        ObjectArray candidate{};
        if (!Value(address, &candidate) || !Pointer(candidate.chunks) || candidate.count < 128 || candidate.count > 2000000
            || candidate.capacity < candidate.count || candidate.capacity > 8 * 1024 * 1024 || candidate.num_chunks < 1
            || candidate.num_chunks > 128 || candidate.max_chunks < candidate.num_chunks || candidate.max_chunks > 128
            || candidate.count > candidate.num_chunks * 65536 || candidate.capacity > candidate.max_chunks * 65536) return false;
        std::vector<uintptr_t> chunks(candidate.num_chunks);
        if (!Read(candidate.chunks, chunks.data(), chunks.size() * sizeof(uintptr_t))
            || std::any_of(chunks.begin(), chunks.end(), [](auto p) { return !Pointer(p); })) return false;
        unsigned valid = 0;
        for (int i = 0; i < 32; ++i) {
            Slot slot{}; std::array<unsigned char, 24> object{};
            if (Value(chunks[0] + i * sizeof(Slot), &slot) && Pointer(slot.object) && Read(slot.object, object.data(), object.size())
                && At<int32_t>(object.data(), 12) == i && InImage(At<uintptr_t>(object.data(), 0)) && Pointer(At<uintptr_t>(object.data(), 16))) ++valid;
        }
        if (valid < 16) return false;
        array_ = candidate; chunks_ = std::move(chunks); array_address_ = address; return true;
    }
    bool VisitNameBlocks(auto visit) {
        std::vector<unsigned char> data(65536*stride_);
        for (uint32_t block=0;block<=pool_block_;++block) {
            uintptr_t address=0;
            const size_t size=block==pool_block_ ? pool_cursor_ : data.size();
            if (size>data.size() || !Value(pool_address_+16+block*8,&address) || !Pointer(address)) return false;
            if (!size) continue;
            if (!Read(address,data.data(),size)) return false;
            for (size_t pos=0;pos+text_offset_<=size;) {
                const auto header=At<uint16_t>(data.data(),pos+text_offset_-2);
                const size_t length=header>>shift_, bytes=length*((header&1) ? 2 : 1);
                if (!length || length>1023 || bytes>size-pos-text_offset_) break;
                if (!(header&1)) visit(std::string_view(reinterpret_cast<const char*>(data.data()+pos+text_offset_),length));
                pos+=(text_offset_+bytes+stride_-1)&~size_t(stride_-1);
            }
        }
        return true;
    }
    bool CheckPool(uintptr_t address) {
        std::array<unsigned char, 24> state{}; std::array<unsigned char, 128> bytes{};
        if (!Read(address, state.data(), state.size())) return false;
        const auto block = At<uint32_t>(state.data(), 8), cursor = At<uint32_t>(state.data(), 12);
        const auto first = At<uintptr_t>(state.data(), 16);
        if (block > 8191 || cursor < 32 || cursor > 262144 || !Pointer(first) || !Read(first, bytes.data(), bytes.size())) return false;
        for (uint32_t text : {2u, 6u}) {
            const uint32_t stride = text == 2 ? 2 : 4, next = (text + 4 + stride - 1) & ~(stride - 1);
            if (std::memcmp(bytes.data() + text, "None", 4) || std::memcmp(bytes.data() + next + text, "ByteProperty", 12)) continue;
            const auto none = At<uint16_t>(bytes.data(), text - 2), byte = At<uint16_t>(bytes.data(), next + text - 2);
            for (uint32_t shift = 1; shift < 12; ++shift) if ((none >> shift) == 4 && (byte >> shift) == 12 && !(none & 1) && !(byte & 1)) {
                pool_address_ = address; pool_block_ = block; pool_cursor_ = cursor;
                text_offset_ = text; stride_ = stride; shift_ = shift; names_.clear(); classes_.clear(); return true;
            }
        }
        return false;
    }
    bool CheckPair(uintptr_t array, uintptr_t pool, bool case_names) {
        case_names_ = case_names;
        if (!CheckArray(array) || !CheckPool(pool)) return false;
        unsigned valid = 0, distant = 0;
        for (int i = 0; i < 32; ++i) {
            Slot slot{}; Object object{};
            if (!GetObject(i, &slot, &object) || Name(object.name, object.number).empty()) continue;
            const auto type = ClassName(object.type);
            if (type == "Class" || type == "Package" || type == "ScriptStruct" || type == "Enum" || type == "Function") ++valid;
        }
        for (int i = 1; i <= 16; ++i) {
            Slot slot{}; Object object{};
            if (GetObject(static_cast<int32_t>(static_cast<int64_t>(array_.count - 1) * i / 16), &slot, &object)
                && !Name(object.name, object.number).empty() && !ClassName(object.type).empty()) ++distant;
        }
        return valid >= 16 && distant >= 4;
    }
    void DiscoverPage() {
        if (range_index_ == ranges_.size()) { stage_ = Stage::Roots; return; }
        const auto& range = ranges_[range_index_];
        if (range.size > 64 * 1024 * 1024) { Finish("Image data range exceeds capture bound"); return; }
        std::array<unsigned char, 4096 + 32> bytes{};
        const auto amount = std::min(bytes.size(), range.size - range_offset_);
        if (Read(range.address + range_offset_, bytes.data(), amount)) for (size_t i = 0; i + 32 <= amount && i < 4096; i += 8) {
            const auto array = At<ObjectArray>(bytes.data(), i);
            const auto address = range.address + range_offset_ + i;
            if (Pointer(array.chunks) && array.count >= 128 && array.count <= 2000000 && array.capacity >= array.count
                && array.num_chunks > 0 && array.num_chunks <= 128 && array.max_chunks >= array.num_chunks && array.max_chunks <= 128
                && array.count <= array.num_chunks * 65536 && CheckArray(address)) arrays_.push_back(address);
            const auto block = At<uint32_t>(bytes.data(), i + 8), cursor = At<uint32_t>(bytes.data(), i + 12);
            if (block <= 8191 && cursor >= 32 && cursor <= 262144 && Pointer(At<uintptr_t>(bytes.data(), i + 16)) && CheckPool(address)) pools_.push_back(address);
            if (arrays_.size() > 8 || pools_.size() > 8) { Finish("Ambiguous reflection table candidates"); return; }
        }
        range_offset_ += std::min(size_t{4096}, range.size - range_offset_);
        if (range_offset_ == range.size) { ++range_index_; range_offset_ = 0; }
    }
    void ChooseRoots() {
        uintptr_t chosen_array = 0, chosen_pool = 0; bool chosen_case = false;
        for (auto array : arrays_) for (auto pool : pools_) for (bool case_names : {false, true}) if (CheckPair(array, pool, case_names)) {
            if (chosen_array) { Finish("Multiple validated reflection layouts; no UI interpretation"); return; }
            chosen_array = array; chosen_pool = pool; chosen_case = case_names;
        }
        if (!chosen_array || !CheckPair(chosen_array, chosen_pool, chosen_case)) { Finish("Reflection roots unavailable; no UI interpretation"); return; }
        stage_ = Stage::Objects; status_ = "Enumerating live UI identities";
    }
    void EnumerateBatch() {
        constexpr size_t batch_size = 128;
        const auto count = (std::min)(batch_size, static_cast<size_t>(array_.count) - visited_);
        std::array<Slot, batch_size> slots;
        // The aligned batch divides Unreal's 65536-slot chunks. Never retain
        // a batch across frames. Recheck selected objects before using them.
        const bool bulk = count && Read(chunks_[visited_ / 65536] + (visited_ % 65536) * sizeof(Slot),
            slots.data(), count * sizeof(Slot));
        for (size_t batch = 0; batch < count; ++batch, ++visited_) {
            Slot slot{}; Object object{};
            if (bulk) {
                slot = slots[batch];
                if (!ReadSlot(static_cast<int32_t>(visited_), slot, &object)) continue;
            } else if (!GetObject(static_cast<int32_t>(visited_), &slot, &object)) continue;
            // Static Blueprint calls use the native class default object.
            // Keep this one receiver separate from all gameplay instances.
            if ((binding_only_ || root_only_) && (object.flags & 0x10)
                && Name(object.name, object.number) == "Default__SilverUtility"
                && Path(object.type) == "/Script/SPGameFramework.SilverUtility")
                player_.types["Default__SilverUtility"] = {slot.object,object.index,slot.serial,object.type};
            if (binding_only_ && (object.flags & 0x30)) continue;
            const auto kind = ClassName(object.type);
            if (photo_only_) {
                if (!(object.flags & 0x30) && (kind == "SPPhotoSystem" || kind == "SPScreenshotSystem"
                    || kind.ends_with("GameViewportClient") || kind == "UMG_PhotoUI_Main_C" || kind == "UMG_PhotoUI_Share_C"))
                    photo_objects_.push_back({slot.object,object.index,slot.serial,object.type});
                if (kind != "Class" && kind != "SPGameUIManager") continue;
            } else if (root_only_ || binding_only_) {
                if (!(object.flags & 0x30)) {
                    const Identity id{slot.object, object.index, slot.serial, object.type};
                    if (kind == "SPCameraProxyComponent") player_.proxies.push_back(id);
                    if (kind == "SPPawnAvatarComponent") player_.avatars.push_back(id);
                    if (kind == "NPCFlowManager" || kind == "NPCCrowdManager" || kind == "SPRoleManagerSystem" || kind == "SPCharacterInfoFacade")
                        player_.systems.push_back(id);
                    if (kind == "SPGameSystemManager" && Path(object.type) == "/Script/SPGameCore.SPGameSystemManager")
                        player_.managers.push_back(id);
                    if (kind == "ScriptStruct" || kind == "Class") {
                        const auto name = Name(object.name, object.number);
                        if (kind == "ScriptStruct" && (name == "MinimalViewInfo"
                            || name == "TViewTarget") && ObjectName(object.outer) == "/Script/Engine")
                            player_.types[name] = id;
                        if (kind == "Class" && !_stricmp(name.c_str(), "Character")
                            && ObjectName(object.outer) == "/Script/Engine") player_.types["Character"] = id;
                        if (kind == "Class" && (name == "SkinnedMeshComponent"
                            || name == "PrimitiveComponent" || name == "SceneComponent")
                            && ObjectName(object.outer) == "/Script/Engine") player_.types[name] = id;
                        if ((name == "SPCameraSystemContext" || name == "SPCameraCoreModule"
                             || name == "SPCameraRoleSlotManageModule" || name == "SP_EntryPointID"
                             || name == "SPPawnAvatarComponent" || name == "SPCameraProxyComponent" || name == "SPStructComponentBridge"
                             || name == "SceneNPCActor" || name == "HumanFlowActor"
                             || name == "NPCFlowConfig" || name == "NPCFlowManager" || name == "SPRoleManagerSystem" || name == "SPCharacterInfoFacade"
                             || name == "NPCCrowdManager" || name == "NPCCrowdConfig"
                             || name == "CameraBasicConfig" || name == "SPZoomInputEntryPointExtConfig"
                             || name == "SPObserveCameraEntryPointExtConfig" || name == "SPCameraCollisionModule")
                            && ObjectName(object.outer) == "/Script/SPGameFramework") player_.types[name] = id;
                    }
                    if (kind == "Function") {
                        const auto owner = ClassName(object.outer);
                        if (owner == "SilverUtility" && Name(object.name, object.number) == "SetCameraDitherState"
                            && Path(object.outer) == "/Script/SPGameFramework.SilverUtility") player_.types["SetCameraDitherState"] = id;
                        if (owner == "SPRoleManagerSystem") {
                            const auto name = Name(object.name, object.number);
                            if ((name == "Vr_IsRidingState" || name == "Vr_GetRidingStateDetail"
                                 || name == "Ca_GetCurrentCharacter" || name == "GetHorseActor" || name == "Qm_IsCharacterInNormalLocomotion")
                                && Path(object.outer) == "/Script/SPGameFramework.SPRoleManagerSystem") player_.types[name] = id;
                        }
                        if (owner == "SPCharacterInfoFacade" && Name(object.name, object.number) == "GetCharacterSpecialMoveState"
                            && Path(object.outer) == "/Script/SPGameFramework.SPCharacterInfoFacade")
                            player_.types["GetCharacterSpecialMoveState"] = id;
                        if (owner == "SPStructComponentBridge") {
                            const auto name = Name(object.name, object.number);
                            if ((name == "K2_GetActiveTPSOrStrafeState" || name == "K2_HasCharacterStatesComponent")
                                && Path(object.outer) == "/Script/SPGameFramework.SPStructComponentBridge") player_.types[name] = id;
                        }
                        if (owner == "PrimitiveComponent" && Name(object.name, object.number) == "SetDitherByCameraOption"
                            && Path(object.outer) == "/Script/Engine.PrimitiveComponent") player_.types["SetDitherByCameraOption"] = id;
                        if (owner == "SceneComponent" || owner == "SPPawnAvatarComponent" || owner == "Actor"
                            || owner == "SkinnedMeshComponent") {
                            const auto name = Name(object.name, object.number);
                            if ((name == "GetSkeletalMeshPartComponent" && Path(object.outer) == "/Script/SPGameFramework.SPPawnAvatarComponent")
                                || (name == "GetBoneIndex"
                                    && Path(object.outer) == "/Script/Engine.SkinnedMeshComponent")
                                || ((name == "GetComponentByClass" || name == "K2_GetActorRotation")
                                    && Path(object.outer) == "/Script/Engine.Actor")
                                || ((name == "DoesSocketExist"
                                     || name == "GetSocketLocation" || name == "K2_SetRelativeRotation")
                                    && Path(object.outer) == "/Script/Engine.SceneComponent")) player_.types[name] = id;
                        }
                    }
                }
                // Class objects normally precede their functions. Resolve the
                // owner name lazily if the registration order is reversed.
                if (kind == "Function") {
                    if ((object.outer == camera_class_ || (!camera_class_ && ClassName(object.outer) == "SPCameraGameSystem"))
                        && Path(object.outer) == "/Script/SPGameFramework.SPCameraGameSystem") {
                        const auto name = Name(object.name, object.number);
                        const Identity id{slot.object, object.index, slot.serial, object.type};
                        if (name == "GetZoomInfo") view_objects_[Zoom] = ++view_counts_[Zoom] == 1 ? id : Identity{};
                        if (name == "IsIndoorCameraActive") player_.types[name] = id;
                        if (name == "SetIgnoreDither") dither_function_ = ++dither_count_ == 1 ? id : Identity{};
                        if (name == "EnableStateEntryPointModify" || name == "StopStateEntryPointModify") {
                            const auto role = name == "EnableStateEntryPointModify" ? Start : Stop;
                            view_objects_[role] = ++view_counts_[role] == 1 ? id : Identity{};
                        }
                    }
                    continue;
                }
                if (kind == "ScriptStruct") {
                    const auto name = Name(object.name, object.number);
                    if ((name == "SPCameraStateOverrideConfig" || name == "SPCameraBoneOverrideConfig")
                        && ObjectName(object.outer) == "/Script/SPGameFramework") {
                        const auto role = name == "SPCameraStateOverrideConfig" ? Config : Bone;
                        view_objects_[role] = ++view_counts_[role] == 1
                            ? Identity{slot.object, object.index, slot.serial, object.type} : Identity{};
                    }
                }
                if (kind == "Class" && Name(object.name, object.number) == "SPCameraGameSystem"
                    && ObjectName(object.outer) == "/Script/SPGameFramework") camera_class_ = slot.object;
                if (kind == "SPCameraGameSystem" && !(object.flags & 0x30)
                    && Path(object.type) == "/Script/SPGameFramework.SPCameraGameSystem")
                    camera_ = ++camera_count_ == 1 ? Identity{slot.object, object.index, slot.serial, object.type} : Identity{};
                if (binding_only_) continue;
            }
            if (kind == "ScriptStruct") {
                const auto name = Name(object.name, object.number), package = ObjectName(object.outer);
                if ((package == "/Script/UMG" && name == "UserWidgetPool") || (package == "/Script/SlateCore" && name == "SlateBrush"))
                    native_[name] = slot.object;
            }
            if (kind == "Class") {
                const auto name = Name(object.name, object.number), package = ObjectName(object.outer);
                if ((package == "/Script/UMG" && (name == "Widget" || name == "UserWidget" || name == "PanelWidget" || name == "PanelSlot" || name == "WidgetTree" || name == "CanvasPanel" || name == "WidgetSwitcher"))
                    || (package == "/Script/SPGameFramework" && name == "SPGameUIManager")) {
                    if (native_.contains(name) && native_[name] != slot.object) { Finish("Duplicate native UI class identity"); return; }
                    native_[name] = slot.object;
                    // Resolve the class layout as soon as the four native
                    // types are known. Earlier instances are checked later.
                    if (!manager_type_ && native_.contains("SPGameUIManager") && native_.contains("Widget")
                        && native_.contains("UserWidget") && native_.contains("PanelWidget")) {
                        if (!ResolveInheritance()) { Finish("UI inheritance metadata did not validate"); return; }
                        manager_type_ = native_.at("SPGameUIManager");
                    }
                }
            }
            if (kind == "SPRoleManagerSystem" && !(object.flags & (0x10 | 0x20))
                && Path(object.type) == "/Script/SPGameFramework.SPRoleManagerSystem")
                roles_.push_back({slot.object, object.index, slot.serial, object.type});
            if (kind != "Class" && kind != "Function" && kind != "ScriptStruct" && kind != "Enum" && kind != "Package"
                && !(object.flags & (0x10 | 0x20)) && (!manager_type_ || ManagerClass(object.type)))
                objects_.push_back({slot.object, object.index, slot.serial, object.type});
        }
        if (visited_ != static_cast<size_t>(array_.count)) return;
        if (binding_only_) {
            camera_complete_ = true;
            if (view_only_ ? ViewCurrent() : CameraFunctionCurrent()) {
                // Derive the field layout from this function alone, independent of UMG.
                for (uint32_t offset : {0x40u, 0x48u}) {
                    super_offset_ = offset;
                    properties_.clear();
                    if (view_only_ ? ViewProperties(Start).contains("ModifyConfig") : CameraSignature()) break;
                }
            }
            Finish("Camera lookup complete");
            return;
        }
        stage_ = Stage::Metadata;
    }
    bool IsA(uintptr_t type, uintptr_t expected) {
        std::set<uintptr_t> seen;
        for (unsigned i = 0; type && i < 32; ++i) {
            Object object{};
            if (!seen.insert(type).second || !Live(type, &object)) return false;
            if (type == expected) return true;
            if (!Value(type + super_offset_, &type)) return false;
        }
        return false;
    }
    bool Fields(uintptr_t owner, std::map<std::string, Property>* result, bool compact) {
        uintptr_t field = 0; int32_t size = 0;
        if (!Value(owner + super_offset_ + 0x18, &size) || size <= 0 || size > 0x100000
            || !Value(owner + super_offset_ + 0x10, &field)) return false;
        std::set<uintptr_t> seen;
        for (unsigned i = 0; field && i < 256; ++i) {
            std::array<unsigned char, 96> bytes{};
            if (!Pointer(field) || !seen.insert(field).second || !Read(field, bytes.data(), bytes.size())) return false;
            const auto declared = At<uintptr_t>(bytes.data(), 0x10), kind = At<uintptr_t>(bytes.data(), 8);
            const auto next = At<uintptr_t>(bytes.data(), compact ? 0x18 : 0x20);
            const size_t name_offset = compact ? 0x20 : 0x28, dim_offset = compact ? 0x30 : 0x38;
            const auto name = Name(At<uint32_t>(bytes.data(), name_offset + (case_names_ ? 4 : 0)));
            const auto dim = At<int32_t>(bytes.data(), dim_offset), element = At<int32_t>(bytes.data(), dim_offset + 4);
            const auto offset = At<int32_t>(bytes.data(), compact ? 0x44 : 0x4c);
            std::array<uint32_t, 3> kind_name{};
            if ((compact ? (declared & ~uintptr_t{1}) != owner : declared != owner || bytes[0x18] != 1)
                || name.empty() || !Pointer(kind) || !Read(kind, kind_name.data(), case_names_ ? 12 : 8)
                || dim < 1 || dim > 4096 || element <= 0 || offset < 0 || offset > size
                || static_cast<int64_t>(element) * dim > size - offset) return false;
            const auto type = Name(kind_name[case_names_ ? 1 : 0]);
            if (!type.ends_with("Property")) return false;
            if (dim == 1) result->emplace(name, Property{type, offset, element, owner, At<uint64_t>(bytes.data(), dim_offset + 8)});
            field = next;
        }
        return field == 0;
    }
    const std::map<std::string, Property>& Properties(uintptr_t type) {
        if (properties_.contains(type)) return properties_.at(type);
        auto& result = properties_[type];
        std::set<uintptr_t> seen;
        for (unsigned i = 0; type && i < 32; ++i) {
            Object object{};
            if (!seen.insert(type).second || !Live(type, &object)) break;
            std::map<std::string, Property> fields;
            if (!Fields(type, &fields, false)) { fields.clear(); if (!Fields(type, &fields, true)) { fields.clear(); } }
            result.insert(fields.begin(), fields.end());
            if (!Value(type + super_offset_, &type)) break;
        }
        return result;
    }
    std::optional<Property> StructMember(const Property& container, const char* structure, const char* member) {
        if (container.type != "StructProperty" || !native_.contains(structure)) return std::nullopt;
        int32_t size = 0;
        if (!Value(native_.at(structure) + super_offset_ + 0x18, &size) || size != container.size) return std::nullopt;
        const auto& fields = Properties(native_.at(structure));
        const auto found = fields.find(member);
        if (found == fields.end() || found->second.offset < 0 || found->second.size > size - found->second.offset) return std::nullopt;
        return found->second;
    }
    bool ResolveInheritance() {
        unsigned matches = 0;
        for (uint32_t offset : {0x40u, 0x48u}) {
            uintptr_t user_super = 0, panel_super = 0;
            if (Value(native_["UserWidget"] + offset, &user_super) && Value(native_["PanelWidget"] + offset, &panel_super)
                && user_super == native_["Widget"] && panel_super == native_["Widget"]) { ++matches; super_offset_ = offset; }
        }
        return matches == 1;
    }
    bool ManagerClass(uintptr_t type) {
        const auto [it, inserted] = ui_types_.try_emplace(type, false);
        if (inserted) it->second = IsA(type, manager_type_);
        return it->second;
    }
    void ResolveMetadata() {
        for (const char* name : {"Widget", "UserWidget", "PanelWidget", "PanelSlot", "WidgetTree", "SPGameUIManager"})
            if (!native_.contains(name)) { Finish(std::string("Native class not found: ") + name); return; }
        if (!Properties(native_["Widget"]).contains("RenderOpacity") || !Properties(native_["UserWidget"]).contains("WidgetTree")
            || !Properties(native_["SPGameUIManager"]).contains("SPGameMainWidget")) {
            Finish("UI field metadata incomplete; no widget value reads"); return;
        }
        stage_ = Stage::Widgets; status_ = "Capturing manager and widget hierarchy";
    }
    uintptr_t ObjectField(uintptr_t address, const std::map<std::string, Property>& props, const char* name) {
        const auto it = props.find(name);
        if (it == props.end() || it->second.size != 8 || (it->second.type != "ObjectProperty" && it->second.type != "ObjectPtrProperty")) return 0;
        uintptr_t target = 0; Object object{};
        return Value(address + it->second.offset, &target) && Live(target, &object) ? target : 0;
    }
    const char* ManagerOwnerIssue(const Identity& identity, const Object& manager) {
        const auto name = Name(manager.name, manager.number);
        if (name.empty() || name.find("Default__") != std::string::npos) return "Invalid UI manager name";
        std::set<uintptr_t> seen{identity.address};
        auto address = manager.outer;
        for (unsigned depth = 1; address && depth < 24; ++depth) {
            if (!seen.insert(address).second) return "UI manager ownership cycle";
            Object owner{}, confirmed{};
            Slot slot{};
            if (!ReadHeader(address, &owner) || (owner.flags & (0x30 | 0x40000000))) return "UI owner header unavailable";
            if (!GetSlot(owner.index, &slot) || !slot.Reachable() || slot.object != address)
                return "UI owner slot unavailable";
            // Intermediate outers supply names only. A plugin can give an instance
            // a private method table. Validate its class through the live native
            // metaclass instead. Never follow or call that table.
            if (!InImage(owner.table)) {
                Object type{}, manager_class{};
                if (!owner.outer || !Pointer(owner.table) || !Live(owner.type, &type)
                    || !Live(manager_type_, &manager_class) || !IsA(type.type, manager_class.type))
                    return "UI owner class unavailable";
            }
            if (!ReadHeader(address, &confirmed) || owner != confirmed) return "UI owner changed during scan";
            const auto part = Name(owner.name, owner.number);
            if (part.empty() || part.find("Default__") != std::string::npos) return "Invalid UI owner name";
            if (!owner.outer) return part == "/Engine/Transient" ? nullptr : "UI manager outside transient package";
            address = owner.outer;
        }
        return address ? "UI manager ownership chain too deep" : "Missing UI manager owner";
    }
    std::optional<RootBinding> BindMainWidget(const Identity& identity, const Object& object) {
        const auto& props = Properties(object.type);
        const auto root = ObjectField(identity.address, props, "SPGameMainWidget");
        Object root_object{};
        if (!root || !Live(root, &root_object) || !IsA(root_object.type, native_["UserWidget"])) return std::nullopt;
        properties_.erase(root_object.type);
        const auto& root_props = Properties(root_object.type);
        const auto opacity = root_props.find("RenderOpacity"), visibility = root_props.find("Visibility");
        Slot root_slot{}; Object confirmed{};
        Object manager{};
        if (!Live(identity, &manager) || manager != object || ManagerOwnerIssue(identity, manager) || (root_object.flags & (0x10 | 0x20))
            || opacity == root_props.end() || opacity->second.type != "FloatProperty" || opacity->second.size != 4
            || visibility == root_props.end() || visibility->second.type != "EnumProperty" || visibility->second.size != 1
            || opacity->second.owner != native_["Widget"] || visibility->second.owner != native_["Widget"]
            || !GetObject(root_object.index, &root_slot, &confirmed) || root_slot.object != root) return std::nullopt;
        return RootBinding{array_address_, identity, {root, root_object.index, root_slot.serial, root_object.type},
            object, root_object, props.at("SPGameMainWidget").offset, visibility->second.offset, opacity->second.offset, case_names_};
    }
    void Link(uintptr_t from, const char* field, uintptr_t to) {
        if (!to) return;
        ++tree_links_;
        if (!root_only_) lines_.push_back("link from=" + Hex(from) + " field=" + field + " to=" + Hex(to) + " path=" + Path(to));
        if (stage_ == Stage::Hierarchy && (std::strcmp(field, "child") == 0 || std::strcmp(field, "RootWidget") == 0)
            && queued_widgets_.insert(to).second) {
            Object object{}; Slot slot{};
            if (Live(to, &object) && GetObject(object.index, &slot, &object) && slot.object == to && IsA(object.type, native_["Widget"]))
                hierarchy_.push_back({to, object.index, slot.serial, object.type});
        }
    }
    void CaptureObject() {
        if (object_cursor_ == objects_.size()) {
            root_scan_complete_ = true;
            if (!managers_) {
                Finish(manager_issue_ ? std::string("Capture incomplete: ") + manager_issue_ : "Waiting for a live UI manager");
                return;
            }
            if (managers_ != 1) { Finish("Multiple live UI managers found"); return; }
            if (!root_binding_) { Finish("UI manager found, waiting for the main widget"); return; }
            if (root_only_) { Finish("Live UI manager and main widget resolved"); return; }
            stage_ = Stage::Hierarchy;
            hierarchy_.push_back(root_binding_->widget);
            queued_widgets_.insert(root_binding_->widget.address);
            status_ = "Capturing the manager's widget hierarchy";
            return;
        }
        const auto identity = objects_[object_cursor_++];
        if (!ManagerClass(identity.type)) return;
        Slot slot{}; Object object{};
        if (!GetObject(identity.index, &slot, &object) || slot.object != identity.address || slot.serial != identity.serial || object.type != identity.type) { ++changed_; return; }
        if ((object.flags & 0x30) || !IsA(object.type, manager_type_)) return;
        if (const auto* issue = ManagerOwnerIssue(identity, object)) { manager_issue_ = issue; return; }
        if (++managers_ > 16) { Finish("Capture incomplete: UI manager limit reached"); return; }
        const auto binding = BindMainWidget(identity, object);
        if (binding) { root_binding_ = binding; Link(identity.address, "SPGameMainWidget", binding->widget.address); }
    }
    void CaptureWidget() {
        if (hierarchy_.empty()) { Finish("Capture complete; live manager and widgets observed (hidden subtrees omitted)"); return; }
        if (widgets_ >= 4096) { Finish("Capture incomplete: UI object limit reached"); return; }
        const auto identity = hierarchy_.front(); hierarchy_.pop_front();
        Slot slot{}; Object object{};
        if (!GetObject(identity.index, &slot, &object) || slot.object != identity.address || slot.serial != identity.serial || object.type != identity.type) { ++changed_; return; }
        const auto& props = Properties(object.type);
        std::string line = "widget address=" + Hex(identity.address) + " index=" + std::to_string(identity.index)
            + " serial=" + std::to_string(identity.serial) + " class=" + ClassName(object.type) + " path=" + Path(identity.address);
        bool hidden = false;
        ++widgets_;
        if (const auto it = props.find("RenderOpacity"); it != props.end() && it->second.type == "FloatProperty" && it->second.size == 4) {
            float opacity = 0;
            if (Value(identity.address + it->second.offset, &opacity) && std::isfinite(opacity)) line += " opacity=" + std::to_string(opacity);
        }
        if (const auto it = props.find("Visibility"); it != props.end() && it->second.size == 1 && (it->second.type == "ByteProperty" || it->second.type == "EnumProperty")) {
            uint8_t visibility = 0;
            if (Value(identity.address + it->second.offset, &visibility) && visibility <= 4) {
                line += " visibility=" + std::to_string(visibility);
                hidden = visibility == 1 || visibility == 2;
            }
        }
        lines_.push_back(std::move(line));
        const auto slot_address = ObjectField(identity.address, props, "Slot");
        Object panel_slot{};
        if (slot_address && Live(slot_address, &panel_slot) && IsA(panel_slot.type, native_["PanelSlot"])) {
            const auto& slot_props = Properties(panel_slot.type);
            if (ObjectField(slot_address, slot_props, "Content") == identity.address) Link(identity.address, "parent", ObjectField(slot_address, slot_props, "Parent"));
        }
        if (hidden) {
            lines_.push_back("pruned address=" + Hex(identity.address) + " reason=hidden_or_collapsed_subtree"); return;
        }
        const auto tree = ObjectField(identity.address, props, "WidgetTree"); Object tree_object{};
        if (tree && Live(tree, &tree_object) && IsA(tree_object.type, native_["WidgetTree"])) {
            Link(identity.address, "WidgetTree", tree);
            Link(tree, "RootWidget", ObjectField(tree, Properties(tree_object.type), "RootWidget"));
        }
        const auto slots = props.find("Slots");
        if (IsA(object.type, native_["PanelWidget"]) && slots != props.end() && slots->second.type == "ArrayProperty" && slots->second.size == 16) {
            Array children{};
            if (Value(identity.address + slots->second.offset, &children) && children.count >= 0 && children.count <= 512
                && children.capacity >= children.count && children.capacity <= 4096 && (children.count == 0 || Pointer(children.data)))
                for (int32_t i = 0; i < children.count; ++i) {
                    uintptr_t child_slot = 0; Object child_object{};
                    if (!Value(children.data + i * sizeof(uintptr_t), &child_slot) || !Live(child_slot, &child_object) || !IsA(child_object.type, native_["PanelSlot"])) continue;
                    const auto& child_props = Properties(child_object.type);
                    if (ObjectField(child_slot, child_props, "Parent") == identity.address) Link(identity.address, "child", ObjectField(child_slot, child_props, "Content"));
                }
        }
    }
};
}
