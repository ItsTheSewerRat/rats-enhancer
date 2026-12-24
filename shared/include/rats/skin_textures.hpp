// SPDX-License-Identifier: MIT
#pragma once
#include <rats/skin.hpp>
#include <rats/game_icon.hpp>
#include <rats/skin_color.hpp>
#include <reshade_api.hpp>
#include <d3d12.h>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <string_view>
#include <vector>
#include <unordered_map>
#pragma comment(lib, "dxguid.lib")

namespace rats::ui::skin {
namespace api = reshade::api;

struct Binding {
    uint64_t id = 0;
    int width = 0, height = 0;
    std::array<int, 4> box{}; // Left, top, right, bottom in atlas pixels.

    bool Valid() const {
        return id && width > 0 && width <= 4096 && height > 0 && height <= 4096 &&
            box[0] >= 0 && box[1] >= 0 && box[2] <= width && box[3] <= height &&
            box[2] >= 2 && box[3] >= 2 && box[0] <= box[2] - 2 && box[1] <= box[3] - 2;
    }
    Sprite Region(ImTextureID view) const {
        if (!Valid()) return {};
        const auto w = static_cast<float>(width), h = static_cast<float>(height);
        // Sample texel centers to avoid bleeding from adjacent sprites.
        return {view, {(box[0] + .5f) / w, (box[1] + .5f) / h},
                      {(box[2] - .5f) / w, (box[3] - .5f) / h},
                      static_cast<float>(box[2] - box[0]) / (box[3] - box[1])};
    }
};
using Bindings = std::array<Binding, Count>;

struct Match {
    Slot slot = Count;
    unsigned priority = 0;
    unsigned variant = 0;
    explicit operator bool() const { return slot < Count && priority != 0; }
};

struct Image {
    uint64_t id = 0;
    uint32_t width = 0, height = 0, pitch = 0;
    api::format format{};
    Match role{};
    std::vector<uint8_t> pixels;
    // A white RGB mask is tinted by vertices. Its only variable channel is
    // linear alpha, which is identical in SDR, scRGB, PQ and HLG.
    bool white_mask = false;

    uint64_t Fingerprint() const {
        // Fingerprint packed bytes, never resource addresses or upload order.
        uint64_t hash = 14695981039346656037ull ^ (uint64_t(width) << 32) ^
            (height << 8) ^ static_cast<uint32_t>(format);
        size_t i = 0;
        for (; pixels.size() - i >= 8; i += 8) {
            uint64_t word;
            std::memcpy(&word, pixels.data() + i, sizeof(word));
            hash = (hash ^ word) * 1099511628211ull;
        }
        if (i < pixels.size()) {
            uint64_t word = 0;
            std::memcpy(&word, pixels.data() + i, pixels.size() - i);
            hash = (hash ^ word) * 1099511628211ull;
        }
        return hash;
    }
};
using Images = std::vector<std::shared_ptr<const Image>>;
using Matched = std::array<std::shared_ptr<const Image>, Count>;
// A game can reject unrelated uploads before reading the source and verify
// ambiguous candidates again once the tightly packed pixels are available.
using Identify = Match (*)(std::string_view, const Image&);

inline std::string_view ResourceLabel(ID3D12Resource* resource, char (&name)[512]) {
    wchar_t wide[512];
    UINT bytes = sizeof(wide);
    if (SUCCEEDED(resource->GetPrivateData(WKPDID_D3DDebugObjectNameW, &bytes, wide)) && bytes >= sizeof(wchar_t)) {
        const auto count = bytes / sizeof(wchar_t);
        for (size_t i = 0; i < count; ++i) name[i] = wide[i] < 128 ? char(wide[i]) : '?';
        return {name, count - (wide[count-1] == 0)};
    }
    bytes = sizeof(name);
    if (SUCCEEDED(resource->GetPrivateData(WKPDID_D3DDebugObjectName, &bytes, name)) && bytes)
        return {name, bytes - (name[bytes-1] == 0)};
    return {};
}

// Only static, complete D3D12 uploads. Never retain the game's SRV, sample
// its render targets or change the submitted copy. Discovery is opt-in.
class Uploads {
    static constexpr size_t budget = 64 * 1024 * 1024;
    std::mutex mutex_;
    Images images_;
    Bindings wanted_{};
    bool has_bindings_ = false;
    Matched matched_{};
    std::array<bool, Count> ambiguous_{};
    Identify identify_ = nullptr;
    size_t bytes_ = 0;
    ULONGLONG until_ = 0;
    std::atomic_bool active_{false};
    std::atomic_uint revision_{1};

    bool Missing(uint32_t w = 0, uint32_t h = 0) const {
        if (!has_bindings_) return false;
        for (size_t i = 0; i < Count; ++i) {
            const auto& b = wanted_[i];
            if (!matched_[i] && b.Valid() && (!w || (b.width == int(w) && b.height == int(h)))) return true;
        }
        return false;
    }
    void Select(const std::shared_ptr<const Image>& im) {
        const auto role = im->role;
        if (role && !wanted_[role.slot].Valid()) {
            auto& previous = matched_[role.slot];
            if (role.priority == 1 && previous && previous->role.priority == 1 && previous->id != im->id) {
                ambiguous_[role.slot] = true;
                previous.reset();
            } else if ((role.priority > 1 || !ambiguous_[role.slot]) &&
                       (!previous || previous->role.priority < role.priority)) previous = im;
        }
        for (size_t i = 0; i < Count; ++i) {
            const auto& b = wanted_[i];
            if (b.id == im->id && b.width == int(im->width) && b.height == int(im->height)) matched_[i] = im;
        }
    }
    void Reselect() {
        matched_ = {};
        ambiguous_ = {};
        for (const auto& image : images_) Select(image);
        revision_.fetch_add(1,std::memory_order_release);
    }
    void Refresh() {
        const bool full = bytes_ >= budget || images_.size() >= 256;
        if (full || (until_ && GetTickCount64() >= until_)) until_ = 0;
        active_.store(!full && (identify_ || until_ || Missing()),std::memory_order_relaxed);
    }
public:
    struct State { Images images; bool searching; };
    State Snapshot() {
        const std::lock_guard lock(mutex_);
        Refresh();
        return {images_, until_ != 0};
    }
    // Overlay consumers can reuse their own GPU views until an upload,
    // a better match or a binding change invalidates their selection.
    unsigned Revision() const { return revision_.load(std::memory_order_acquire); }
    Matched Selected() {
        const std::lock_guard lock(mutex_);
        return matched_;
    }
    template<size_t N>
    std::array<bool,N> AvailableVariants(Slot slot) {
        const std::lock_guard lock(mutex_);
        std::array<bool,N> available{};
        for (const auto& image : images_) {
            const auto& role=image->role;
            if (role.slot==slot && role.variant && role.variant<=N) available[role.variant-1]=true;
        }
        return available;
    }
    // A selected alternate shares its slot's upload budget and lifetime.
    std::shared_ptr<const Image> Variant(Slot slot, unsigned variant) {
        const std::lock_guard lock(mutex_);
        for (const auto& image : images_)
            if (image->role.slot==slot && image->role.variant==variant) return image;
        return {};
    }
    void Configure(const Bindings& bindings, bool search, bool clear = false, Identify identify = nullptr) {
        const std::lock_guard lock(mutex_);
        wanted_ = bindings;
        has_bindings_ = std::any_of(bindings.begin(), bindings.end(), [](const Binding& b) { return b.Valid(); });
        identify_ = identify;
        until_ = search ? GetTickCount64() + 60000 : 0;
        if (clear) { images_.clear(); bytes_ = 0; }
        Reselect();
        Refresh();
    }
    bool Active() const { return active_.load(std::memory_order_relaxed); }

    // ReShade copy_buffer_to_texture observer. Never suppress the original copy.
    bool Copy(api::command_list* cmd, api::resource src, uint64_t offset, uint32_t w, uint32_t h,
              api::resource dst, uint32_t sub, const api::subresource_box* box) {
        // A null box denotes a complete subresource in the ReShade API.
        if (!Active() || sub || (box && (box->left || box->top || box->front ||
            box->right != w || box->bottom != h || box->back != 1)) ||
            cmd->get_device()->get_api() != api::device_api::d3d12) return false;
        try {
            Observe(reinterpret_cast<ID3D12Resource*>(src.handle), offset,
                    reinterpret_cast<ID3D12Resource*>(dst.handle), w, h);
        } catch (const std::bad_alloc&) {
            Configure({}, false, true);
        }
        return false;
    }

    void Observe(ID3D12Resource* src, uint64_t offset, ID3D12Resource* dst, uint32_t w, uint32_t h) {
        if (!src || !dst || w < 4 || h < 4 || w > 4096 || h > 4096) return;
        const auto d = dst->GetDesc();
        if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Width != w || d.Height != h ||
            d.DepthOrArraySize != 1 || d.SampleDesc.Count != 1 ||
            (d.Flags & (D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL |
                        D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))) return;
        const auto type = api::format_to_default_typed(static_cast<api::format>(d.Format), 0);
        using enum api::format;
        if (type != r8g8b8a8_unorm && type != b8g8r8a8_unorm && type != bc1_unorm &&
            type != bc3_unorm && type != bc7_unorm) return;
        if (api::format_is_block_compressed(type) && (w % 4 || h % 4)) return;
        const uint32_t pitch = api::format_row_pitch(type, w);
        const uint32_t size = api::format_slice_pitch(type, pitch, h);
        if (!pitch || !size || size > budget) return;
        Identify identify;
        bool manual;
        {
            const std::lock_guard lock(mutex_);
            // Only a timed search can expire between cache changes.
            if (until_) Refresh();
            if (!Active() || bytes_ + size > budget) return;
            identify = identify_;
            manual = until_ || Missing(w, h);
        }
        Image candidate;
        candidate.width = w; candidate.height = h; candidate.format = type; candidate.pitch = pitch;
        char name[512];
        const auto label = identify ? ResourceLabel(dst, name) : std::string_view{};
        const auto match = identify ? identify(label, candidate) : Match{};
        // Only accept the base mip of a chain with an explicit asset match.
        if (d.MipLevels != 1 && match.priority <= 1) return;
        if (!manual && !match) return;
        const auto buffer = src->GetDesc();
        D3D12_HEAP_PROPERTIES heap{};
        if (buffer.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
            FAILED(src->GetHeapProperties(&heap, nullptr))) return;
        // Engines can place immutable uploads in CPU-visible custom or
        // GPU upload heaps. Limit those reads to explicitly matched assets.
        if (heap.Type != D3D12_HEAP_TYPE_UPLOAD) {
            const bool mapped = heap.Type == D3D12_HEAP_TYPE_CUSTOM &&
                (heap.CPUPageProperty == D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE ||
                 heap.CPUPageProperty == D3D12_CPU_PAGE_PROPERTY_WRITE_BACK);
            if (match.priority <= 1 || (!mapped && heap.Type != D3D12_HEAP_TYPE_GPU_UPLOAD)) return;
        }
        // ReShade provides the placed footprint dimensions. Use the standard
        // D3D12 row alignment, exclude padding and check the final byte.
        constexpr auto mask = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u;
        const auto stride = (pitch + mask) & ~mask;
        const auto length = (size / pitch - 1) * stride + pitch;
        if (offset > buffer.Width || length > buffer.Width - offset) return;
        auto image = std::make_shared<Image>(std::move(candidate));
        image->pixels.resize(size);
        D3D12_RANGE read{offset, offset + length}, written{};
        void* data = nullptr;
        if (FAILED(src->Map(0, &read, &data))) return;
        for (size_t y = 0; y < size / pitch; ++y)
            std::memcpy(image->pixels.data() + y * pitch, static_cast<uint8_t*>(data) + offset + y * stride, pitch);
        src->Unmap(0, &written);
        Remember(std::move(image), identify, label);
    }

    void Remember(std::shared_ptr<Image> image, Identify identify = nullptr, std::string_view label = {}) {
        image->id = image->Fingerprint();
        if (identify) image->role = identify(label, *image);
        const auto id = image->id;
        const std::lock_guard lock(mutex_);
        Refresh();
        if (!active_ || !id) return;
        if (!until_ && !(identify_ && image->role) && std::none_of(wanted_.begin(), wanted_.end(), [&](const Binding& b) {
            return b.id == id && b.width == int(image->width) && b.height == int(image->height);
        })) return;
        for (auto& previous : images_) {
            if (previous->id != id) continue;
            // A second upload may have a label that was missing at first.
            if (image->role.priority > previous->role.priority) {
                previous = std::move(image);
                Reselect();
            }
            return;
        }
        if (bytes_ + image->pixels.size() > budget || images_.size() >= 256) return;
        bytes_ += image->pixels.size();
        images_.push_back(std::move(image));
        Select(images_.back());
        revision_.fetch_add(1,std::memory_order_release);
        Refresh();
    }
};

// SRVs belong only to the runtime which displays them. Upload lazily on the
// overlay thread. Nothing on the copy callback calls back into the renderer.
struct __declspec(uuid("50a850d7-9e22-4bb3-9c7d-fef2d4f61ec4")) Views {
    struct Texture { api::resource resource{}; api::resource_view view{}; };
    std::unordered_map<uint64_t, Texture> textures;
    std::vector<Sprite> layers;
    std::array<Sprite,Count> sprites{};
    unsigned sprite_revision = 0;
    bool reset = false;
    ArtworkColors colors;
    ULONGLONG next_check = 0;
    int last_frame = -1;

    void Refresh(api::effect_runtime* runtime) {
        // Other docked pages may already have submitted these views.
        const int frame = ImGui::GetFrameCount();
        if (last_frame == frame) return;
        last_frame = frame;
        const auto now = GetTickCount64();
        if (!reset && now < next_check) return;
        next_check = now + 500;
        const auto output = ReadOverlayOutput(runtime);
        if (output != colors.Output()) {
            colors = ArtworkColors(output);
            reset = true;
        }
        if (reset) Clear(runtime);
    }

    ImTextureID Get(api::device* dev, const Image* image = nullptr) {
        auto [it, added] = textures.try_emplace(image ? image->id : 0);
        auto& texture = it->second;
        if (added) {
            GameIcon icon;
            if (!image && !icon.Read(GetModuleHandleW(nullptr))) return {};
            api::subresource_data data = image
                ? api::subresource_data{const_cast<uint8_t*>(image->pixels.data()), image->pitch,
                                         static_cast<uint32_t>(image->pixels.size())}
                : api::subresource_data{icon.bgra.data(), icon.size * 4, static_cast<uint32_t>(icon.bgra.size())};
            std::vector<uint16_t> encoded;
            const auto format = image && image->white_mask ? image->format :
                colors.Prepare(image ? image->format : api::format::b8g8r8a8_unorm, data, encoded);
            const api::resource_desc desc(image ? image->width : icon.size, image ? image->height : icon.size,
                1, 1, format, 1, api::memory_heap::gpu_only, api::resource_usage::shader_resource | api::resource_usage::copy_dest);
            if (dev->create_resource(desc, &data, api::resource_usage::shader_resource, &texture.resource))
                dev->create_resource_view(texture.resource, api::resource_usage::shader_resource,
                                          api::resource_view_desc(format), &texture.view);
        }
        return texture.view.handle;
    }
    void Clear(api::effect_runtime* runtime) {
        if (!textures.empty()) runtime->get_command_queue()->wait_idle();
        for (const auto& [id, texture] : textures) {
            if (texture.view.handle) runtime->get_device()->destroy_resource_view(texture.view);
            if (texture.resource.handle) runtime->get_device()->destroy_resource(texture.resource);
        }
        textures.clear();
        layers.clear();
        sprites = {};
        sprite_revision = 0;
        reset = false;
    }
};
} // namespace rats::ui::skin
