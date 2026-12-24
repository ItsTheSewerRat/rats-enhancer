// SPDX-License-Identifier: MIT
#include <rats/skin_textures.hpp>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <cassert>
#include <cstdio>
#include <type_traits>

using namespace rats::ui::skin;
using Microsoft::WRL::ComPtr;

static void TestArtworkColors() {
    using api::color_space::srgb, api::color_space::scrgb, api::color_space::hdr10_pq, api::color_space::hdr10_hlg;
    using enum api::format;
    auto output = OverlayOutput::Resolve(hdr10_pq, 0, 203);
    assert(output.space == hdr10_pq && output.nits == 203);
    assert(OverlayOutput::Resolve(srgb, uint32_t(hdr10_pq), 203) == output);
    assert(OverlayOutput::Resolve(hdr10_pq, uint32_t(srgb), 203) == OverlayOutput{});
    assert(OverlayOutput::Resolve(scrgb, 0, 80) == OverlayOutput::Resolve(scrgb, 0, 203));
    assert(OverlayOutput::Resolve(hdr10_pq, 0, 400) != output);

    // Opaque white, transparent black, mid-gray and a translucent red in BGRA.
    std::array<uint8_t,16> pixels{255,255,255,255, 0,0,0,0, 128,128,128,128, 0,0,255,70};
    const auto original = pixels;
    std::vector<uint16_t> encoded;
    const api::subresource_data source{pixels.data(),8,16};
    auto data = source;
    ArtworkColors hdr(output);
    assert(hdr.Prepare(b8g8r8a8_unorm,data,encoded) == r16g16b16a16_unorm);
    assert(data.row_pitch == 16 && data.slice_pitch == 32 && data.data == encoded.data());
    for (unsigned i = 0; i < 4; ++i) {
        assert(encoded[i] == 65535 && encoded[i+4] == 0);
        assert(encoded[4*i+3] == pixels[4*i+3] * 257);
    }
    // Reference BT.2020 PQ codes divided by the PQ code of 203-nit white.
    assert(std::abs(encoded[8] - 48282) <= 1 && encoded[8] == encoded[9] && encoded[9] == encoded[10]);
    assert(std::abs(encoded[12] - 60102) <= 1 && std::abs(encoded[13] - 36907) <= 2 &&
           std::abs(encoded[14] - 24836) <= 5);
    assert(original == pixels);
    const auto bgra = encoded;
    std::swap(pixels[12], pixels[14]);
    data = source;
    assert(hdr.Prepare(r8g8b8a8_unorm,data,encoded) == r16g16b16a16_unorm && encoded == bgra);
    for (const auto& [profile, gray] : {std::pair{OverlayOutput::Resolve(hdr10_pq,0,400),49551},
                                      std::pair{OverlayOutput::Resolve(hdr10_hlg,0,203),34095}}) {
        data = source;
        assert(ArtworkColors(profile).Prepare(r8g8b8a8_unorm,data,encoded) == r16g16b16a16_unorm);
        assert(std::abs(encoded[8] - gray) <= 1);
    }
    data = source;
    encoded.clear();
    ArtworkColors linear(OverlayOutput::Resolve(scrgb,0,203));
    assert(linear.Prepare(b8g8r8a8_unorm,data,encoded) == b8g8r8a8_unorm_srgb);
    assert(linear.Prepare(r8g8b8a8_unorm,data,encoded) == r8g8b8a8_unorm_srgb);
    assert(ArtworkColors().Prepare(b8g8r8a8_unorm,data,encoded) == b8g8r8a8_unorm);
    assert(data.data == source.data && data.row_pitch == 8 && data.slice_pitch == 16 && encoded.empty());
}

int wmain(int argc, wchar_t** argv) {
    static_assert(!std::is_constructible_v<SpriteLayers, std::vector<Sprite>&&>);
    {
        std::vector<Sprite> sprites(1);
        Skin theme{};
        assert(theme.layers.empty() && !theme.Layer(0));
        theme.layers = sprites;
        sprites.front().texture = 42;
        assert(theme.Layer(0).texture == 42 && !theme.Layer(1));
    }
    TestArtworkColors();
    if (argc == 2) {
        const auto host = LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        assert(host);
        GameIcon icon;
        assert(icon.Read(host));
        assert(FreeLibrary(host));
        std::puts("Application icon decoded in memory.");
    }

    Uploads cache;
    assert(!cache.Active());
    cache.Configure({}, true);
    auto add = [&](uint8_t pixel) {
        auto image = std::make_shared<Image>();
        image->width = 32; image->height = 16;
        image->format = api::format::b8g8r8a8_unorm;
        image->pixels.resize(32 * 16 * 4, pixel);
        cache.Remember(image);
    };
    add(21); add(21); add(22);
    const auto found = cache.Snapshot();
    assert(found.images.size() == 2 && found.searching);
    Bindings choices{};
    auto& button = choices[Action];
    button = {found.images.front()->id, 32, 16, {4, 2, 28, 14}};
    const auto sprite = button.Region(101);
    assert(sprite && sprite.begin.x == 4.5f/32 && sprite.end.y == 13.5f/16);
    button.box[2] = 33;
    assert(!button.Valid() && !button.Region(101));
    button.box[2] = 28;
    choices[Tab] = button;
    choices[Tab].box = {0, 0, 5, 5};
    cache.Configure(choices, false, true);
    add(22);
    assert(cache.Active() && cache.Snapshot().images.empty());
    add(21);
    assert(!cache.Active() && cache.Snapshot().images.size() == 1);
    const auto selected = cache.Selected();
    assert(selected[Action] && selected[Action] == selected[Tab] && !selected[Track]);
    cache.Configure({}, false, true);
    assert(!cache.Active() && cache.Snapshot().images.empty() && !cache.Selected()[Action]);

    // A real upload buffer with a nonzero offset and 128 bytes of row padding.
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
        FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::puts("WARP unavailable. Skipped D3D12 upload check.");
        return 0;
    }
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = 512 + 256 * 16; desc.Height = desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> src, dst;
    assert(SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&src))));
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = 32; desc.Height = 16; desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    assert(SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&dst))));
    void* memory = nullptr;
    assert(SUCCEEDED(src->Map(0, nullptr, &memory)));
    for (size_t y = 0; y < 16; ++y)
        std::memset(static_cast<uint8_t*>(memory) + 512 + y * 256, 21, 128);
    cache.Configure(choices, false);
    cache.Observe(src.Get(), 1024, dst.Get(), 32, 16);
    cache.Observe(src.Get(), 512, dst.Get(), 32, 15);
    assert(cache.Snapshot().images.empty());
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(!cache.Active() && cache.Snapshot().images.at(0)->id == button.id);
    const auto classify = [](std::string_view label, const Image&) -> Match {
        if (label == "TestTrack") return {Track, 100};
        if (label == "Candidate") return {Track, 1};
        return {};
    };
    cache.Configure({}, false, true, classify);
    auto revision = cache.Revision();
    assert(SUCCEEDED(dst->SetName(L"Unrelated")));
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(cache.Snapshot().images.empty() && cache.Revision() == revision);
    assert(SUCCEEDED(dst->SetName(L"Candidate")));
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(cache.Selected()[Track] && cache.Selected()[Track]->role.priority == 1);
    assert(cache.Revision() != revision);
    revision = cache.Revision();
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(cache.Revision() == revision);
    static_cast<uint8_t*>(memory)[512] = 9;
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(!cache.Selected()[Track]); // Two different anonymous candidates.
    assert(cache.Revision() != revision);
    revision = cache.Revision();
    assert(SUCCEEDED(dst->SetName(L"TestTrack")));
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(cache.Selected()[Track] && cache.Selected()[Track]->role.priority == 100);
    assert(cache.Snapshot().images.size() == 2);
    assert(cache.Revision() != revision);
    revision = cache.Revision();
    desc.MipLevels = 3;
    assert(SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(dst.ReleaseAndGetAddressOf()))));
    cache.Configure({}, false, true, classify);
    assert(cache.Revision() != revision && !cache.Selected()[Track]);
    assert(SUCCEEDED(dst->SetName(L"Candidate")));
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(cache.Snapshot().images.empty());
    assert(SUCCEEDED(dst->SetName(L"TestTrack")));
    cache.Observe(src.Get(), 512, dst.Get(), 32, 16);
    assert(cache.Selected()[Track] && cache.Selected()[Track]->role.priority == 100);
    src->Unmap(0, nullptr);
    std::puts("D3D12 padded upload and atlas selection verified.");
}
