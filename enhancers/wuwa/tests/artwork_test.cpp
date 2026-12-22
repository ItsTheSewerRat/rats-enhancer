// SPDX-License-Identifier: MIT
#include "../menu/launcher.hpp"
#include <cassert>
#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    using namespace wuwa::artwork;
    static_assert(std::size(headers)==first_live+std::size(scenes));
    skin::Image image;
    image.width=1920;
    image.height=1080;
    const auto match=Identify("/Game/Aki/UI/UIResources/Common/Image/BgCgBig/Activity/ActivityPreview/Preview40A/T_ActivityBg_01.T_ActivityBg_01",image);
    assert(match && match.slot==scenes[0]);
    assert(!Identify("/Preview39A/T_ActivityBg_01",image));
    assert(!Identify("T_ActivityBg_01",image));
    assert(!Identify("Texture2D",image));
    assert(Identify("/Preview40B/T_JourneyBg01",image).slot==scenes[2]);
    assert(Identify("/BgCg/Loading/T_BgloadingBingyuan01",image).slot==scenes[3]);
    image.width=image.height=128;
    assert(!Identify("/Preview40A/T_MapBg_01",image));
    assert(Identify("SP_FightIconPaizhao",image).slot==skin::Action);
    assert(!Identify("SP_FightIconPaizhaoGlow",image));
    Poster poster;
    poster.Base();
    std::array<skin::Sprite,std::size(scenes)> live{};
    skin::Skin theme{};
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
    ComPtr<IWICImagingFactory> factory;
    assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))));
    poster.Read(factory.Get(),L"missing", {});
    poster.Illustrate(theme,42,0,live);
    assert(theme.wordmark && theme.panorama && theme.backdrop && !poster.logo);
    assert(theme.panorama.begin.y==poster.Artwork(42,1).begin.y);
    assert(theme.backdrop.begin.y>theme.trim.end.y && theme.backdrop.aspect==theme.trim.aspect);
    for(int x:{0,width/2,width-1}){
        int previous=0;
        for(int y=0;y<height/2;++y){
            const int alpha=poster.Pixel(x,backdrop_top+y)[3];
            assert(alpha==poster.Pixel(x,atlas_height-1-y)[3]);
            assert(alpha>=previous && alpha-previous<=5);
            assert(poster.Pixel(x,y)[3]==255);
            previous=alpha;
        }
        assert(poster.Pixel(x,backdrop_top)[3]==0 && previous==255);
    }
    assert(!poster.Artwork(42,-1) && !poster.Artwork(42,first_live));
    poster.present[3]=true;
    poster.Illustrate(theme,42,0,live);
    assert(theme.panorama.begin.y==poster.Artwork(42,3).begin.y);
    poster.present[3]=false;
    live[2]={54,{0,0},{1,1},1.78f};
    poster.Illustrate(theme,42,0,live);
    assert(theme.panorama.texture==54);
    poster.Illustrate(theme,42,1,live);
    assert(theme.panorama.texture==42);
    // Optional real-client integration check. Read only the pinned artwork paths.
    if(argc>1) {
        poster.Read(factory.Get(),argv[1],argc>2?Library():fs::path{});
        poster.Illustrate(theme,42,0,live);
        assert(!theme.tab_icons[size_t(Glyph::Input)]);
        std::printf("Wordmark %d, Anna %d, headers",poster.logo,poster.anna);
        for(int i=1;i<first_live;++i)if(poster.Artwork(42,i))std::printf(" %s",headers[i].id);
        std::puts("");
        if(argc>2)assert(poster.logo && poster.present[2]);
        else assert(!poster.logo && !poster.present[2]);
    }
    factory.Reset();
    CoUninitialize();
}
