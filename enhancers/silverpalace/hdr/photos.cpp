// SPDX-License-Identifier: MIT
#include "photos.hpp"
#include "photo_watch.hpp"
#include <windows.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <bit>
#include <thread>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

#define STBI_ONLY_ZLIB
#define STBI_SUPPORT_ZLIB
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace silverpalace::photos {
namespace {
using Microsoft::WRL::ComPtr;
using Bytes = std::vector<uint8_t>;

// Interpolate unquantized transfer curves, rounding only the final code.
// PQ needs finer spacing near black, so sample each float exponent separately.
uint16_t PQ(double nits) {
    constexpr unsigned shift = 14;
    constexpr unsigned low = 76u << 9, high = 127u << 9;
    static const auto lut = [] {
        std::array<double, high - low + 1> table{};
        for (unsigned i = low; i <= high; ++i) {
            const double p = std::pow(double(std::bit_cast<float>(i << shift)), 2610. / 16384.);
            table[i-low] = 65535 * std::pow((3424 + 2413 * 32 * p) / (4096 + 2392 * 32 * p), 2523. / 32.);
        }
        return table;
    }();
    const auto bits = std::bit_cast<unsigned>(float(std::clamp(nits / 10000., 0., 1.)));
    const unsigned slot = bits >> shift;
    if (slot < low) return 0;
    if (slot >= high) return 65535;
    const double t = (bits & ((1u << shift)-1)) / double(1u << shift);
    const auto i = slot-low;
    return static_cast<uint16_t>(lut[i] + t * (lut[i+1]-lut[i]) + .5);
}

uint8_t SRGB(double v) {
    static const auto lut = [] {
        std::array<double, 16385> table{};
        for (unsigned i = 0; i < table.size(); ++i) {
            const double x = i / 16384.;
            table[i] = 255 * (x <= .0031308 ? 12.92*x : 1.055*std::pow(x, 1./2.4)-.055);
        }
        return table;
    }();
    const double x = v * 16384.;
    const auto i = std::min(unsigned(x), 16383u);
    return static_cast<uint8_t>(lut[i] + (x-i) * (lut[i+1]-lut[i]) + .5);
}

// Bound CPU use to the photo worker and one helper, including at 4K.
template<class Work>
void ConvertPixels(size_t count, Work work) {
    if (count < 262144 || std::thread::hardware_concurrency() < 4) return work(0, count);
    std::jthread helper;
    try { helper = std::jthread(work, count/2, count); }
    catch (const std::system_error&) { return work(0, count); }
    work(0, count/2);
}

void ConvertHDR(Frame& frame) {
    frame.hdr.resize(frame.linear.size());
    ConvertPixels(frame.linear.size()/3, [&](size_t begin, size_t end) {
        for (size_t i = begin*3; i < end*3; i += 3) {
            const double r = frame.linear[i], g = frame.linear[i+1], b = frame.linear[i+2];
            frame.hdr[i] = PQ(80 * (.627403896*r + .329283038*g + .043313066*b));
            frame.hdr[i+1] = PQ(80 * (.069097289*r + .919540395*g + .011362316*b));
            frame.hdr[i+2] = PQ(80 * (.016391439*r + .088013308*g + .895595253*b));
        }
    });
    std::vector<float>().swap(frame.linear);
}

// UE's scRGB unit is 80 cd/m². Only the SDR adaptation uses RenoDX's paper
// white and highlight ceiling. The HDR copy retains the captured luminance.
struct Convert {
    double exposure, shoulder;
    explicit Convert(Nits nits) : exposure(80. / nits.white),
        shoulder(1. / .6 - 1. / (double(nits.peak) / nits.white - .4)) {}

    void Pixel(Frame& frame, size_t index, double r, double g, double b) const {
        // Preserve shadow and midtone ratios, roll off luminance above
        // 40% of paper white, then fit out-of-gamut colors toward neutral.
        const double l = std::max(0., (.2126*r + .7152*g + .0722*b) * exposure);
        const double d = std::max(0., l - .4);
        const double y = std::min(1., std::min(l, .4) + d / (1 + d * shoulder));
        const double scale = l > 0 ? y * exposure / l : 0;
        const double sat = std::min({1., (1-y) / std::max(1e-12, std::max({r,g,b}) * scale - y),
                                      y / std::max(1e-12, y - std::min({r,g,b}) * scale)});
        auto* out = frame.sdr.data() + index * 3;
        for (const double c : {b,g,r}) {
            const double v = std::clamp(y + sat * (c * scale - y), 0., 1.);
            *out++ = SRGB(v);
        }
    }
};

// Read one scanline block at a time. Reject other EXR layouts rather than
// assuming that arbitrary floating-point files are the game's HDR photos.
Result Decode(std::ifstream& file, Frame& frame, Nits nits) {
    const auto read = [&](auto& value) {
        return bool(file.read(reinterpret_cast<char*>(&value), sizeof(value)));
    };
    const auto name = [&]() {
        char text[64]{};
        file.getline(text, sizeof(text), '\0');
        return std::string(text);
    };
    uint32_t magic{}, version{};
    if (!read(magic) || magic != 20000630 || !read(version) || version != 2) return Result::unsupported;
    bool channels = false, primaries = false, zip = false;
    for (unsigned i = 0; ; ++i) {
        const auto key = name();
        if (!file || i > 128) return Result::unsupported;
        if (key.empty()) break;
        const auto type = name();
        uint32_t size{};
        if (!read(size) || size > 65536) return Result::unsupported;
        if (key == "channels" && type == "chlist" && size == 73) {
            for (char c : std::string_view("ABGR")) {
                std::array<uint32_t,4> info{};
                if (file.get() != c || file.get() != 0 || !read(info) ||
                    info[0] != 2 || info[2] != 1 || info[3] != 1) return Result::unsupported;
            }
            channels = file.get() == 0;
        } else if (key == "chromaticities" && type == "chromaticities" && size == 32) {
            std::array<float,8> rgb{};
            constexpr std::array expected{.64f,.33f,.30f,.60f,.15f,.06f,.3127f,.329f};
            primaries = read(rgb) && std::equal(rgb.begin(), rgb.end(), expected.begin(),
                [](float a, float b) { return std::abs(a-b) < .0001f; });
        } else if (key == "compression" && type == "compression" && size == 1) {
            zip = file.get() == 3;
        } else if (key == "dataWindow" && type == "box2i" && size == 16) {
            std::array<uint32_t,4> box{};
            if (!read(box) || box[0] || box[1] || box[2] >= 16384 || box[3] >= 16384) return Result::unsupported;
            frame.width = box[2]+1;
            frame.height = box[3]+1;
        } else file.seekg(size, std::ios::cur);
    }
    const size_t count = size_t(frame.width) * frame.height;
    if (!zip || !channels || !primaries || !count || count > 40'000'000) return Result::unsupported;
    std::vector<uint64_t> offsets((frame.height+15)/16);
    for (auto& offset : offsets) if (!read(offset) || offset > 1024ull*1024*1024) return Result::unsupported;
    frame.sdr.resize(count * 3);
    frame.linear.resize(count * 3);
    const Convert convert(nits);
    const unsigned stride = 4 * frame.width;
    std::vector<float> pixels(16 * stride);
    Bytes packed(pixels.size()*4), delta(packed.size());
    for (unsigned y = 0; y < frame.height; y += 16) {
        const unsigned rows = std::min(frame.height-y, 16u);
        const unsigned bytes = rows*stride*4;
        file.seekg(static_cast<std::streamoff>(offsets[y/16]));
        uint32_t start{}, length{};
        if (!read(start) || start != y || !read(length) || !length || length > bytes) return Result::unsupported;
        if (length == bytes) {
            if (!file.read(reinterpret_cast<char*>(pixels.data()), bytes)) return Result::unsupported;
        } else {
            if (!file.read(reinterpret_cast<char*>(packed.data()), length) ||
                stbi_zlib_decode_buffer(reinterpret_cast<char*>(delta.data()), int(bytes),
                    reinterpret_cast<const char*>(packed.data()), int(length)) != int(bytes)) return Result::unsupported;
            // Undo OpenEXR ZIP prediction and the even/odd byte shuffle.
            for (unsigned i = 1; i < bytes; ++i) delta[i] = uint8_t(delta[i-1] + delta[i] - 128);
            auto* p = reinterpret_cast<uint8_t*>(pixels.data());
            for (unsigned i = 0; i < bytes/2; ++i) {
                p[2*i] = delta[i];
                p[2*i+1] = delta[i+bytes/2];
            }
        }
        for (unsigned row = 0; row < rows; ++row) {
            const auto* blue = pixels.data() + row*stride + frame.width;
            for (unsigned x = 0; x < frame.width; ++x) {
                const float r = blue[2*frame.width+x], g = blue[frame.width+x], b = blue[x];
                if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) return Result::unsupported;
                auto* dst = frame.linear.data() + 3 * ((y+row)*frame.width+x);
                dst[0] = r;
                dst[1] = g;
                dst[2] = b;
            }
        }
    }
    // Present already verified HDR. A night scene may stay entirely below 80 nits.
    ConvertPixels(count, [&](size_t begin, size_t end) {
        for (size_t i = begin; i < end; ++i) {
            const auto* rgb = frame.linear.data() + 3*i;
            convert.Pixel(frame, i, rgb[0], rgb[1], rgb[2]);
        }
    });
    return Result::ready;
}

// WIC handles filtering and compression. Insert a single color declaration
// immediately after IHDR because WIC cannot write a cICP chunk itself.
bool WritePNG(IWICImagingFactory* factory, const std::filesystem::path& path, const Frame& frame, bool hdr) {
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> image;
    const auto format = hdr ? GUID_WICPixelFormat48bppRGB : GUID_WICPixelFormat24bppBGR;
    auto requested = format;
    const auto* data = hdr ? reinterpret_cast<const BYTE*>(frame.hdr.data()) : frame.sdr.data();
    const unsigned stride = frame.width * (hdr ? 6 : 3);
    STATSTG stat{};
    HGLOBAL buffer{};
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&image, nullptr)) || FAILED(image->Initialize(nullptr)) ||
        FAILED(image->SetSize(frame.width, frame.height)) ||
        FAILED(image->SetPixelFormat(&requested)) || requested != format ||
        FAILED(image->WritePixels(frame.height, stride, stride * frame.height, const_cast<BYTE*>(data))) ||
        FAILED(image->Commit()) || FAILED(encoder->Commit()) ||
        FAILED(stream->Stat(&stat, STATFLAG_NONAME)) || stat.cbSize.QuadPart < 45 ||
        stat.cbSize.QuadPart > MAXDWORD || FAILED(GetHGlobalFromStream(stream.Get(), &buffer))) return false;

    constexpr uint8_t cicp[]{0,0,0,4,'c','I','C','P',9,16,0,1,0x4d,0x23,0x23,0xfe};
    constexpr uint8_t srgb[]{0,0,0,1,'s','R','G','B',0,0xae,0xce,0x1c,0xe9};
    const auto output = CreateFileW(path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) return false;
    const auto write = [&](const uint8_t* src, DWORD length) {
        DWORD written{};
        return WriteFile(output, src, length, &written, nullptr) && written == length;
    };
    const auto* png = static_cast<const uint8_t*>(GlobalLock(buffer));
    bool ok = png && write(png, 33) && (hdr ? write(cicp, sizeof(cicp)) : write(srgb, sizeof(srgb)));
    // WIC may split the image over many IDAT chunks. Write each contiguous
    // run in one operation, retaining the original bytes and chunk checks.
    DWORD start = 33;
    for (DWORD pos = start; ok && pos < stat.cbSize.LowPart;) {
        const auto remaining = stat.cbSize.LowPart - pos;
        if (remaining < 12) { ok = false; break; }
        uint32_t length{};
        std::memcpy(&length, png+pos, 4);
        length = _byteswap_ulong(length);
        if (length > remaining-12) { ok = false; break; }
        const std::string_view type(reinterpret_cast<const char*>(png+pos+4), 4);
        if (type == "sRGB" || type == "gAMA" || type == "iCCP" || type == "cHRM" || type == "cICP") {
            if (pos > start) ok = write(png+start, pos-start);
            start = pos+length+12;
        }
        pos += length+12;
    }
    if (ok && start < stat.cbSize.LowPart) ok = write(png+start, stat.cbSize.LowPart-start);
    if (png) GlobalUnlock(buffer);
    if (!ok) {
        FILE_DISPOSITION_INFO discard{TRUE};
        SetFileInformationByHandle(output, FileDispositionInfo, &discard, sizeof(discard));
    }
    CloseHandle(output);
    return ok;
}
namespace fs = std::filesystem;
struct File {
    HANDLE value;
    explicit File(const fs::path& path, DWORD access = GENERIC_READ)
        : value(CreateFileW(path.c_str(), access, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT, nullptr)) {}
    ~File() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    bool Identify(Frame::FileId* id, bool album = false) const {
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(value, &info) || info.nNumberOfLinks != 1 ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
        if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            // Cloud Files tags describe placeholders, not path redirections.
            // Never follow a symlink, hydrate an offline file or relax EXR deletion.
            FILE_ATTRIBUTE_TAG_INFO tag{};
            if (!album || !GetFileInformationByHandleEx(value, FileAttributeTagInfo, &tag, sizeof(tag)) ||
                !LocalCloudFile(tag.FileAttributes, tag.ReparseTag)) return false;
        }
        *id = {info.dwVolumeSerialNumber, (uint64_t(info.nFileIndexHigh) << 32) | info.nFileIndexLow,
               (uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow,
               (uint64_t(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime};
        return true;
    }

    bool RemoveIfUnchanged(const Frame::FileId& original, bool album = false) const {
        Frame::FileId latest{};
        if (!Identify(&latest, album) || latest != original) return false;
        FILE_DISPOSITION_INFO discard{TRUE};
        return SetFileInformationByHandle(value, FileDispositionInfo, &discard, sizeof(discard)) != FALSE;
    }
};

// Check the actual pixels. Two valid photos can have identical file sizes.
Result InspectAlbum(IWICImagingFactory* factory, const File& file, const Frame& frame) {
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> image;
    ComPtr<IWICFormatConverter> rgba;
    GUID format{};
    UINT width{}, height{};
    if (FAILED(factory->CreateDecoderFromFileHandle(reinterpret_cast<ULONG_PTR>(file.value), nullptr,
            WICDecodeMetadataCacheOnLoad, &decoder)) || FAILED(decoder->GetContainerFormat(&format)) ||
        format != GUID_ContainerFormatPng || FAILED(decoder->GetFrame(0, &image)) ||
        FAILED(image->GetSize(&width, &height))) return Result::busy;
    if (width != frame.width || height != frame.height) return Result::unsupported;
    if (FAILED(factory->CreateFormatConverter(&rgba)) ||
        FAILED(rgba->Initialize(image.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                nullptr, 0, WICBitmapPaletteTypeCustom))) return Result::failed;
    const UINT stride = width * 4;
    Bytes rows(stride * 32);
    for (UINT y = 0; y < height; y += 32) {
        const UINT n = std::min(height-y, 32u);
        WICRect rect{0, int(y), int(width), int(n)};
        if (FAILED(rgba->CopyPixels(&rect, stride, stride*n, rows.data()))) return Result::busy;
        for (size_t i = 0; i < stride*n; i += 4)
            if (rows[i] || rows[i+1] || rows[i+2]) return Result::kept_original;
    }
    return Result::ready;
}

Result SaveAlbum(const Frame& frame, const fs::path& native, int formats) {
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory)))) return Result::failed;
    Frame::FileId original{};
    Result check;
    {
        File file(native);
        if (file.value == INVALID_HANDLE_VALUE) return Result::busy;
        if (!file.Identify(&original, true)) return Result::unsupported;
        if (!original.size) return Result::busy;
        check = InspectAlbum(factory.Get(), file, frame);
        if (check != Result::ready && check != Result::kept_original) return check;
    }
    const auto base = native.parent_path() / native.stem();
    const fs::path hdr = base.wstring() + L"-HDR.png";
    const fs::path exr = base.wstring() + L".exr";
    const fs::path sdr = base.wstring() + (check == Result::ready ? L".png.tmp" : L"-SDR.png");
    if (((formats & EXR) && fs::exists(exr)) || ((formats & HDR) && fs::exists(hdr))) return Result::failed;
    if ((formats & SDR) && !WritePNG(factory.Get(), sdr, frame, false)) return Result::failed;
    // The .tmp is exclusively created above. Never overwrite another album
    // entry or a photo which changed while WIC was encoding our SDR image.
    if ((formats & SDR) && check == Result::ready) {
        Frame::FileId latest{};
        const bool same = File(native).Identify(&latest, true) && latest == original;
        if (!same ||
            !ReplaceFileW(native.c_str(), sdr.c_str(), nullptr, 0, nullptr, nullptr)) {
            DeleteFileW(sdr.c_str());
            return Result::failed;
        }
    }
    if ((formats & HDR) && !WritePNG(factory.Get(), hdr, frame, true)) return Result::failed;
    if (formats & EXR) {
        Frame::FileId source{};
        if (!File(frame.source).Identify(&source) || source != frame.original) return Result::exr_not_moved;
        if (!MoveFileExW(frame.source.c_str(), exr.c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH))
            return Result::exr_not_moved;
    }
    // Only remove the game's verified blank placeholder. Keep a real photo even
    // when SDR export is off. Leave the source available if cleanup fails.
    if (!(formats & SDR) && check == Result::ready &&
        !File(native, GENERIC_READ | DELETE).RemoveIfUnchanged(original, true)) return Result::cleanup_failed;
    if (!(formats & EXR) && !DiscardTemporary(frame)) return Result::cleanup_failed;
    return check == Result::ready ? Result::saved : check;
}
}

std::filesystem::path AlbumFolder() {
    PWSTR pictures{};
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_DONT_VERIFY, nullptr, &pictures))) return {};
    const std::filesystem::path folder(pictures);
    CoTaskMemFree(pictures);
    return folder / L"Silver Palace" / L"Photo";
}

Result Prepare(const std::filesystem::path& source, Nits nits, Frame* frame, Preview* preview) {
    if (!nits.Valid() || _wcsicmp(source.extension().c_str(), L".exr")) return Result::unsupported;
    File lock(source);
    if (lock.value == INVALID_HANDLE_VALUE) return Result::busy;
    if (!lock.Identify(&frame->original)) return Result::unsupported;
    if (!frame->original.size) return Result::busy;
    std::ifstream input(source, std::ios::binary, _SH_DENYWR);
    if (!input) return Result::busy;
    const Result decoded = Decode(input, *frame, nits);
    if (decoded != Result::ready) return decoded;
    frame->source = source;
    preview->width = static_cast<int32_t>(frame->width);
    preview->height = static_cast<int32_t>(frame->height);
    preview->pixels.resize(size_t(frame->width) * frame->height);
    const auto* src = frame->sdr.data();
    for (auto& pixel : preview->pixels) {
        pixel = {src[0],src[1],src[2],255};
        src += 3;
    }
    return Result::ready;
}

static Result Save(const Frame& frame, const std::filesystem::path& native, int formats) {
    if (frame.source.empty() || !Watch::AlbumName(native.filename().wstring())) return Result::unsupported;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return Result::failed;
    const auto result = SaveAlbum(frame, native, formats);
    CoUninitialize();
    return result;
}

bool DiscardTemporary(const Frame& frame) {
    return File(frame.source, GENERIC_READ | DELETE).RemoveIfUnchanged(frame.original);
}

Result CapturePhoto(const fs::path& source, Nits nits, PreviewRequest& request, const fs::path& album) {
    Frame frame;
    Preview preview;
    for (unsigned attempt = 0; ; ++attempt) {
        if (!request.Active(GetTickCount64())) return Result::cancelled;
        const auto result = Prepare(source, nits, &frame, &preview);
        if (result == Result::ready) break;
        if (result != Result::busy || attempt == 99) return result;
        Sleep(100);
    }

    // Arm before the preview can be shown, including the first save on a new
    // installation. File creation and the game's save result can arrive in
    // either order. Never scan old album entries or match by newest file.
    Watch watch;
    const bool watching = !album.empty() && watch.StartAlbum(album);
    request.Publish(std::move(preview));
    fs::path native;
    while (request.Active(GetTickCount64())) {
        if (request.AwaitingSave()) {
            if (!watching || !watch.Active()) return Result::album_unavailable;
            watch.Poll([&](const fs::path& file) {
                if (!native.empty() && native != file) request.Cancel();
                native = file;
            });
            if (!native.empty()) {
                watch.Close();
                request.AlbumCreated();
            }
        }
        Sleep(50);
    }
    if (request.Discarded()) DiscardTemporary(frame);
    if (!request.Confirmed() || native.empty()) return Result::cancelled;
    const int formats = request.Formats();
    if (formats & HDR) ConvertHDR(frame);
    // The encoder can still hold the file briefly after the save callback.
    for (unsigned attempt = 0; ; ++attempt) {
        const auto result = Save(frame, native, formats);
        if (result != Result::busy || attempt == 49) return result;
        Sleep(100);
    }
}
}
