// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <dwrite_3.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#pragma comment(lib, "dwrite.lib")

namespace silverpalace::font_files {
namespace fs = std::filesystem;
using Catalog = std::map<std::string, std::string>;
inline constexpr char prefix[] = "Windows:";
inline constexpr const char* featured[] = {"Segoe UI", "Georgia"};

inline std::string Utf8(const fs::path& path) {
    const auto bytes = path.generic_u8string();
    return {bytes.begin(), bytes.end()};
}

inline bool Supported(const fs::path& path) {
    const auto ext = path.extension();
    return !_wcsicmp(ext.c_str(), L".ttf") || !_wcsicmp(ext.c_str(), L".otf");
}

// Windows registers system fonts by filename and per-user fonts by full path.
// Persist the display name so a copied INI cannot supply a path to the loader.
inline Catalog Installed() {
    Catalog fonts;
    wchar_t directory[MAX_PATH];
    const auto length = GetWindowsDirectoryW(directory, MAX_PATH);
    if (!length || length >= MAX_PATH) return fonts;
    const auto system = fs::path(directory) / L"Fonts";
    for (const auto hive : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(hive, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
                          0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) continue;
        const std::unique_ptr<std::remove_pointer_t<HKEY>, decltype(&RegCloseKey)> close(key, RegCloseKey);
        for (DWORD i = 0;; ++i) {
            wchar_t name[512], value[2048];
            DWORD chars = DWORD(std::size(name)), bytes = sizeof(value), type = 0;
            const auto result = RegEnumValueW(key, i, name, &chars, nullptr, &type,
                                              reinterpret_cast<BYTE*>(value), &bytes);
            if (result == ERROR_MORE_DATA) continue;
            if (result != ERROR_SUCCESS) break;
            if (type != REG_SZ || !chars || bytes < sizeof(wchar_t) || bytes % sizeof(wchar_t)
                || value[bytes / sizeof(wchar_t) - 1]) continue;
            fs::path path(value);
            if (!Supported(path)) continue; // The game's file loader selects one face per file.
            if (path == path.filename()) path = system / path;
            if (!path.is_absolute() || path.native().starts_with(L"\\\\")) continue;
            std::error_code error;
            if (!fs::is_regular_file(path, error)) continue;
            std::wstring label(name, chars);
            for (const std::wstring_view suffix : {L" (TrueType)", L" (OpenType)"})
                if (label.ends_with(suffix)) label.resize(label.size() - suffix.size());
            if (!label.empty()) fonts[Utf8(label)] = Utf8(path);
        }
    }
    return fonts;
}
inline Microsoft::WRL::ComPtr<IDWriteFontFace3> OpenFace(IDWriteFactory3* factory, fs::path file) {
    Microsoft::WRL::ComPtr<IDWriteFontFace3> face;
    Microsoft::WRL::ComPtr<IDWriteFontFaceReference> ref;
    if (Supported(file) && SUCCEEDED(factory->CreateFontFaceReference(file.make_preferred().c_str(), nullptr,
            0, DWRITE_FONT_SIMULATIONS_NONE, &ref))) ref->CreateFontFace(&face);
    return face;
}

struct FaceMetrics {
    uint64_t heights = 0;
    uint16_t baseline = 0; // Thousandths of an em below the center of the line.
};

// Ink bounds in 1/200 em, in the same order as the game samples in fonts.lua.
// Missing glyphs stay zero so a fallback face never gets another face's scale.
inline FaceMetrics MeasureFace(const std::string& path) {
    Microsoft::WRL::ComPtr<IDWriteFactory3> factory;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory3), &factory))) return {};
    const auto face = OpenFace(factory.Get(), std::u8string(path.begin(), path.end()));
    if (!face) return {};
    constexpr UINT32 sample[] = {'x','H','0',0x043d,0x5b57,0xd55c,0x0e01,0x3042};
    constexpr UINT32 count = std::size(sample);
    UINT16 ids[count]{};
    DWRITE_GLYPH_METRICS glyphs[count]{};
    DWRITE_FONT_METRICS font{};
    face->GetMetrics(&font);
    if (!font.designUnitsPerEm || FAILED(face->GetGlyphIndices(sample,count,ids)) ||
        FAILED(face->GetDesignGlyphMetrics(ids,count,glyphs))) return {};
    FaceMetrics metrics;
    const int center = ((font.ascent - font.descent)*500 + font.designUnitsPerEm/2)/font.designUnitsPerEm;
    if (center > 0 && center < 1000) metrics.baseline = uint16_t(center);
    for (UINT32 i = 0; i < count; ++i) {
        const auto& g = glyphs[i];
        const auto ink = int64_t(g.advanceHeight) - g.topSideBearing - g.bottomSideBearing;
        const auto height = (ink*200 + font.designUnitsPerEm/2) / font.designUnitsPerEm;
        if (ids[i] && ink > 0 && height <= 255) metrics.heights |= uint64_t(height) << (8*i);
    }
    return metrics;
}

// DirectWrite groups real faces by their OpenType weight/stretch/style
// family. Registry labels and filenames can differ even within one family.
class Weights {
    friend class LocalFaces;
    using Choices = std::map<int, std::string>;
    std::map<std::string, Choices> cache;

    static std::wstring Family(IDWriteFontFace3* face) {
        Microsoft::WRL::ComPtr<IDWriteLocalizedStrings> names;
        if (FAILED(face->GetFamilyNames(&names)) || !names->GetCount()) return {};
        UINT32 index = 0, length = 0;
        BOOL found = FALSE;
        if (FAILED(names->FindLocaleName(L"en-us", &index, &found)) || !found) index = 0;
        if (FAILED(names->GetStringLength(index, &length)) || !length || length > 1024) return {};
        std::wstring name(length, 0);
        if (FAILED(names->GetString(index, name.data(), length + 1))) return {};
        return name;
    }

    static std::string LocalPath(IDWriteFontSet* set, UINT32 index) {
        using Microsoft::WRL::ComPtr;
        ComPtr<IDWriteFontFaceReference> ref;
        ComPtr<IDWriteFontFile> font;
        ComPtr<IDWriteFontFileLoader> loader;
        ComPtr<IDWriteLocalFontFileLoader> local;
        const void* key = nullptr;
        UINT32 size = 0, length = 0;
        if (FAILED(set->GetFontFaceReference(index, &ref)) || ref->GetFontFaceIndex() != 0 ||
            FAILED(ref->GetFontFile(&font)) || FAILED(font->GetLoader(&loader)) || FAILED(loader.As(&local)) ||
            FAILED(font->GetReferenceKey(&key, &size)) || FAILED(local->GetFilePathLengthFromKey(key, size, &length))) return {};
        std::wstring path(length, 0);
        if (FAILED(local->GetFilePathFromKey(key, size, path.data(), length + 1))) return {};
        return Utf8(path);
    }

    static Choices Find(const std::string& path, const Catalog& installed, const std::string& folder,
                        const std::vector<std::string>& files) {
        using Microsoft::WRL::ComPtr;
        ComPtr<IDWriteFactory3> factory;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory3), &factory))) return {};
        const auto open = [&](const std::string& file) {
            return OpenFace(factory.Get(), std::u8string(file.begin(), file.end()));
        };
        const auto source = open(path);
        if (!source) return {};
        const auto family = Family(source.Get());
        if (family.empty()) return {};
        Choices result{{source->GetWeight(), path}};
        const auto consider = [&](const std::string& file) {
            if (file == path) return;
            const auto face = open(file);
            if (face && face->GetWeight() < source->GetWeight() && face->GetStyle() == source->GetStyle()
                    && face->GetStretch() == source->GetStretch() && Family(face.Get()) == family)
                result.try_emplace(face->GetWeight(), file);
        };
        for (const auto& file : files) consider(folder + "/" + file);
        if (installed.empty()) return result;
        // Use the system index to avoid loading every installed font.
        ComPtr<IDWriteFontSet> system, matches;
        const DWRITE_FONT_PROPERTY property{DWRITE_FONT_PROPERTY_ID_WEIGHT_STRETCH_STYLE_FAMILY_NAME, family.c_str(), nullptr};
        if (FAILED(factory->GetSystemFontSet(&system)) || FAILED(system->GetMatchingFonts(&property, 1, &matches)))
            return result;
        for (UINT32 i = 0; i < matches->GetFontCount(); ++i) {
            const auto candidate = LocalPath(matches.Get(), i);
            const auto found = std::find_if(installed.begin(), installed.end(), [&](const auto& item) {
                return !_stricmp(item.second.c_str(), candidate.c_str());
            });
            if (found != installed.end()) consider(found->second);
        }
        return result;
    }

public:
    void Clear() { cache.clear(); }
    std::string Lighter(const std::string& path, int reduction, const Catalog& installed,
                        const std::string& folder, const std::vector<std::string>& files) {
        if (reduction <= 0 || path.empty()) return path;
        const auto [it, inserted] = cache.try_emplace(path);
        if (inserted) it->second = Find(path, installed, folder, files);
        const auto& choices = it->second;
        if (choices.size() < 2) return path;
        const auto original = std::prev(choices.end());
        const int range = original->first - choices.begin()->first;
        const int target = original->first - range * std::min(reduction, 100) / 100;
        return std::min_element(choices.begin(), original, [target](const auto& a, const auto& b) {
            return std::abs(a.first - target) < std::abs(b.first - target);
        })->second;
    }
};
} // namespace silverpalace::font_files
