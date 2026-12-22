// SPDX-License-Identifier: MIT
#pragma once
#include "font_files.hpp"

namespace silverpalace::font_files {
// A bundled face can have a local counterpart under an unrelated filename.
// Only use a real match in the user's Fonts folder or the installed catalog.
class LocalFaces {
    std::map<std::string, std::string, std::less<>> cache;

    static std::string Lookup(std::wstring name, const Catalog& installed, const std::string& folder,
                              const std::vector<std::string>& files) {
        using Microsoft::WRL::ComPtr;
        ComPtr<IDWriteFactory3> factory;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory3), &factory))) return {};

        auto family = name;
        auto weight = DWRITE_FONT_WEIGHT_NORMAL;
        if (name.ends_with(L" Bold")) weight = DWRITE_FONT_WEIGHT_BOLD;
        if (name.ends_with(L" Medium")) weight = DWRITE_FONT_WEIGHT_MEDIUM;
        if (weight != DWRITE_FONT_WEIGHT_NORMAL || name.ends_with(L" Regular"))
            family.resize(family.rfind(L' '));
        auto compact = name;
        std::erase(compact, L' ');
        const auto regular = name + L" Regular";
        const DWRITE_FONT_PROPERTY queries[]{
            {DWRITE_FONT_PROPERTY_ID_FULL_NAME, name.c_str(), nullptr},
            {DWRITE_FONT_PROPERTY_ID_POSTSCRIPT_NAME, compact.c_str(), nullptr},
            {DWRITE_FONT_PROPERTY_ID_WEIGHT_STRETCH_STYLE_FAMILY_NAME, family.c_str(), nullptr},
            {DWRITE_FONT_PROPERTY_ID_TYPOGRAPHIC_FAMILY_NAME, family.c_str(), nullptr},
            {DWRITE_FONT_PROPERTY_ID_FULL_NAME, family == name ? regular.c_str() : nullptr, nullptr},
        };
        const auto match = [&](IDWriteFontSet* set, const Catalog& catalog) -> std::string {
            for (const auto& query : queries) {
                if (!query.propertyValue) continue;
                ComPtr<IDWriteFontSet> matches;
                if (FAILED(set->GetMatchingFonts(&query, 1, &matches))) continue;
                // Some localized names (TsukushiMincho-B-TT) already are
                // PostScript face IDs and do not imply a Regular weight.
                const bool exactId = query.propertyId == DWRITE_FONT_PROPERTY_ID_POSTSCRIPT_NAME && compact == name;
                for (UINT32 i = 0; i < matches->GetFontCount(); ++i) {
                    const auto candidate = Weights::LocalPath(matches.Get(), i);
                    const auto found = std::find_if(catalog.begin(), catalog.end(), [&](const auto& item) {
                        return !_stricmp(item.second.c_str(), candidate.c_str());
                    });
                    if (found == catalog.end()) continue;
                    const auto& path = found->second;
                    // Reopen the loader's actual face. A named variable instance
                    // or simulated style in the OS index is not a distinct file.
                    const auto face = OpenFace(factory.Get(), std::u8string(path.begin(), path.end()));
                    if (face && face->GetStyle() == DWRITE_FONT_STYLE_NORMAL && face->GetStretch() == DWRITE_FONT_STRETCH_NORMAL
                        && (exactId || face->GetWeight() == weight)) return path;
                }
            }
            return {};
        };

        ComPtr<IDWriteFontSetBuilder> builder;
        ComPtr<IDWriteFontSet> set;
        if (!folder.empty() && !files.empty() && SUCCEEDED(factory->CreateFontSetBuilder(&builder))) {
            Catalog loose;
            const auto directory = fs::path(std::u8string(folder.begin(), folder.end()));
            for (const auto& filename : files) {
                const auto file = fs::path(std::u8string(filename.begin(), filename.end()));
                if (!Supported(file) || file.has_parent_path()) continue;
                const auto face = OpenFace(factory.Get(), directory / file);
                ComPtr<IDWriteFontFaceReference> ref;
                if (face && SUCCEEDED(face->GetFontFaceReference(&ref)) && SUCCEEDED(builder->AddFontFaceReference(ref.Get())))
                    loose.emplace(filename, Utf8(directory / file));
            }
            if (!loose.empty() && SUCCEEDED(builder->CreateFontSet(&set))) {
                auto path = match(set.Get(), loose);
                if (!path.empty()) return path;
            }
        }
        if (installed.empty() || FAILED(factory->GetSystemFontSet(set.ReleaseAndGetAddressOf()))) return {};
        return match(set.Get(), installed);
    }

public:
    void Clear() { cache.clear(); }
    std::string Find(const char* typeface, const Catalog& installed, const std::string& folder,
                     const std::vector<std::string>& files) {
        if (!typeface || !*typeface) return {};
        const auto [it, inserted] = cache.try_emplace(typeface);
        if (inserted) it->second = Lookup(std::wstring(it->first.begin(), it->first.end()), installed, folder, files);
        return it->second;
    }
};
} // namespace silverpalace::font_files
