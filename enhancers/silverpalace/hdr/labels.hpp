// SPDX-License-Identifier: MIT
#pragma once
#include "hud_target.hpp"
#include <d3d12.h>
#include <wrl/client.h>
#include <array>
#include <shared_mutex>

namespace silverpalace::hdr {
using namespace reshade::api;
inline std::atomic_bool add_widgets = false, drain = false;
// A list that started before the toggle has incomplete binding history.
// Finish any pending HUD copy on disable and resume on a fresh command list.
inline std::atomic_uint64_t generation{0};
void Enable(bool enabled) {
    if (enabled && !add_widgets && !drain) ++generation;
    add_widgets = enabled;
}
bool Tracking() { return add_widgets || drain; }
inline std::atomic<const char*> stage = "Waiting for HDR10 UI composite";
enum class Draw { other, world, composite };
struct Shader {
    Draw role;
    uint32_t bytes;
    unsigned char digest[16];
};
constexpr Shader known[] = {
    {Draw::composite,
     /* CA90A388 */ 4116,
     {0x9f, 0x14, 0x03, 0x98, 0x9b, 0x24, 0xe7, 0x87, 0x41, 0xe3, 0x68, 0x96, 0x80, 0x2d, 0x40, 0xa4}},

    {Draw::composite,
     /* 6571C0C0 */ 9036,
     {0x92, 0xeb, 0xc5, 0xa3, 0xb9, 0x3a, 0x22, 0x40, 0x7a, 0xd5, 0xd5, 0x25, 0xaa, 0xb8, 0x3b, 0x1a}},

    {Draw::world,
     /* 4DA11642 */ 4968,
     {0x4b, 0x38, 0x0e, 0x17, 0xb9, 0x46, 0x95, 0xf4, 0x76, 0xec, 0x83, 0xd1, 0xc9, 0x69, 0x1b, 0xbb}},
};
const Shader* Identify(const void* code, size_t length) {
    if (!code || length < 32 || std::memcmp(code, "DXBC", 4))
        return nullptr;
    for (const auto& entry : known)
        if (length == entry.bytes && !std::memcmp(entry.digest, static_cast<const unsigned char*>(code) + 4, 16))
            return &entry;
    return nullptr;
}

struct Slot {
    uint32_t root = UINT32_MAX, offset = 0;
};
using Layout = std::array<Slot, 2>;
struct Entry {
    uint64_t heap;
    uint32_t index;
    bool operator==(const Entry&) const = default;
};
struct Hash {
    size_t operator()(Entry e) const { return static_cast<size_t>(e.heap ^ (e.index * 0x9E3779B9ull)); }
};

struct Pipeline {
    Draw role = Draw::other;
    std::array<pipeline, 2> clones{};
    const char* error = nullptr;
};

constexpr std::array layer_formats{format::b8g8r8a8_unorm, format::r16g16b16a16_float};

struct Layer {
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap;
    D3D12_CPU_DESCRIPTOR_HANDLE view{};
    Surface verified{};
    bool Ensure(ID3D12Device* dev, const Surface& ui) {
        if (texture && ui.SameResource(verified) && ui.SameSize(verified) && ui.fmt == verified.fmt) return true;
        const auto fmt = static_cast<DXGI_FORMAT>(ui.fmt);
        const auto typeless = fmt == DXGI_FORMAT_R16G16B16A16_FLOAT ?
            DXGI_FORMAT_R16G16B16A16_TYPELESS : DXGI_FORMAT_B8G8R8A8_TYPELESS;
        const auto src = reinterpret_cast<ID3D12Resource*>(ui.handle)->GetDesc();
        if (src.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || src.MipLevels != 1 ||
            src.DepthOrArraySize != 1 || src.SampleDesc.Count != 1 || src.Width != ui.w || src.Height != ui.h ||
            (src.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) == 0 ||
            (src.Format != fmt && src.Format != typeless)) return false;
        if (texture) {
            if (!verified.SameSize(ui) || verified.fmt != ui.fmt) return false;
            verified = ui;
            return true;
        }
        const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        if (!heap && FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)))) return false;
        const D3D12_HEAP_PROPERTIES props{D3D12_HEAP_TYPE_DEFAULT, D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                          D3D12_MEMORY_POOL_UNKNOWN, 1, 1};
        const D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, ui.w, ui.h, 1, 1,
            fmt, {1, 0}, D3D12_TEXTURE_LAYOUT_UNKNOWN, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET};
        const D3D12_CLEAR_VALUE clear{fmt, {}};
        if (FAILED(dev->CreateCommittedResource(&props, D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_RENDER_TARGET, &clear, IID_PPV_ARGS(&texture)))) return false;
        view = heap->GetCPUDescriptorHandleForHeapStart();
        dev->CreateRenderTargetView(texture.Get(), nullptr, view);
        verified = ui;
        return true;
    }
    void Seed(ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv, const float* color) const {
        // Clear through the game's descriptor even if an addon redirects it
        // without publishing a mapping. Never leave last frame's Slate pixels.
        list->ClearRenderTargetView(rtv, color, 0, nullptr);
        auto* ui = reinterpret_cast<ID3D12Resource*>(verified.handle);
        D3D12_RESOURCE_BARRIER barriers[2]{};
        barriers[0].Transition = {texture.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                  D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE};
        barriers[1].Transition = {ui, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                  D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST};
        list->ResourceBarrier(2, barriers);
        list->CopyResource(ui, texture.Get());
        for (auto& b : barriers) std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        list->ResourceBarrier(2, barriers);
    }
};
// Reject unrelated draws before taking the device lock. Never clear a bit
// on PSO destruction: collisions are resolved by the exact pipeline map.
inline std::array<std::atomic<uint64_t>, 64> pipeline_mask{};
constexpr uint32_t PipelineHash(uint64_t handle) {
    return static_cast<uint32_t>((handle * 0x9E3779B97F4A7C15ull) >> 52);
}
bool MayTrack(uint64_t handle) {
    const auto hash = PipelineHash(handle);
    return (pipeline_mask[hash >> 6].load(std::memory_order_acquire) & (uint64_t{1} << (hash & 63))) != 0;
}
struct __declspec(uuid("bc2318bc-9948-471c-98d9-84d140c73d2b")) Device {
    std::shared_mutex mutex;
    std::unordered_map<uint64_t, Surface> textures, views;
    std::unordered_map<uint64_t, Layout> layouts;
    std::unordered_map<uint64_t, Pipeline> pipelines;
    std::unordered_map<Entry, Surface, Hash> descriptors;
    uint32_t seq = 0;
    Surface ui{};
    ULONGLONG last_composite = 0;
    Order order;
    Registry* registry = FindRegistry();
    std::array<Layer, 2> layers;
    size_t active = 0;
    uint32_t reported_format = 0;
    bool missed = false, target_unavailable = false;
    bool Current(const Surface& value) const {
        auto it = textures.find(value.handle);
        return it != textures.end() && it->second.serial == value.serial;
    }
};
struct __declspec(uuid("3b23e3cb-bcda-4021-8123-a7962c63ab41")) Command {
    uint64_t pipeline = 0, target = 0, depth = 0, layout = 0;
    std::array<descriptor_table, 64> tables{};
    uint64_t valid_tables = 0;
    uint64_t recording = generation.load();
    bool pass = false;
};
void Start(device* dev) {
    if (dev->get_api() == device_api::d3d12)
        dev->create_private_data<Device>();
}
void Stop(device* dev) {
    if (auto* d = dev->get_private_data<Device>()) {
        for (auto& [key, ps] : d->pipelines)
            for (auto clone : ps.clones)
                if (clone.handle) dev->destroy_pipeline(clone);
        dev->destroy_private_data<Device>();
    }
}
void Begin(command_list* cmd) {
    if (cmd->get_device()->get_private_data<Device>())
        cmd->create_private_data<Command>();
}
void End(command_list* cmd) {
    if (cmd->get_private_data<Command>())
        cmd->destroy_private_data<Command>();
}
void Reset(command_list* cmd) {
    if (!Tracking()) return;
    if (auto* c = cmd->get_private_data<Command>()) {
        c->recording = generation.load();
        c->pipeline = c->target = c->depth = c->layout = c->valid_tables = 0;
        c->pass = false;
    }
}
void AddResource(device* dev, const resource_desc& desc, const subresource_data*, resource_usage, resource r) {
    if (desc.type != resource_type::texture_2d || desc.texture.samples > 1 || desc.texture.depth_or_layers != 1)
        return;
    // Keep typeless resources too. The final interpretation comes from the view.
    const auto family = format_to_typeless(desc.texture.format);
    if (family != format::unknown && family != format::r32_g8_typeless && family != format::r10g10b10a2_typeless
        && family != format::b8g8r8a8_typeless) return;
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        d->textures[r.handle] = {r.handle, ++d->seq, desc.texture.width, desc.texture.height,
                                 static_cast<uint32_t>(desc.texture.format)};
    }
}
void RemoveResource(device* dev, resource r) {
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        d->textures.erase(r.handle);
    }
}
void AddView(device* dev, resource res, resource_usage, const resource_view_desc& desc, resource_view view) {
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        if (auto it = d->textures.find(res.handle); it != d->textures.end()) {
            auto s = it->second;
            if (desc.format != format::unknown)
                s.fmt = static_cast<uint32_t>(desc.format);
            if (s.UsedView()) {
                d->views[view.handle] = s;
                return;
            }
        }
        // A descriptor handle may be overwritten with an unrelated format.
        d->views.erase(view.handle);
    }
}
void DropView(device* dev, resource_view v) {
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        d->views.erase(v.handle);
    }
}
Layout Textures(uint32_t n, const pipeline_layout_param* params) {
    Layout slots{};
    for (uint32_t i = 0; i < n; ++i) {
        const auto inspect = [&](auto ranges) {
            for (uint32_t j = 0; j < ranges.count; ++j) {
                const auto& r = ranges.ranges[j];
                if (r.dx_register_space || r.type != descriptor_type::shader_resource_view ||
                    !(static_cast<uint32_t>(r.visibility) & static_cast<uint32_t>(shader_stage::pixel)))
                    continue;
                for (uint32_t k = 0; k < slots.size(); ++k)
                    if (r.dx_register_index <= k && k - r.dx_register_index < r.count)
                        slots[k] = {i, r.binding + k - r.dx_register_index};
            }
        };
        if (params[i].type == pipeline_layout_param_type::descriptor_table)
            inspect(params[i].descriptor_table);
        if (params[i].type == pipeline_layout_param_type::descriptor_table_with_static_samplers)
            inspect(params[i].descriptor_table_with_static_samplers);
    }
    return slots;
}
void AddLayout(device* dev, uint32_t n, const pipeline_layout_param* params, pipeline_layout layout) {
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        d->layouts[layout.handle] = Textures(n, params);
    }
}
void DropLayout(device* dev, pipeline_layout layout) {
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        d->layouts.erase(layout.handle);
    }
}

void AddPso(device* dev, pipeline_layout layout, uint32_t n, const pipeline_subobject* parts, pipeline pso) {
    auto* d = dev->get_private_data<Device>();
    static thread_local bool cloning = false;
    if (!d || cloning)
        return;
    const Shader* ps = nullptr;
    for (uint32_t i = 0; i < n; ++i)
        if (parts[i].type == pipeline_subobject_type::pixel_shader && parts[i].count == 1 && parts[i].data) {
            auto& desc = *static_cast<const shader_desc*>(parts[i].data);
            ps = Identify(desc.code, desc.code_size);
        }
    if (!ps)
        return;
    Pipeline tracked{ps->role};
    // Build the auxiliary pipelines once per game PSO. Keep the original vertex
    // transform, clip test and texture bindings on the same command list.
    if (ps->role != Draw::composite) {
        std::vector<pipeline_subobject> copy(parts, parts + n);
        format fmt = format::b8g8r8a8_unorm;
        blend_desc blend{};
        bool color = false, blending = false;
        for (auto& part : copy) {
            if (part.count != 1 || !part.data) continue;
            if (part.type == pipeline_subobject_type::render_target_formats) {
                part.data = &fmt;
                color = true;
            } else if (part.type == pipeline_subobject_type::blend_state) {
                blend = *static_cast<const blend_desc*>(part.data);
                blend.blend_enable[0] = true;
                blend.source_color_blend_factor[0] = blend.source_alpha_blend_factor[0] = blend_factor::one;
                blend.dest_color_blend_factor[0] = blend.dest_alpha_blend_factor[0] = blend_factor::one_minus_source_alpha;
                blend.color_blend_op[0] = blend.alpha_blend_op[0] = blend_op::add;
                blend.render_target_write_mask[0] = 15;
                part.data = &blend;
                blending = true;
            }
        }
        if (color && blending) {
            cloning = true;
            for (size_t j = 0; j < layer_formats.size(); ++j) {
                if (j && !d->registry) break;
                fmt = layer_formats[j];
                if (!dev->create_pipeline(layout, n, copy.data(), &tracked.clones[j]))
                    tracked.error = "D3D12 rejected the world widget pipeline";
            }
            cloning = false;
        } else {
            tracked.error = color ? "Missing HDR blend state" : "Missing HDR render target format";
        }
    }
    std::unique_lock lock(d->mutex);
    d->pipelines[pso.handle] = tracked;
    const auto hash = PipelineHash(pso.handle);
    pipeline_mask[hash >> 6].fetch_or(uint64_t{1} << (hash & 63), std::memory_order_release);
}
void DropPso(device* dev, pipeline pso) {
    if (!MayTrack(pso.handle)) return;
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        auto node = d->pipelines.extract(pso.handle);
        lock.unlock();
        if (node)
            for (auto clone : node.mapped().clones)
                if (clone.handle) dev->destroy_pipeline(clone);
    }
}
void Bind(command_list* cmd, pipeline_stage stages, pipeline pso) {
    if (!Tracking() || !(static_cast<uint32_t>(stages) & static_cast<uint32_t>(pipeline_stage::pixel_shader)))
        return;
    if (auto* c = cmd->get_private_data<Command>()) {
        c->pipeline = pso.handle;
    }
}

void Targets(command_list* cmd, uint32_t n, const resource_view* targets, resource_view depth) {
    if (!Tracking()) return;
    if (auto* c = cmd->get_private_data<Command>()) {
        c->target = n == 1 && targets ? targets[0].handle : 0;
        c->depth = depth.handle;
    }
}
void Pass(command_list* cmd, uint32_t, const render_pass_render_target_desc*, const render_pass_depth_stencil_desc*) {
    if (!Tracking()) return;
    if (auto* c = cmd->get_private_data<Command>()) {
        c->pass = true;
        c->target = 0;
    }
}
void EndPass(command_list* cmd) {
    if (!Tracking()) return;
    if (auto* c = cmd->get_private_data<Command>())
        c->pass = false;
}
Entry Locate(device* dev, descriptor_table table, uint32_t binding) {
    descriptor_heap heap{};
    uint32_t offset = 0;
    if (table.handle)
        dev->get_descriptor_heap_offset(table, binding, 0, &heap, &offset);
    return {heap.handle, offset};
}
bool Update(device* dev, uint32_t n, const descriptor_table_update* u) {
    auto* d = dev->get_private_data<Device>();
    if (!d)
        return false;
    // A sampler heap cannot contain an SRV. For other writes keep tracking
    // invalidations even when routing is off, so a hot toggle sees live data.
    constexpr uint32_t batch = 32;
    Entry destinations[batch];
    while (n) {
        const auto count = (std::min)(n, batch);
        bool any = false;
        for (uint32_t i = 0; i < count; ++i) {
            destinations[i] = u[i].type == descriptor_type::sampler || !u[i].count ? Entry{} : Locate(dev, u[i].table, u[i].binding);
            any |= destinations[i].heap != 0;
        }
        // Keep all ReShade calls outside the device lock.
        if (any) {
            std::unique_lock lock(d->mutex);
            for (uint32_t i = 0; i < count; ++i) {
                auto dest = destinations[i];
                if (!dest.heap) continue;
                const auto* views = u[i].type == descriptor_type::texture_shader_resource_view ?
                    static_cast<const resource_view*>(u[i].descriptors) : nullptr;
                for (uint32_t j = 0; j < u[i].count; ++j, ++dest.index) {
                    if (views) {
                        if (auto v = d->views.find(views[j].handle); v != d->views.end()) {
                            d->descriptors[dest] = v->second;
                            continue;
                        }
                    }
                    d->descriptors.erase(dest);
                }
            }
        }
        u += count;
        n -= count;
    }
    return false;
}
bool Copy(device* dev, uint32_t n, const descriptor_table_copy* entries) {
    auto* d = dev->get_private_data<Device>();
    if (!d)
        return false;
    constexpr uint32_t batch = 32;
    Entry sources[batch], destinations[batch];
    for (uint32_t count; n; n -= count, entries += count) {
        count = (std::min)(n, batch);
        bool any = false;
        for (uint32_t i = 0; i < count; ++i) {
            destinations[i] = entries[i].count ? Locate(dev, entries[i].dest_table, entries[i].dest_binding) : Entry{};
            if (!destinations[i].heap) continue;
            sources[i] = Locate(dev, entries[i].source_table, entries[i].source_binding);
            any = true;
        }
        if (!any) continue;
        std::unique_lock lock(d->mutex);
        // Copies cannot introduce a tracked SRV into an empty map.
        if (d->descriptors.empty()) continue;
        for (uint32_t i = 0; i < count; ++i) {
            auto dst = destinations[i];
            if (!dst.heap) continue;
            auto src = sources[i];
            for (uint32_t j = 0; j < entries[i].count; ++j, ++src.index, ++dst.index) {
                auto v = d->descriptors.find(src);
                if (v == d->descriptors.end())
                    d->descriptors.erase(dst);
                else {
                    const auto value = v->second;
                    d->descriptors[dst] = value;
                }
            }
        }
    }
    return false;
}

void Tables(command_list* cmd, shader_stage stages, pipeline_layout layout, uint32_t first, uint32_t n,
            const descriptor_table* tables) {
    if (!Tracking() || (stages & shader_stage::pixel) == 0) return;
    auto* c = cmd->get_private_data<Command>();
    if (!c) return;
    if (c->layout != layout.handle || !layout.handle)
        c->valid_tables = 0;
    c->layout = layout.handle;
    if (tables && n && first < c->tables.size()) {
        const auto count = (std::min)(size_t(n), c->tables.size() - first);
        std::copy_n(tables, count, c->tables.begin() + first);
        c->valid_tables |= (UINT64_MAX >> (64 - count)) << first;
    }
}
Inputs BoundInputs(const Device& d, const Command& c, Entry first, Entry second) {
    auto out = d.views.find(c.target);
    if (out == d.views.end() || !d.Current(out->second))
        return {};
    const auto source = [&](Entry key) {
        auto it = d.descriptors.find(key);
        return it != d.descriptors.end() && d.Current(it->second) ? it->second : Surface{};
    };
    return {out->second, source(first), source(second)};
}

Entry Resolve(device* dev, const Command& c, Slot slot) {
    if (slot.root >= c.tables.size() || !(c.valid_tables & (uint64_t{1} << slot.root))) return {};
    return Locate(dev, c.tables[slot.root], slot.offset);
}

bool Clear(command_list* cmd, resource_view view, const float* color, uint32_t count, const rect* rects) {
    if (!Tracking()) return false;
    auto* c = cmd->get_private_data<Command>();
    auto* d = cmd->get_device()->get_private_data<Device>();
    if (!c || !d || c->recording != generation.load()) return false;
    std::unique_lock lock(d->mutex);
    auto v = d->views.find(view.handle);
    if (v == d->views.end() || !d->ui.SameResource(v->second) || !d->Current(d->ui)) return false;
    auto* list = reinterpret_cast<ID3D12GraphicsCommandList*>(cmd->get_native());
    const bool full = !count || (count == 1 && rects && !rects->left && !rects->top &&
        rects->right == int(d->ui.w) && rects->bottom == int(d->ui.h));
    const bool copy = d->order.Clear(full && !c->pass && list->GetType() == D3D12_COMMAND_LIST_TYPE_DIRECT &&
            color && !color[0] && !color[1] && !color[2] && !color[3]);
    if (d->order.invalid || !d->order.world || GetTickCount64() - d->last_composite > 500) return false;

    // Learn the physical target on an untouched clear. Resolve it again at
    // every copy, since an RTV can change backing without changing handles.
    const auto target = HudTarget(d->registry, cmd->get_device(), view, d->ui);
    const size_t index = target.fmt == static_cast<uint32_t>(format::r16g16b16a16_float) ? 1 : 0;
    auto& layer = d->layers[index];
    d->target_unavailable = !target.handle || (copy && (index != d->active || !target.SameResource(layer.verified))) ||
        !layer.Ensure(reinterpret_cast<ID3D12Device*>(cmd->get_device()->get_native()), target);
    if (d->target_unavailable) {
        d->order.invalid = true;
        return false;
    }
    d->active = index;
    if (!copy) return false;

    layer.Seed(list, {view.handle}, color);
    d->order.pending = false;
    d->order.copied = true;
    drain = false;
    return true;
}
template <class Issue> bool Route(command_list* cmd, Issue issue) {
    if (!Tracking()) return false;
    auto* c = cmd->get_private_data<Command>();
    if (!c || c->pass || !c->pipeline || !c->target || !MayTrack(c->pipeline) || c->recording != generation.load())
        return false;
    auto* dev = cmd->get_device();
    auto* d = dev->get_private_data<Device>();
    if (!d)
        return false;
    Layout layout{};
    {
        std::shared_lock lock(d->mutex);
        if (!d->pipelines.contains(c->pipeline))
            return false;
        auto found = d->layouts.find(c->layout);
        if (found == d->layouts.end())
            return false;
        layout = found->second;
    }
    const auto first = Resolve(dev, *c, layout[0]), second = Resolve(dev, *c, layout[1]);
    std::unique_lock lock(d->mutex);
    auto p = d->pipelines.find(c->pipeline);
    if (p == d->pipelines.end())
        return false;
    const Inputs inputs = BoundInputs(*d, *c, first, second);
    if (!inputs.out.handle)
        return false;
    auto* list = reinterpret_cast<ID3D12GraphicsCommandList*>(cmd->get_native());
    auto& order = d->order;
    const auto now = GetTickCount64();
    if (p->second.role == Draw::composite) {
        if (!inputs.Composite()) return false;
        const bool same = d->ui.SameResource(inputs.t0) && now - d->last_composite <= 500;
        const bool copied = order.copied;
        const bool world = order.world, clear = order.cleared;
        d->ui = inputs.t0;
        d->last_composite = now;
        drain = false;
        if (!order.Composite(same)) {
            stage = !same ? "Learning HUD target" : !world ? "Waiting for world labels" :
                    !clear ? "No HUD clear detected" : d->target_unavailable ? "HUD target unavailable" :
                    "Incompatible HUD clear or draw order";
            if (world && same && !d->missed) {
                d->missed = true;
                reshade::log::message(reshade::log::level::info, !clear ?
                    "Silver Palace HDR: no UI clear between composites" : d->target_unavailable ?
                    "Silver Palace HDR: HUD target unavailable, keeping the game clear" :
                    "Silver Palace HDR: incompatible UI clear or draw order");
            }
        } else {
            stage = copied ? (d->active ? "World labels copied into FP16 HUD" : "World labels copied into HDR UI")
                           : "HUD clear order verified";
            if (copied && d->reported_format != d->layers[d->active].verified.fmt) {
                d->reported_format = d->layers[d->active].verified.fmt;
                reshade::log::message(reshade::log::level::info, d->active ?
                    "Silver Palace HDR: world labels copied before Slate (RenoDX FP16)" :
                    "Silver Palace HDR: world labels copied before Slate (BGRA8)");
            }
        }
        return false;
    }
    if (!add_widgets || !inputs.Label(d->ui) || !d->Current(d->ui) || now - d->last_composite > 500 ||
        list->GetType() != D3D12_COMMAND_LIST_TYPE_DIRECT || !order.World()) return false;
    const auto clone = p->second.clones[d->active];
    auto& layer = d->layers[d->active];
    if (!clone.handle || !layer.texture) {
        stage = p->second.error ? p->second.error : "World label pipeline unavailable";
        return false;
    }
    if (!order.pending) {
        constexpr float black[4]{};
        list->ClearRenderTargetView(layer.view, black, 0, nullptr);
        order.pending = true;
        drain = true;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE old{c->target}, depth{c->depth};
    list->OMSetRenderTargets(1, &layer.view, FALSE, c->depth ? &depth : nullptr);
    list->SetPipelineState(reinterpret_cast<ID3D12PipelineState*>(clone.handle));
    issue(list);
    list->SetPipelineState(reinterpret_cast<ID3D12PipelineState*>(c->pipeline));
    list->OMSetRenderTargets(1, &old, FALSE, c->depth ? &depth : nullptr);
    return true;
}
bool Vertices(command_list* cmd, uint32_t n, uint32_t instances, uint32_t start, uint32_t base) {
    return Route(cmd, [&](ID3D12GraphicsCommandList* list) { list->DrawInstanced(n, instances, start, base); });
}
bool Indexed(command_list* cmd, uint32_t n, uint32_t instances, uint32_t start, int32_t offset, uint32_t base) {
    return Route(cmd, [&](ID3D12GraphicsCommandList* list) { list->DrawIndexedInstanced(n, instances, start, offset, base); });
}

void Finish(effect_runtime* chain) {
    if (auto* d = chain->get_device()->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        if (!add_widgets || d->order.pending || GetTickCount64() - d->last_composite > 500) {
            stage = d->order.pending ? "HUD clear missed, routing paused" : "Waiting for HDR10 UI composite";
            d->order = {};
            d->ui = {};
            drain = false;
        }
    }
}
void Resize(effect_runtime* chain) {
    auto* dev = chain->get_device();
    if (auto* d = dev->get_private_data<Device>()) {
        std::unique_lock lock(d->mutex);
        d->ui = {};
        d->order = {};
        drain = false;
        d->reported_format = 0;
        d->missed = d->target_unavailable = false;
        if (!d->layers[0].texture && !d->layers[1].texture) return;
        auto old = std::move(d->layers);
        d->layers = {};
        lock.unlock();
        chain->get_command_queue()->wait_idle();
    }
}
// clang-format off
#define ROUTING_EVENTS(F) \
    F(init_device, Start) F(destroy_device, Stop) F(init_command_list, Begin) F(destroy_command_list, End) \
    F(reset_command_list, Reset) F(init_resource, AddResource) F(destroy_resource, RemoveResource) \
    F(init_resource_view, AddView) F(destroy_resource_view, DropView) F(init_pipeline_layout, AddLayout) \
    F(destroy_pipeline_layout, DropLayout) F(init_pipeline, AddPso) F(destroy_pipeline, DropPso) \
    F(bind_pipeline, Bind) F(bind_render_targets_and_depth_stencil, Targets) F(begin_render_pass, Pass) F(end_render_pass, EndPass) \
    F(update_descriptor_tables, Update) F(copy_descriptor_tables, Copy) F(bind_descriptor_tables, Tables) \
    F(draw, Vertices) F(draw_indexed, Indexed) F(clear_render_target_view, Clear) F(destroy_effect_runtime, Resize)
#define ACTIV(e, f) reshade::register_event<reshade::addon_event::e>(f);
#define DEACTIV(e, f) reshade::unregister_event<reshade::addon_event::e>(f);
void Register() {
    ROUTING_EVENTS(ACTIV)
}
void Unregister() {
    ROUTING_EVENTS(DEACTIV)
}
#undef ACTIV
#undef DEACTIV
#undef ROUTING_EVENTS
// clang-format on
} // namespace silverpalace::hdr
