// SPDX-License-Identifier: MIT
#pragma once
#include "font_files.hpp"
#include "thin_glyphs.hpp"
#include <array>
#include <atomic>
#include <bit>
#include <numeric>

namespace silverpalace::font_files {
namespace sfnt {
using Bytes = std::vector<uint8_t>;
inline void Put16(Bytes& data, size_t i, uint16_t value) {
    data[i] = uint8_t(value >> 8);
    data[i+1] = uint8_t(value);
}
inline void Put32(Bytes& data, size_t i, uint32_t value) {
    Put16(data,i,uint16_t(value >> 16));
    Put16(data,i+2,uint16_t(value));
}
inline uint32_t Read32(const Bytes& data, size_t i) {
    return uint32_t(data[i]) << 24 | uint32_t(data[i+1]) << 16 | uint32_t(data[i+2]) << 8 | data[i+3];
}
inline uint32_t Checksum(const Bytes& data, size_t start) {
    uint32_t sum = 0;
    for (size_t i = start; i < data.size(); i += 4) sum += Read32(data,i);
    return sum;
}

// Emit a static TrueType face. Keep the source glyph indices, shaping,
// advances and line metrics. Bytecode for the old point indices is invalid.
inline Bytes Build(IDWriteFontFace3* face, int reduction) {
    if (!face || face->IsColorFont()) return {};
    std::map<std::string_view,Bytes> tables;
    for (const std::string_view tag : {"head","hhea","cmap","name","OS/2","post","GPOS","GSUB",
                                       "GDEF","kern","BASE","vhea","vmtx"}) {
        const void* src = nullptr;
        void* context = nullptr;
        BOOL exists = FALSE;
        UINT32 length = 0;
        if (FAILED(face->TryGetFontTable(DWRITE_MAKE_OPENTYPE_TAG(tag[0],tag[1],tag[2],tag[3]),
                                        &src,&length,&context,&exists))) return {};
        if (!exists) continue;
        const auto release = [face](void* p) { face->ReleaseFontTable(p); };
        const std::unique_ptr<void,decltype(release)> table(context,release);
        if (!src || length > 16u*1024*1024) return {};
        const auto* begin = static_cast<const uint8_t*>(src);
        tables[tag].assign(begin,begin+length);
    }
    auto& head = tables["head"];
    auto& hhea = tables["hhea"];
    auto& post = tables["post"];
    if (head.size() < 54 || hhea.size() < 36 || post.size() < 32 || tables["OS/2"].size() < 68 ||
            tables["cmap"].empty() || tables["name"].empty()) return {};
    ThinGlyphs glyphs;
    if (!ThinOutlines(face,reduction,&glyphs)) return {};
    const auto count = face->GetGlyphCount();
    std::vector<uint16_t> ids(count);
    std::iota(ids.begin(),ids.end(),uint16_t{0});
    std::vector<DWRITE_GLYPH_METRICS> metrics(count);
    if (FAILED(face->GetDesignGlyphMetrics(ids.data(),count,metrics.data())) ||
            glyphs.loca.size() != (size_t(count)+1)*4) return {};
    Put32(head,8,0);
    head[17] = uint8_t((head[17] & ~0x1c) | 2);
    Put16(head,50,1);
    Put16(head,52,0);
    post.resize(32);
    Put32(post,0,0x30000);
    auto& maxp = tables["maxp"];
    maxp.resize(32);
    Put32(maxp,0,0x10000);
    Put16(maxp,4,count);
    Put16(maxp,6,glyphs.max_points);
    Put16(maxp,8,glyphs.max_contours);
    Put16(maxp,14,1);
    Put16(hhea,34,count);
    auto& hmtx = tables["hmtx"];
    hmtx.resize(4*count);
    for (size_t i = 0; i < count; ++i) {
        const auto offset = Read32(glyphs.loca,4*i), next = Read32(glyphs.loca,4*i+4);
        if (offset > next || next > glyphs.glyf.size() || metrics[i].advanceWidth > UINT16_MAX) return {};
        Put16(hmtx,4*i,uint16_t(metrics[i].advanceWidth));
        if (offset == next) continue;
        if (next - offset < 10) return {};
        // DirectWrite returned every contour relative to the pen origin.
        hmtx[4*i+2] = glyphs.glyf[offset+2];
        hmtx[4*i+3] = glyphs.glyf[offset+3];
    }
    tables["loca"] = std::move(glyphs.loca);
    tables["glyf"] = std::move(glyphs.glyf);
    const auto n = uint16_t(tables.size());
    const auto range = uint16_t(16*std::bit_floor(n));
    Bytes data(12+16*n);
    Put32(data,0,0x10000);
    Put16(data,4,n);
    Put16(data,6,range);
    Put16(data,8,uint16_t(std::bit_width(n)-1));
    Put16(data,10,uint16_t(16*n-range));
    size_t entry = 12, adjustment = 0;
    for (const auto& [tag,bytes] : tables) {
        std::copy_n(tag.begin(),4,data.data()+entry);
        const auto offset = data.size();
        if (tag == "head") adjustment = offset+8;
        data.insert(data.end(),bytes.begin(),bytes.end());
        while (data.size()%4) data.push_back(0);
        Put32(data,entry+4,Checksum(data,offset));
        Put32(data,entry+8,uint32_t(offset));
        Put32(data,entry+12,uint32_t(bytes.size()));
        entry += 16;
    }
    Put32(data,adjustment,0xB1B0AFBAu-Checksum(data,0));
    return data;
}
} // namespace sfnt

// The game opens faces by filename. Never overwrite a font or publish a
// partially written file. A pending worker owns its file even after a reset.
class ThinFont {
    fs::path created;
    HMODULE module = nullptr;
    struct Job {
        std::shared_ptr<ThinFont> font;
        std::shared_ptr<const sfnt::Bytes> source;
    };

    void Prepare(IDWriteFactory3* factory, IDWriteFontFace3* face) {
        const auto bytes = sfnt::Build(face,reduction);
        if (bytes.empty()) return;
        GUID id{};
        wchar_t name[40];
        if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,name,40)) return;
        auto file = fs::temp_directory_path() / (std::wstring(L"SilverPalace-")+name+L".ttf");
        HANDLE handle = CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
        if (handle == INVALID_HANDLE_VALUE) return;
        created = std::move(file);
        DWORD written = 0;
        const auto ok = WriteFile(handle,bytes.data(),DWORD(bytes.size()),&written,nullptr);
        if (!CloseHandle(handle) || !ok || written != bytes.size()) return;
        const auto result = OpenFace(factory,created);
        if (result && result->GetGlyphCount() == face->GetGlyphCount()) output = Utf8(created);
    }
    void Prepare(const sfnt::Bytes* source) {
        using Microsoft::WRL::ComPtr;
        if (!source) {
            if (input.empty()) return;
            ComPtr<IDWriteFactory3> factory;
            if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory3),&factory))) return;
            const auto face = OpenFace(factory.Get(),std::u8string(input.begin(),input.end()));
            Prepare(factory.Get(),face.Get());
            return;
        }
        if (source->size() < 12 || source->size() > UINT32_MAX) return;
        ComPtr<IDWriteFactory5> factory;
        ComPtr<IDWriteInMemoryFontFileLoader> loader;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED,__uuidof(IDWriteFactory5),&factory)) ||
            FAILED(factory->CreateInMemoryFontFileLoader(&loader)) ||
            FAILED(factory->RegisterFontFileLoader(loader.Get()))) return;
        // The source face and file must be released before deregistration.
        struct Registration {
            IDWriteFactory* factory;
            IDWriteFontFileLoader* loader;
            ~Registration() { factory->UnregisterFontFileLoader(loader); }
        } registration{factory.Get(),loader.Get()};
        ComPtr<IDWriteFontFile> file;
        ComPtr<IDWriteFontFaceReference> ref;
        ComPtr<IDWriteFontFace3> face;
        if (FAILED(loader->CreateInMemoryFontFileReference(factory.Get(),source->data(),UINT32(source->size()),
                                                           nullptr,&file)) ||
            FAILED(factory->CreateFontFaceReference(file.Get(),0,DWRITE_FONT_SIMULATIONS_NONE,&ref)) ||
            FAILED(ref->CreateFontFace(&face))) return;
        Prepare(factory.Get(),face.Get());
    }
    static void CALLBACK Convert(PTP_CALLBACK_INSTANCE instance, void* data) {
        const std::unique_ptr<Job> job(static_cast<Job*>(data));
        auto& self = *job->font;
        FreeLibraryWhenCallbackReturns(instance,self.module);
        const HRESULT com = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        try { self.Prepare(job->source.get()); } catch (...) { /* Keep the original on failure. */ }
        if (SUCCEEDED(com)) CoUninitialize();
        self.ready.store(true,std::memory_order_release);
    }
    static std::shared_ptr<ThinFont> Submit(const std::string& path, std::shared_ptr<const sfnt::Bytes> source, int reduction) {
        auto font = std::make_shared<ThinFont>();
        font->input = path;
        font->reduction = reduction;
        auto job = std::make_unique<Job>(font,std::move(source));
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&Convert),
                               &font->module)) {
            if (TrySubmitThreadpoolCallback(Convert,job.get(),nullptr)) {
                job.release();
                return font;
            }
            FreeLibrary(font->module);
        }
        font->ready = true;
        return font;
    }
public:
    std::string input, output;
    int reduction = 0;
    std::atomic<bool> ready = false;
    ~ThinFont() { if (!created.empty()) DeleteFileW(created.c_str()); }

    static std::shared_ptr<ThinFont> Start(const std::string& path, int reduction) {
        return Submit(path,nullptr,reduction);
    }
    static std::shared_ptr<ThinFont> Start(std::shared_ptr<const sfnt::Bytes> bytes, int reduction) {
        return Submit({},std::move(bytes),reduction);
    }
};

// Keep the saved roles separate from the revision currently in the game.
// Only the latest enabled request may publish completed conversions.
template<size_t N>
struct FontRequest {
    using Jobs = std::array<std::shared_ptr<ThinFont>, N>;
    Jobs jobs{};
    int roles = 0;
    bool enabled = true;
    bool pending = false;

    bool Begin(int choice) {
        roles = choice;
        pending = false;
        if (!enabled) jobs = {};
        return enabled;
    }

    bool Ready() const {
        return enabled && pending && std::all_of(jobs.begin(), jobs.end(), [](const auto& job) {
            return !job || job->ready.load(std::memory_order_acquire);
        });
    }
};
} // namespace silverpalace::font_files
