// SPDX-License-Identifier: MIT
#include "../menu/artwork.hpp"
#include "../menu/launcher.hpp"
#include <cassert>

int main() {
    using namespace rats::ui::skin;
    using silverpalace::artwork::Identify;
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
