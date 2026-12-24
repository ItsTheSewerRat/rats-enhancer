// SPDX-License-Identifier: MIT
#pragma once
#include <reshade_api.hpp>
#include <array>
#include <cstdint>

namespace silverpalace {
// ReShade 6.9 rotates four ImGui upload buffers by runtime frame, independently
// of the game's back-buffer index. A generated frame can reuse a slot while
// earlier draws are still queued. Keep this on the primary runtime, across
// changes of presentation thread. DXGI serializes these callbacks per queue.
class OverlaySync {
    reshade::api::fence fence_{};
    std::array<uint64_t,4> submitted_{};
    uint64_t frame_ = 0, stalled_ = 0;
    bool unavailable_ = false, drawing_ = false;

public:
    // reshade_overlay runs just before the host uploads ImGui geometry.
    void BeforeUpload(auto* runtime, bool open) {
        auto& slot = submitted_[frame_ % submitted_.size()];
        if (unavailable_ || (!open && !slot)) return;
        auto* device = runtime->get_device();
        if (!fence_.handle && (device->get_api() != reshade::api::device_api::d3d12 ||
            runtime->get_back_buffer_count() <= submitted_.size() ||
            !device->create_fence(0,reshade::api::fence_flags::none,&fence_))) {
            unavailable_ = true;
            return;
        }
        // Drain outstanding slots even on close, since ReShade may still draw
        // an FPS counter. Never keep blocking on a queue that stopped moving.
        if (slot) {
            const auto done = device->get_completed_fence_value(fence_);
            if (done < slot && done >= stalled_ && !device->wait(fence_,slot,50'000'000))
                stalled_ = slot;
            slot = 0;
        }
        drawing_ = open;
    }

    // reshade_present follows the draw. D3D12 queue::signal submits the
    // immediate command list before placing the fence on that same queue.
    void AfterDraw(auto* runtime) {
        auto& slot = submitted_[frame_ % submitted_.size()];
        ++frame_;
        if (!drawing_) return;
        drawing_ = false;
        if (runtime->get_command_queue()->signal(fence_,frame_)) slot = frame_;
        else unavailable_ = true;
    }

    void Reset(auto* runtime) {
        if (fence_.handle) runtime->get_device()->destroy_fence(fence_);
        *this = {};
    }
};
} // namespace silverpalace
