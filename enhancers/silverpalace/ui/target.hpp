// SPDX-License-Identifier: MIT
#pragma once
#include "capture.hpp"
#include "hide.hpp"
#include <span>

namespace silverpalace::ui_hide {
// Revalidate the array slot and UObject header, including the numbered name and
// outer. A manager/root replacement is distinct from destruction of the old root.
class Target {
public:
    Target(ui_capture::ReadMemory reader, const ui_capture::RootBinding& binding) : read_(reader), binding_(binding) {}
    Target(ui_capture::ReadMemory reader, const ui_capture::WidgetBinding& binding)
        : read_(reader), binding_(binding.root), root_(binding.root), edges_(binding.edges) {
        binding_.widget = binding.widget; binding_.widget_header = binding.header;
    }
    uintptr_t Address() const { return binding_.widget.address; }
    bool OwnsRoot(const Target* verified = nullptr) const {
        // During one read-only pass the parent has already proved the shared
        // part of this path. Peers and pooled entries still check their suffix.
        if (verified && root_ && verified->root_ && *root_ == *verified->root_
            && binding_.manager == verified->binding_.manager) {
            const auto first = std::mismatch(edges_.begin(), edges_.end(),
                                             verified->edges_.begin(), verified->edges_.end()).first;
            return CheckEdges({first, edges_.end()});
        }
        uintptr_t root = 0;
        return Check(&binding_.manager, binding_.manager_header) == Access::Live
            && read_(binding_.manager.address + binding_.main_widget_offset, &root, sizeof(root))
            && root == (root_ ? root_->widget.address : Address())
            && (!root_ || Check(&root_->widget, root_->widget_header) == Access::Live)
            && CheckEdges(edges_);
    }
    // Snapshot walks go from leaf to root. The leaf proves all ancestor
    // links once, but each node still needs its own live identity and state.
    static bool Observe(ui_capture::ReadMemory read, const ui_capture::WidgetBinding& node,
                        const ui_capture::WidgetBinding& leaf, State* state) {
        Target target(read, node.root);
        if (&node == &leaf) {
            if (!target.OwnsRoot() || target.Check(&target.binding_.widget, node.root.widget_header) != Access::Live
                || !target.CheckEdges(node.edges)) return false;
        } else if (node.root != leaf.root || node.edges.size() > leaf.edges.size()
                   || !std::equal(node.edges.begin(), node.edges.end(), leaf.edges.begin())) return false;
        target.binding_.widget = node.widget;
        target.binding_.widget_header = node.header;
        return target.Read(state) == Access::Live;
    }
    Access Read(State* state) const {
        const auto access = Check(&binding_.widget, binding_.widget_header);
        if (access != Access::Live) return access;
        return read_(Address() + binding_.visibility_offset, &state->visibility, sizeof(state->visibility))
            && read_(Address() + binding_.opacity_offset, &state->opacity, sizeof(state->opacity)) ? Access::Live : Access::Unreadable;
    }
private:
    ui_capture::ReadMemory read_;
    mutable ui_capture::RootBinding binding_;
    mutable std::optional<ui_capture::RootBinding> root_;
    std::vector<ui_capture::Edge> edges_;
    bool CheckEdges(std::span<const ui_capture::Edge> edges) const {
        for (const auto& edge : edges) {
            uintptr_t current = 0;
            int32_t count = 0;
            if (!read_(edge.field, &current, sizeof(current)) || current != edge.target
                || (edge.count_field && (!read_(edge.count_field, &count, sizeof(count))
                    || count < edge.minimum_count || count > 4096))) return false;
        }
        return true;
    }
    Access Check(ui_capture::Identity* observed, const ui_capture::Object& saved) const {
        const auto& identity = *observed;
        ui_capture::ObjectArray array{};
        uintptr_t chunk = 0;
        ui_capture::Slot slot{};
        if (!read_(binding_.object_array, &array, sizeof(array))) return Access::Unreadable;
        if (identity.index < 0 || identity.index >= array.count || array.count > array.capacity
            || array.num_chunks <= identity.index / 65536 || array.num_chunks > 128 || !ui_capture::Pointer(array.chunks)) return Access::Retired;
        if (!read_(array.chunks + (identity.index / 65536) * sizeof(uintptr_t), &chunk, sizeof(chunk)) || !ui_capture::Pointer(chunk)
            || !read_(chunk + (identity.index % 65536) * sizeof(slot), &slot, sizeof(slot))) return Access::Unreadable;
        if (slot.object != identity.address || (identity.serial && slot.serial != identity.serial)
            || (slot.flags & ((1u << 28) | (1u << 29)))) return Access::Retired;
        std::array<unsigned char, 48> bytes{};
        if (!read_(identity.address, bytes.data(), binding_.case_names ? 48 : 40)) return Access::Unreadable;
        if (ui_capture::At<uintptr_t>(bytes.data(), 0) != saved.table
            || (ui_capture::At<uint32_t>(bytes.data(), 8) & (0x10 | 0x20 | 0x8000 | 0x10000 | 0x40000000))
            || ui_capture::At<int32_t>(bytes.data(), 12) != identity.index
            || ui_capture::At<uintptr_t>(bytes.data(), 16) != identity.type
            || ui_capture::At<uint32_t>(bytes.data(), binding_.case_names ? 28 : 24) != saved.name
            || ui_capture::At<uint32_t>(bytes.data(), binding_.case_names ? 32 : 28) != saved.number
            || ui_capture::At<uintptr_t>(bytes.data(), binding_.case_names ? 40 : 32) != saved.outer) return Access::Retired;
        // Unreal assigns this lazily. Once observed, retain it so replacement
        // detection remains strict even if the new object reuses its address.
        if (!observed->serial && slot.serial > 0) observed->serial = slot.serial;
        return Access::Live;
    }
};
}
