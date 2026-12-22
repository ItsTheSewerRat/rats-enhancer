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
    assert(!type.atlas.pixels.empty());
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
    assert(theme.panorama && theme.wordmark && theme.trim && theme.backdrop);
    assert(theme.backdrop.texture == 73 && theme.backdrop.end.x < theme.trim.begin.x);
    assert(theme.backdrop.begin.y > theme.panorama.end.y && theme.backdrop.aspect > 2.f);
    assert(theme.panorama.begin.x > theme.wordmark.end.x && theme.panorama.end.y < theme.trim.begin.y);
    assert(theme.panorama.texture == 73 && theme.wordmark.texture == 73 && theme.trim.texture == 73);
    assert(theme.caption_crop.x > 0);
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
        assert(theme.framed && theme.panorama && theme.panorama.end.y < theme.backdrop.begin.y);
        assert((theme.caption_crop.x > 0) == (std::string_view(silverpalace::artwork::headers[i].name) == "Original panorama"));
    }
    silverpalace::artwork::Illustrate(theme, 73, 999);
    assert(theme.framed && theme.panorama.begin.x == panorama.begin.x);
    silverpalace::artwork::Illustrate(theme, 0);
    assert(!theme.panorama && !theme.wordmark && !theme.trim && !theme.backdrop);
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
