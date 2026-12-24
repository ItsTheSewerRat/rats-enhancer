// SPDX-License-Identifier: MIT
#pragma once
#include <rats/skin_textures.hpp>
#include <shlobj.h>
#include <filesystem>
#include <fstream>

namespace silverpalace::scenery {
namespace skin = rats::ui::skin;
namespace fs = std::filesystem;

// MainMenu is a composition, not a single texture. Fingerprints identify the
// unpadded BC3 uploads even in builds without debug names. No package access.
enum Layer : unsigned { Sky, LeftCloud, RightCloud, Moon, Birds, Dial, Rim, Mural, Pendant, LeftMist, RightMist,
                        City, Tower, Rooftops, Alley, Count };
struct Source {
    const char* name;
    uint32_t width, height;
    uint64_t id;
};
inline constexpr Source sources[]{
    {"img_menu_bgsky", 3360, 1920, 0xded643394abe0549ull},
    {"img_menu_cloud_L07", 1920, 968, 0xefaf270c72ef01e8ull},
    {"img_menu_cloud_R07", 1712, 1316, 0x5e2a497e551753f0ull},
    {"img_menu_smallplanet", 1144, 1136, 0xfa1b09b3b7bc755dull},
    {"img_menu_bg_bird_4_1", 656, 136, 0x96280285141a9a04ull},
    {"img_menu_circle_wenli", 624, 624, 0x20b4352d763aea5full},
    {"img_menu_circle_wai", 464, 464, 0xb7972f547d4dd3f6ull},
    {"img_menu_bg_12", 1892, 304, 0xbd2885b8c35cd24aull},
    {"img_menu_circle_zhuangshi", 304, 332, 0x09dbdae0dd7f5712ull},
    {"img_menu_cloud_L04", 1108, 268, 0x7bc1cdd6c92e3b7cull},
    {"img_menu_cloud_R01", 1056, 404, 0x653cd9d63a337c24ull},
    {"T_Loading_206001001001", 2560, 1440, 0x5fd4963a01543af6ull},
    {"T_Loading_100001002006", 2560, 1440, 0x88889fde95c48823ull},
    {"T_Loading_100001001001", 2560, 1440, 0xd779f775119438c5ull},
    {"T_Loading_213001001001", 2560, 1440, 0x3d7df69613869fc4ull},
};
inline constexpr const char* landscapes[]{"City at night","Tower","Rooftops","Alley"};
static_assert(std::size(sources) == Count && City + std::size(landscapes) == Count);

// Keep existing Appearance.Background IDs. Retired portraits (1-4) fall back to Moonlit Sky.
inline constexpr int first_landscape = 5;
inline constexpr int LandscapeIndex(int choice) {
    return choice >= first_landscape && choice < first_landscape+int(std::size(landscapes))
        ? choice-first_landscape : -1;
}

inline constexpr unsigned all = (1u << Count)-1;

inline std::string ObjectPath(unsigned i) {
    if (i >= Count) return {};
    std::string path = "/Game/UI/Common/Atlas/";
    path += i < City ? "Sprites/CommonSubModule/MainMenu/" : "Icon/Loading/";
    path += sources[i].name;
    path += '.';
    return path + sources[i].name;
}

inline skin::Match Identify(const skin::Image& image, unsigned loaded = 0) {
    if (image.format != reshade::api::format::bc3_unorm) return {};
    for (unsigned i = 0; i < Count; ++i) {
        const auto& src = sources[i];
        if (image.width != src.width || image.height != src.height) continue;
        if (image.pixels.empty() ? !(loaded & (1u << i)) : image.id == src.id)
            return {skin::Wallpaper,2,i+1};
    }
    return {};
}

using Pictures = std::array<std::shared_ptr<const skin::Image>,Count>;
struct Cache {
    fs::path directory;
    Pictures images{};
    ULONGLONG next_poll = 0;
    unsigned loaded = 0;
    unsigned revision = 0;

    static fs::path Path() {
        PWSTR folder = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&folder))) return {};
        const fs::path root(folder);
        CoTaskMemFree(folder);
        return root / L"RatsEnhancer" / L"SilverPalace" / L"Artwork";
    }

    // Only read known sizes and verify the complete texture before GPU upload.
    void Load() {
        if (directory.empty()) return;
        for (unsigned i = 0; i < Count; ++i) {
            const auto& src = sources[i];
            std::ifstream input(directory / (std::string(src.name)+".bc3"),std::ios::binary | std::ios::ate);
            const auto bytes = src.width*src.height;
            if (!input || input.tellg() != std::streamoff(bytes)) continue;
            auto im = std::make_shared<skin::Image>();
            im->format = reshade::api::format::bc3_unorm;
            im->width = src.width;
            im->height = src.height;
            im->pitch = src.width*4;
            im->pixels.resize(bytes);
            if (!input.seekg(0).read(reinterpret_cast<char*>(im->pixels.data()),bytes)) continue;
            im->id = im->Fingerprint();
            if (im->id == src.id) images[i] = std::move(im);
        }
    }

    struct Batch {
        HMODULE module = nullptr;
        fs::path directory;
        Pictures images{};
        void Write() const {
            std::error_code ec;
            fs::create_directories(directory,ec);
            if (ec) return;
            for (unsigned i = 0; i < Count; ++i) {
                if (!images[i] || images[i]->id != sources[i].id) continue;
                const auto file = directory / (std::string(sources[i].name)+".bc3");
                const auto temp = file.wstring()+L".tmp";
                const auto& data = images[i]->pixels;
                std::ofstream out(temp,std::ios::binary);
                out.write(reinterpret_cast<const char*>(data.data()),data.size());
                out.close();
                if (out) fs::rename(temp,file,ec);
                if (!out || ec) fs::remove(temp,ec);
            }
        }
        static void CALLBACK Save(PTP_CALLBACK_INSTANCE instance, void* context) {
            const std::unique_ptr<Batch> job(static_cast<Batch*>(context));
            FreeLibraryWhenCallbackReturns(instance,job->module);
            try { job->Write(); }
            catch (...) { /* Disk cache is optional. */ }
        }
    };

    // The overlay owns images after the poster worker publishes them. Each
    // write job holds only immutable copies of the newly observed references.
    void Collect(skin::Uploads& uploads) {
        const auto current = uploads.Revision();
        if (loaded == all || current == revision) return;
        const auto now = GetTickCount64();
        if (now < next_poll) return;
        next_poll = now+100;
        const auto live = uploads.AvailableVariants<Count>(skin::Wallpaper);
        std::unique_ptr<Batch> batch;
        for (unsigned i = 0; i < Count; ++i) {
            if (loaded & (1u << i)) continue;
            // A capture can arrive while the poster worker is still reading
            // the cache. Share that copy and avoid rewriting a valid file.
            const bool cached = images[i] != nullptr;
            if (live[i]) images[i] = uploads.Variant(skin::Wallpaper,i+1);
            if (!images[i]) continue;
            loaded |= 1u << i;
            if (cached || directory.empty()) continue;
            if (!batch) batch = std::make_unique<Batch>();
            batch->images[i] = images[i];
        }
        revision = current;
        if (!batch) return;
        batch->directory = directory;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&Batch::Save),
                                &batch->module)) return;
        if (TrySubmitThreadpoolCallback(Batch::Save,batch.get(),nullptr)) batch.release();
        else FreeLibrary(batch->module);
    }
};
} // namespace silverpalace::scenery
