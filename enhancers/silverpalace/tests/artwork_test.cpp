// SPDX-License-Identifier: MIT
#include "../menu/artwork.hpp"
#include "../menu/launcher.hpp"
#include "../ui/font_files.hpp"
#include "../ui/local_typeface.hpp"
#include "../ui/thin_font.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <numeric>

// Compare raster coverage at the same size, including a counter and a
// straight stem. A renamed or unchanged face must not pass this check.
uint64_t Ink(IDWriteFactory* factory, IDWriteFontFace* face, UINT16 glyph) {
    const float advance = 0.f;
    const DWRITE_GLYPH_RUN run{face, 112.f, 1, &glyph, &advance, nullptr, FALSE, 0};
    Microsoft::WRL::ComPtr<IDWriteGlyphRunAnalysis> analysis;
    assert(SUCCEEDED(factory->CreateGlyphRunAnalysis(&run, 1.f, nullptr, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
        DWRITE_MEASURING_MODE_NATURAL, 0.f, 0.f, &analysis)));
    constexpr auto texture = DWRITE_TEXTURE_CLEARTYPE_3x1;
    RECT bounds{};
    assert(SUCCEEDED(analysis->GetAlphaTextureBounds(texture, &bounds)));
    const auto width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    assert(width > 0 && height > 0 && width <= 1024 && height <= 1024);
    std::vector<BYTE> pixels(3u * width * height);
    assert(SUCCEEDED(analysis->CreateAlphaTexture(texture, &bounds, pixels.data(), UINT32(pixels.size()))));
    return std::accumulate(pixels.begin(), pixels.end(), uint64_t{});
}

void WaitForFont(const std::shared_ptr<silverpalace::font_files::ThinFont>& job) {
    assert(job);
    for (int i = 0; i < 2000 && !job->ready.load(); ++i) Sleep(5);
    assert(job->ready.load());
}

void CheckThinFont(const std::string& path, const std::shared_ptr<const std::vector<uint8_t>>& bytes = {}) {
    using namespace silverpalace::font_files;
    uint64_t previous[2] = {UINT64_MAX,UINT64_MAX};
    for (const int reduction : {25, 50, 100}) {
        auto job = bytes ? ThinFont::Start(bytes, reduction) : ThinFont::Start(path, reduction);
        WaitForFont(job);
        assert(job->input == (bytes ? std::string{} : path));
        assert(!job->output.empty() && job->output != path);
        const fs::path generated(std::u8string(job->output.begin(), job->output.end()));
        assert(fs::is_regular_file(generated));
        Microsoft::WRL::ComPtr<IDWriteFactory3> factory;
        assert(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory3), &factory)));
        const auto original = OpenFace(factory.Get(), std::u8string(path.begin(), path.end()));
        auto thinner = OpenFace(factory.Get(), generated);
        assert(original && thinner && original->GetGlyphCount() == thinner->GetGlyphCount());
        DWRITE_FONT_METRICS a{}, b{};
        original->GetMetrics(&a);
        thinner->GetMetrics(&b);
        assert(a.designUnitsPerEm == b.designUnitsPerEm && a.ascent == b.ascent &&
               a.descent == b.descent && a.lineGap == b.lineGap);
        std::vector<UINT16> ids(original->GetGlyphCount());
        std::iota(ids.begin(), ids.end(), UINT16{});
        std::vector<INT32> before(ids.size()), after(ids.size());
        assert(SUCCEEDED(original->GetDesignGlyphAdvances(UINT32(ids.size()), ids.data(), before.data())));
        assert(SUCCEEDED(thinner->GetDesignGlyphAdvances(UINT32(ids.size()), ids.data(), after.data())));
        assert(before == after);
        size_t index = 0;
        for (UINT32 letter : {'H','O'}) {
            UINT16 id = 0, mapped = 0;
            assert(SUCCEEDED(original->GetGlyphIndices(&letter, 1, &id)) && id);
            assert(SUCCEEDED(thinner->GetGlyphIndices(&letter, 1, &mapped)) && mapped == id);
            const auto ink = Ink(factory.Get(), original.Get(), id);
            const auto reduced = Ink(factory.Get(), thinner.Get(), mapped);
            assert(reduced < ink && reduced > ink / 4 && reduced < previous[index]);
            previous[index++] = reduced;
            std::printf("Glyph %c retains %.1f%% coverage at -%d%% thickness\n", int(letter), 100. * double(reduced) / double(ink), reduction);
        }
        thinner.Reset();
        factory.Reset();
        job.reset();
        // The worker can release its final shared reference just after ready.
        for (int i = 0; i < 200 && fs::exists(generated); ++i) Sleep(5);
        assert(!fs::exists(generated));
    }
}

int wmain(int argc, wchar_t** argv) {
    {
        using namespace silverpalace::font_files;
        FontRequest<5> request;
        constexpr int roles = 0x60025;
        assert(request.Begin(roles));
        auto stale = request.jobs[0] = std::make_shared<ThinFont>();
        request.pending = true;
        assert(!request.Ready());
        request.enabled = false;
        assert(!request.Begin(request.roles));
        stale->ready = true;
        assert(!request.Ready() && !request.jobs[0] && request.roles == roles);
        request.enabled = true;
        assert(!request.Ready() && request.Begin(request.roles));
        request.jobs[0] = std::make_shared<ThinFont>();
        request.jobs[1] = std::make_shared<ThinFont>();
        request.pending = true;
        request.jobs[0]->ready = true;
        assert(!request.Ready());
        request.jobs[1]->ready = true;
        assert(request.Ready() && request.roles == roles);
        assert(request.Begin(0) && !request.Ready());
    }
    using namespace rats::ui::skin;
    using silverpalace::artwork::Identify;
    const auto installed = silverpalace::font_files::Installed();
    const auto missing = silverpalace::font_files::MeasureFace("missing-font.ttf");
    assert(!missing.heights && !missing.baseline);
    assert(!installed.empty());
    for (const auto& [name, path] : installed) {
        std::filesystem::path source(std::u8string(path.begin(), path.end()));
        assert(!name.empty() && silverpalace::font_files::Supported(source));
        assert(source.is_absolute());
    }
    for (const auto name : silverpalace::font_files::featured) {
        if (const auto face = installed.find(name); face != installed.end()) {
            const auto metrics = silverpalace::font_files::MeasureFace(face->second);
            assert(metrics.baseline > 100 && metrics.baseline < 600);
            const auto ink = metrics.heights;
            const auto x = ink & 255, cap = (ink >> 8) & 255, digit = (ink >> 16) & 255;
            assert(x > 60 && x < cap && cap < 200 && digit > 80 && digit < 200);
        }
        wchar_t windows[MAX_PATH];
        if (GetWindowsDirectoryW(windows, MAX_PATH) && std::filesystem::exists(std::filesystem::path(windows)
                / "Fonts" / (std::string_view(name) == "Georgia" ? "georgia.ttf" : "segoeui.ttf")))
            assert(installed.contains(name));
    }
    if (installed.contains("Segoe UI") && installed.contains("Segoe UI Light") && installed.contains("Segoe UI Semilight")) {
        silverpalace::font_files::Weights weights;
        const auto& regular = installed.at("Segoe UI");
        const auto& light = installed.at("Segoe UI Light");
        assert(weights.Lighter(regular, 0, installed, {}, {}) == regular);
        assert(weights.Lighter(regular, 1, installed, {}, {}) == installed.at("Segoe UI Semilight"));
        assert(weights.Lighter(regular, 100, installed, {}, {}) == light);
        assert(weights.Lighter(light, 100, installed, {}, {}) == light);
        if (installed.contains("Segoe UI Italic") && installed.contains("Segoe UI Light Italic"))
            assert(weights.Lighter(installed.at("Segoe UI Italic"), 100, installed, {}, {}) == installed.at("Segoe UI Light Italic"));

        weights.Clear();
        const std::filesystem::path source(std::u8string(light.begin(), light.end()));
        const auto folder = silverpalace::font_files::Utf8(source.parent_path());
        const auto file = silverpalace::font_files::Utf8(source.filename());
        assert(weights.Lighter(regular, 100, {}, folder, {file}) == light);
        weights.Clear();
        assert(weights.Lighter(regular, 100, {}, folder, {"missing.ttf"}) == regular);
        if (installed.contains("Georgia Bold")) {
            const auto& heavy = installed.at("Georgia Bold");
            const silverpalace::font_files::Catalog unrelated{{"Georgia Light", light}};
            assert(weights.Lighter(heavy, 100, unrelated, {}, {}) == heavy);
        }
    }
    silverpalace::font_files::LocalFaces local;
    const auto invalid = silverpalace::font_files::ThinFont::Start(std::make_shared<std::vector<uint8_t>>(64, 0xff), 50);
    WaitForFont(invalid);
    assert(invalid->output.empty());
    for (const auto name : {"Georgia", "Segoe UI", "Arial"}) {
        if (!installed.contains(name)) continue;
        const auto source = local.Find(name, installed, {}, {});
        assert(source == installed.at(name));
        CheckThinFont(source);
        Microsoft::WRL::ComPtr<IDWriteFactory5> memory_factory;
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory5), &memory_factory))) {
            std::ifstream input(std::filesystem::path(std::u8string(source.begin(), source.end())), std::ios::binary);
            assert(input);
            auto bytes = std::make_shared<std::vector<uint8_t>>(std::istreambuf_iterator<char>(input),
                                                                std::istreambuf_iterator<char>());
            assert(!bytes->empty());
            CheckThinFont(source, bytes);
        }
        break;
    }
    for (int i = 1; i < argc; ++i)
        CheckThinFont(silverpalace::font_files::Utf8(std::filesystem::absolute(argv[i])));
    Skin theme{};
    DisplayType type;
    type.Load(L"Segoe UI", L"Georgia");
    assert(!type.atlas.pixels.empty() && type.atlas.white_mask);
    for (size_t i = 0; i < type.atlas.pixels.size(); i += 4)
        assert(type.atlas.pixels[i] == 255 && type.atlas.pixels[i+1] == 255 && type.atlas.pixels[i+2] == 255);
    theme.letters = 19;
    theme.faces = type.faces;
    {
        Scope scoped(&theme);
        assert(Label("System & About",true,18.f).Fits(200));
        assert(Label("Camera##hidden",false,18.f).width == Label("Camera",false,18.f).width);
        assert(!Label("Camera",false,18.f).Fits(10));
        assert(!Label("Camera\xc3\xa9",true,18.f).Fits(200));
    }
    silverpalace::artwork::Illustrate(theme, 73);
    assert(theme.panorama && theme.wordmark && theme.trim && !theme.backdrop);
    for (const auto& item : {silverpalace::artwork::dial,silverpalace::artwork::star,silverpalace::artwork::glow}) {
        const auto ornament = silverpalace::artwork::Region(73,item.crop);
        assert(ornament && ornament.begin.y >= theme.panorama.end.y && ornament.end.y <= 1.f);
    }
    assert(theme.panorama.end.y < theme.wordmark.begin.y && theme.panorama.end.y < theme.trim.begin.y);
    assert(theme.panorama.texture == 73 && theme.wordmark.texture == 73 && theme.trim.texture == 73);
    assert(theme.caption_crop.x == 0);
    const auto panorama = theme.panorama;
    for (int i = 0; i < int(std::size(silverpalace::artwork::headers)); ++i) {
        silverpalace::artwork::Illustrate(theme, 73, i);
        for (const auto& item : silverpalace::artwork::headers) {
            const auto named = theme.atlas_region(73,item.id);
            assert(named && named.texture == 73);
            const bool same = named.begin.x == theme.panorama.begin.x && named.begin.y == theme.panorama.begin.y &&
                              named.end.x == theme.panorama.end.x && named.end.y == theme.panorama.end.y;
            assert(same == (&item == &silverpalace::artwork::headers[i]));
        }
        assert(!theme.atlas_region(73,"missing"));
        assert(theme.framed && theme.panorama && theme.panorama.end.y <= 1.f);
        assert(theme.panorama.end.y < theme.trim.begin.y || i == silverpalace::artwork::default_header);
        assert(theme.caption_crop.x == 0);
    }
    assert(!theme.sprites[Wallpaper]);
    int portraits = 0;
    for (const auto& item : silverpalace::artwork::headers) {
        const auto banner = theme.atlas_region(73,item.id);
        for (float aspect : {1.5f,2.4f,4.6f,5.5f,7.f,10.f}) {
            const auto view = silverpalace::artwork::FrameHeader(banner,aspect);
            assert(view && view.texture == banner.texture);
            assert(view.begin.y >= banner.begin.y && view.end.y <= banner.end.y);
            if (std::string_view(item.id)=="tinsley") {
                assert(view.end.x==banner.end.x);
                continue;
            }
            if (!item.portrait.x) {
                assert(view.begin.x >= banner.begin.x && view.end.x <= banner.end.x);
                continue;
            }
            const float center = (item.portrait.x+silverpalace::artwork::Portrait::width*.5f)
                               / silverpalace::artwork::poster_width;
            const float position = (center-view.begin.x)/(view.end.x-view.begin.x);
            if (std::string_view(item.id)=="tinsley_focus") {
                assert(position>.56f && position<.94f);
                assert(view.begin.y==banner.begin.y && view.end.y==banner.end.y);
            } else assert(position>.56f && position<.59f);
            assert(view.begin.x >= 0 && view.end.x <= 1.f && view.end.y < theme.wordmark.begin.y);
            if (aspect >= 5.5f) assert(view.aspect > banner.aspect);
        }
        if (!item.portrait.x) continue;
        ++portraits;
        for (float aspect : {1.5f,2.f,4.f}) {
            const auto portrait = silverpalace::artwork::Region(73,item.portrait.Crop(aspect));
            assert(portrait && portrait.texture == 73);
            assert(portrait.begin.x >= 0 && portrait.end.x <= 1.f);
            assert(portrait.begin.y >= 0 && portrait.end.y < theme.trim.begin.y);
        }
    }
    assert(portraits == 8);
    assert(theme.atlas_region(73,"alf") && theme.atlas_region(73,"tinsley"));
    silverpalace::artwork::Illustrate(theme, 73, 999);
    assert(!theme.sprites[Wallpaper]);
    assert(theme.framed && theme.panorama.begin.x == panorama.begin.x);
    silverpalace::artwork::Illustrate(theme, 0);
    assert(!theme.panorama && !theme.wordmark && !theme.trim && !theme.backdrop);
    namespace art = silverpalace::artwork;
    for (int i=0;i<int(art::composite_headers.size());++i) {
        art::Illustrate(theme,73,i,true);
        const auto& item = art::Catalog(theme)[i];
        assert(art::Composite(theme) && item.id==art::headers[i].id);
        assert(item.crop[0]>=0 && item.crop[1]>=0 && item.crop[2]<=art::poster_width && item.crop[3]<=art::panorama::height);
        assert(theme.atlas_region(73,item.id).begin.x==theme.panorama.begin.x);
        assert(bool(art::GroupScene(theme.panorama,true))==!item.portrait.x);
        for (float aspect : {1.f,2.4f,4.6f,7.f}) {
            const auto view=art::FrameHeader(theme.panorama,aspect,true);
            assert(view.begin.x>=0 && view.end.x<=1 && view.end.y<theme.wordmark.begin.y);
            if (std::string_view(item.id)=="tinsley") {
                assert(view.end.x==theme.panorama.end.x);
                if (aspect>=4.f) assert(view.end.x-view.begin.x>.5f);
            } else if (item.portrait.x) {
                // Center in the visible art, allowing for the shared title fade.
                const float face=(item.portrait.x+art::Portrait::width*.5f)/art::poster_width;
                const float position=(face-view.begin.x)/(view.end.x-view.begin.x);
                if (std::string_view(item.id)=="tinsley_focus") {
                    assert(position>.56f && position<.90f);
                    assert(view.begin.y==theme.panorama.begin.y && view.end.y==theme.panorama.end.y);
                    if (aspect>=4.f) assert((view.end.x-view.begin.x)*art::poster_width>800);
                } else assert(position>.56f && position<.59f);
                if (std::string_view(item.id)=="alf" || std::string_view(item.id)=="feys") {
                    const float rows=(view.end.y-view.begin.y)*art::atlas_height;
                    assert(rows>=170 && rows<=190);
                }
            }
            if (i==art::default_header) {
                assert(view.begin.y*art::atlas_height<700 && view.end.y*art::atlas_height>1296);
                assert(view.begin.x*art::poster_width<785 && view.end.x*art::poster_width>2050);
            } else if (std::string_view(item.id)=="original_panorama") {
                assert(view.begin.y*art::atlas_height<110 && view.end.y*art::atlas_height>650);
                assert(view.begin.x*art::poster_width<870 && view.end.x*art::poster_width>1760);
            }
            if (item.portrait.x) {
                const auto center=(item.portrait.x+155.f)/art::poster_width;
                assert(center>view.begin.x && center<view.end.x);
            }
        }
    }
    // A matching footprint only admits the candidate. A different texture of
    // the same size must not become a layer, even with no debug object name.
    namespace scene = silverpalace::scenery;
    for (int id = -1; id <= 4; ++id) assert(scene::LandscapeIndex(id) == -1);
    for (int id = 5; id <= 8; ++id) assert(scene::LandscapeIndex(id) == id-5);
    assert(scene::LandscapeIndex(9) == -1);
    // Preserve all existing IDs, including payloads with a short last word.
    Image bytes;
    for (unsigned n = 0; n < 32; ++n) {
        uint64_t expected = 14695981039346656037ull ^ static_cast<uint32_t>(bytes.format);
        for (size_t j = 0; j < bytes.pixels.size(); j += 8) {
            uint64_t word = 0;
            for (size_t k = j; k < std::min(j+8,bytes.pixels.size()); ++k)
                word |= uint64_t(bytes.pixels[k]) << (8*(k-j));
            expected = (expected ^ word) * 1099511628211ull;
        }
        assert(bytes.Fingerprint() == expected);
        bytes.pixels.push_back(static_cast<uint8_t>(n+1));
    }
    Uploads live;
    const auto identify = +[](std::string_view,const Image& im) { return scene::Identify(im); };
    live.Configure({},false,true,identify);
    for (unsigned i = 0; i < scene::Count; ++i) {
        const auto& src = scene::sources[i];
        const auto path = scene::ObjectPath(i);
        assert(path.starts_with(i < scene::City ? "/Game/UI/Common/Atlas/Sprites/CommonSubModule/MainMenu/" :
                                                 "/Game/UI/Common/Atlas/Icon/Loading/"));
        assert(path.ends_with(std::string(src.name)+"."+src.name));
        Image im;
        im.width = src.width;
        im.height = src.height;
        im.pitch = im.width*4;
        im.format = reshade::api::format::bc3_unorm;
        assert(scene::Identify(im).variant);
        assert(!scene::Identify(im,~0u));
        im.pixels.resize(16,123);
        assert(!scene::Identify(im));
        im.id = src.id;
        assert(scene::Identify(im).variant == i+1);
        // Remember must recompute the fingerprint from the actual bytes.
        live.Remember(std::make_shared<Image>(im),identify);
        im.format = reshade::api::format::bc1_unorm;
        assert(!scene::Identify(im));
    }
    assert(live.Snapshot().images.empty());
    // A partial disk cache stays idle until a new live upload arrives.
    scene::Cache partial;
    partial.images[scene::Sky] = std::make_shared<Image>();
    partial.Collect(live);
    assert(partial.loaded == 1 && partial.revision == live.Revision());
    partial.next_poll = 0;
    partial.Collect(live);
    assert(!partial.next_poll);
    const auto tower = +[](std::string_view,const Image&) -> Match { return {Wallpaper,2,scene::Tower+1}; };
    auto incoming = std::make_shared<Image>();
    incoming->pixels.assign(8,19);
    live.Remember(incoming,tower);
    partial.Collect(live);
    assert(partial.images[scene::Tower] == incoming && partial.loaded == (1u | (1u << scene::Tower)));
    assert(partial.revision == live.Revision());
    Image button;
    button.width = 120; button.height = 24;
    button.format = reshade::api::format::b8g8r8a8_unorm;
    button.pitch = button.width * 4;
    assert(Identify("Texture2D'/Game/UI/Common/Atlas/Sprites/Common/Tab/T_Common_TabStyle1_Select.T_Common_TabStyle1_Select'", button).slot == SelectedTab);
    assert(Identify("T_Common_TabStyle1_Bg", button).slot == Tab);
    assert(Identify("T_Common_TabStyle1_Hover", button).slot == HoverTab);
    assert(Identify("T_Common_Checkbox_Checked", button).slot == Checked);
    assert(Identify("T_Common_Checkbox_UnChecked", button).slot == Check);
    assert(Identify("T_Setting_Slot_Title_Line", button).slot == Section);
    assert(Identify("T_Setting_Slot_Bg_Normal", button).slot == Row);
    assert(Identify("T_Setting_Slot_Bg_Hover", button).slot == HoverRow);
    assert(Identify("T_Setting_Slot_Combox_Icon_Arrow", button).slot == Arrow);
    assert(Identify("T_Common_Tab_Bg_PC", button).slot == Rail);
    assert(Identify("T_Common_Tab_Img_Selected_PC", button).slot == Halo);
    assert(!Identify("T_Setting_Bg_Light", button));
    assert(Identify("T_Common_Slider_Bg", button).slot == Track);
    assert(!Identify("T_Common_Slider_Fill", button));
    assert(!Identify("T_Common_TabStyle1_Focus_Light", button));
    assert(!Identify("T_Common_BtnBg_Secondary_Disable", button));
    assert(Identify("", button).slot == Action);
    button.pixels.resize(button.pitch * button.height, 255);
    assert(!Identify("", button)); // Flat, wrong despite matching size.
    for (size_t y = 1; y < button.height - 1; ++y)
        for (size_t x = 1; x < button.width - 1; ++x)
            std::memset(button.pixels.data() + button.pitch*y + 4*x, 32, 3);
    assert(Identify("", button).slot == Action);
    assert(Identify("T_Common_BtnBg_Secondary_Dark", button).priority > Identify("", button).priority);
    assert(!Identify("UnrelatedMesh", button));
    for (size_t i = 0; i < button.pixels.size(); i += 8)
        std::memset(button.pixels.data() + i, 255, 3);
    assert(!Identify("Texture2D", button)); // Too much detail behind the text.
}
