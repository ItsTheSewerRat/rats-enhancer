// SPDX-License-Identifier: MIT
#include "../hdr/photos.hpp"
#include "../hdr/photo_watch.hpp"
#include <cassert>
#include <fstream>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>
#include <windows.h>

using namespace silverpalace::photos;
namespace fs = std::filesystem;

// Small ABGR fixture with an uncompressed final block, as allowed by ZIP.
static void Capture(const fs::path& path, float red) {
    std::ofstream out(path, std::ios::binary);
    const auto write = [&](const auto& value) { out.write(reinterpret_cast<const char*>(&value), sizeof(value)); };
    write(20000630u);
    write(2u);
    const auto header = [&](const char* key, const char* type, unsigned size) {
        out << key << '\0' << type << '\0';
        write(size);
    };
    header("channels","chlist",73);
    for (char c : std::string_view("ABGR")) {
        out << c << '\0';
        write(std::array{2u,0u,1u,1u});
    }
    out.put(0);
    header("chromaticities","chromaticities",32);
    write(std::array{.64f,.33f,.30f,.60f,.15f,.06f,.3127f,.329f});
    header("compression","compression",1);
    out.put(3);
    header("dataWindow","box2i",16);
    write(std::array{0u,0u,1u,0u});
    out.put(0);
    write(uint64_t(out.tellp()) + 8);
    write(0u);
    write(32u);
    write(std::array{1.f,1.f,1.f,.4f,1.f,.4f,red,.4f});
}

int main() {
    const Nits nits{160,800};
    {
        Preview output;
        PreviewRequest first(1), next(100), invalid(110), stale(200);
        assert(first.Active(1) && !first.Take(1,&output));
        first.Cancel();
        std::thread worker([&]{
            first.Publish({1,1,{{1,2,3,255}}});
            next.Publish({1,1,{{2,3,4,255}}});
            next.Publish({1,1,{{9,9,9,255}}});
            stale.Publish({1,1,{{3,4,5,255}}});
            invalid.Publish({2,1,{{4,5,6,255}}});
        });
        worker.join();
        assert(!first.Take(250,&output) && !invalid.Active(250));
        assert(next.Take(250,&output) && output.pixels.front().b == 2);
        assert(!next.Take(251,&output) && stale.Active(16000) && !stale.Take(31000,&output));
    }
    const Nits alternate{250,1200};
    int profile = 1;
    std::array<Nits,3> values{nits, Nits{0,800}, alternate};
    const auto read = [&](std::string_view section, std::string_view key, auto& value) {
        if (section == "renodx") {
            assert(key == "SelectedProfile");
            value = static_cast<std::remove_reference_t<decltype(value)>>(profile);
            return profile != -1;
        }
        assert(section.starts_with("renodx-preset") && section.back() >= '1' && section.back() <= '3');
        auto pair = values[section.back()-'1'];
        value = static_cast<std::remove_reference_t<decltype(value)>>(key == "ToneMapGameNits" ? pair.white : pair.peak);
        return value != 0;
    };
    assert(Settings(read).nits == nits && !Settings(read).fallback);
    profile = 3;
    assert(Settings(read).nits == alternate && !Settings(read).fallback);
    profile = 2;
    assert((Settings(read).nits == Nits{203,800} && Settings(read).fallback));
    profile = 4;
    assert(Settings(read).nits == nits && Settings(read).fallback);
    profile = -1;
    values = {};
    assert((Settings(read).nits == Nits{203,1000} && Settings(read).fallback));
    values[0] = {260,0};
    assert((Settings(read).nits == Nits{260,1000}));
    assert(LocalCloudFile(FILE_ATTRIBUTE_REPARSE_POINT, IO_REPARSE_TAG_CLOUD_4));
    assert(!LocalCloudFile(FILE_ATTRIBUTE_OFFLINE, IO_REPARSE_TAG_CLOUD));
    assert(!LocalCloudFile(0, IO_REPARSE_TAG_SYMLINK));
    assert(!LocalCloudFile(0, IO_REPARSE_TAG_MOUNT_POINT));
    const auto dir = fs::temp_directory_path() / (L"silverpalace-photo-" + std::to_wstring(GetCurrentProcessId()));
    assert(fs::create_directory(dir));
    const auto album = dir / "Screenshots" / "WindowsClient";
    Watch watch;
    assert(watch.Start(dir));
    assert(fs::create_directories(album));
    for (int i = 0; i < 3; ++i) {
        const auto shot = album / ("HighresScreenshot0000" + std::to_string(i) + ".exr");
        Capture(album / "HighresScreenshot00000.png", 4.f);
        Capture(dir / "HighresScreenshot01234.exr", 4.f);
        Capture(shot,4.f);
        unsigned seen = 0;
        for (int tries = 0; tries < 100 && !seen; ++tries) {
            Sleep(5);
            watch.Poll([&](const auto& file) { assert(file == shot); ++seen; });
        }
        assert(seen == 1);
        if (i == 0) assert(watch.Start(dir));
    }
    watch.Close();
    const auto pictures = dir / "Silver Palace" / "Photo";
    const auto blank = dir / "black.png";
    // A fully transparent RGBA PNG of the same size as the fixture.
    constexpr uint8_t placeholder[]{137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,1,8,6,0,0,0,244,34,127,138,0,0,0,11,73,68,65,84,120,156,99,96,128,2,0,0,9,0,1,251,82,184,169,0,0,0,0,73,69,78,68,174,66,96,130};
    std::ofstream(blank, std::ios::binary).write(reinterpret_cast<const char*>(placeholder), sizeof(placeholder));
    const auto bytes = [](const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };

    assert(Watch::AlbumName(L"Photo_20000101_120000.png"));
    assert(!Watch::AlbumName(L"Photo_20000101_120000-HDR.png"));
    assert(!Watch::AlbumName(L"Photo_1234_56789.png"));
    assert(!Watch::AlbumName(L"Photo_20000101_120000.png.tmp"));
    assert(!Watch::AlbumName(L"Photo_20000101_12000a.png"));

    const auto exr = dir / "HighresScreenshot00042.exr";
    Frame frame;
    Preview preview;
    Capture(exr,1.f);
    assert(Prepare(exr,nits,&frame,&preview) == Result::ready && !preview.pixels.empty() && frame.hdr.empty());
    assert(Prepare(dir / "photo.png",nits,&frame,&preview) == Result::unsupported);
    Capture(exr,4.f);
    assert(Prepare(exr,nits,&frame,&preview) == Result::ready);
    assert(preview.width == 2 && preview.height == 1 && preview.pixels.size() == 2);
    const Color first = preview.pixels.front(), second = preview.pixels.back();
    assert(first.a == 255 && first.r > first.g && first.g == first.b);
    assert(second.a == 255 && second.r == second.g && second.g == second.b && second.g == 124);
    assert(!fs::exists(dir / "HighresScreenshot00042-SDR.png"));
    fs::resize_file(exr, 12);
    assert(!DiscardTemporary(frame) && fs::exists(exr));
    assert(Prepare(exr,nits,&frame,&preview) == Result::unsupported);

    // The worker must wait for both the album file and the game's Save confirmation.
    std::string originalSdr, originalHdr;
    const auto wait = [](auto condition) {
        for (int tries=0; tries<1200; ++tries) {
            if (condition()) return true;
            Sleep(10);
        }
        return false;
    };
    for (unsigned i=0; i<7; ++i) {
        const auto stem = std::string("Photo_20000101_12000") + std::to_string(i);
        const auto native = pictures / (stem + ".png");
        const auto hdr = pictures / (stem + "-HDR.png");
        const auto moved = pictures / (stem + ".exr");
        const auto sdr = pictures / (stem + "-SDR.png");
        Capture(exr,4.f);
        const auto before = bytes(exr);
        const auto selected = i == 2 ? alternate : nits;
        PreviewRequest request(GetTickCount64());
        auto result = Result::failed;
        std::thread worker([&] { result = CapturePhoto(exr,selected,request,pictures); });
        assert(wait([&] { return request.Take(GetTickCount64(), &preview); }));
        assert(request.Delivered());
        assert(!fs::exists(native) && !fs::exists(hdr) && !fs::exists(moved) && !fs::exists(sdr));
        assert(fs::exists(exr) && !request.Confirm());
        if (i == 1) {
            assert(request.Discard());
            worker.join();
            assert(result == Result::cancelled && !fs::exists(exr) && !fs::exists(native) && !fs::exists(hdr));
            continue;
        }
        if (i == 3) {
            request.Cancel();
            worker.join();
            assert(result == Result::cancelled && fs::exists(exr));
            continue;
        }
        if (i == 4) assert(fs::copy_file(pictures / "Photo_20000101_120000.png",native));
        else assert(fs::copy_file(blank,native));
        assert(wait([&] { return request.HasCandidate(); }));
        assert(!fs::exists(hdr) && !fs::exists(moved));
        if (i == 5) {
            request.Cancel();
            worker.join();
            assert(result == Result::cancelled && bytes(native) == bytes(blank) && bytes(exr) == before);
            continue;
        }
        if (i == 6) std::ofstream(hdr) << "previous photo";
        assert(request.Confirm());
        request.Cancel(); // Tearing down the preview must not revoke a confirmed save.
        worker.join();
        if (i == 6) {
            assert(result == Result::failed && bytes(hdr) == "previous photo" && bytes(native) == bytes(blank));
            assert(bytes(exr) == before);
            continue;
        }
        assert(result == (i == 4 ? Result::kept_original : Result::saved));
        assert(!fs::exists(exr) && bytes(moved) == before && !fs::exists(native.wstring()+L".tmp"));
        const auto rgb = bytes(native), pq = bytes(hdr);
        assert(rgb.at(24) == 8 && rgb.substr(37,4) == "sRGB");
        assert(pq.at(24) == 16 && pq.substr(37,8) == std::string("cICP\x09\x10\0\x01", 8));
        if (!i) { originalSdr = rgb; originalHdr = pq; }
        if (i == 2) assert(rgb != originalSdr && pq == originalHdr);
        if (i == 4) assert(rgb == originalSdr && bytes(sdr) == originalSdr);
        else assert(!fs::exists(sdr));
    }
    // Every combination gets the same preview. Selection only affects Save.
    for (int i = 1; i <= 10; ++i) {
        const int formats = i <= All ? i : HDR;
        const auto stem = std::string("Photo_20000101_1201") + (i < 10 ? "0" : "") + std::to_string(i);
        const auto native = pictures / (stem + ".png");
        const auto hdr = pictures / (stem + "-HDR.png");
        const auto moved = pictures / (stem + ".exr");
        Capture(exr,4.f);
        const auto before = bytes(exr);
        PreviewRequest request(GetTickCount64());
        auto result = Result::failed;
        std::thread worker([&] { result = CapturePhoto(exr,nits,request,pictures); });
        Preview image;
        assert(wait([&] { return request.Take(GetTickCount64(), &image); }));
        assert(image.width == 2 && image.height == 1 && image.pixels[0].r == first.r && image.pixels[0].a == 255);
        assert(request.Delivered() && !fs::exists(native) && !fs::exists(hdr) && !fs::exists(moved));
        if (i == 9) assert(fs::copy_file(pictures / "Photo_20000101_120000.png",native));
        else assert(fs::copy_file(blank,native));
        assert(wait([&] { return request.HasCandidate(); }));
        assert(!request.Confirm(0) && !request.Confirm(8) && fs::exists(exr));
        if (i == 8) std::ofstream(hdr) << "previous photo";
        if (i == 10) std::ofstream(exr) << "replacement";
        assert(request.Confirm(formats));
        worker.join();
        if (i == 8) {
            assert(result == Result::failed && bytes(hdr) == "previous photo" && bytes(exr) == before);
            continue;
        }
        if (i == 10) {
            assert(result == Result::cleanup_failed && bytes(exr) == "replacement");
            continue;
        }
        assert(result == (i == 9 ? Result::kept_original : Result::saved));
        assert(!fs::exists(exr));
        assert(fs::exists(native) == (bool(formats & SDR) || i == 9));
        assert(fs::exists(hdr) == bool(formats & HDR));
        assert(fs::exists(moved) == bool(formats & EXR));
        if (formats & EXR) assert(bytes(moved) == before);
        if (formats & HDR) assert(bytes(hdr) == originalHdr);
        if ((formats & SDR) || i == 9) assert(bytes(native) == originalSdr);
    }
    fs::remove_all(dir);
}
