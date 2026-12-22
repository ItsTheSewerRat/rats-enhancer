// SPDX-License-Identifier: MIT
#include "../menu/launcher.hpp"
#include <cassert>
#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    using namespace wuwa::artwork;
    static_assert(ValidHeader(cast_header) && ValidHeader(split_header) && ValidHeader(rovers_header));
    static_assert(ValidHeader(news_header) && atlas_height<=4096 && !ValidHeader(12) && !ValidHeader(30));
    static_assert(std::string_view(headers[3].id)=="rovers" && std::string_view(headers[rovers_header].id)=="cast_40_rovers");
    skin::Image image;
    image.width=1920;
    image.height=1080;
    assert(!Identify("/Preview40A/T_MapBg_01",image));
    assert(!Identify("T_Bgloading04008",image));
    // A missing file and a same-size error response must both fall back safely.
    assert(CachedArtwork(news_source,{}, {}, nullptr).empty());
    assert(CachedArtwork(news_source,{}, {}, [](const BannerSource& source,std::vector<uint8_t>& data) {
        data.resize(source.bytes);
        return true;
    }).empty());
    image.width=image.height=128;
    assert(Identify("SP_FightIconPaizhao",image).slot==skin::Action);
    assert(!Identify("SP_FightIconPaizhaoGlow",image));
    for (const auto& icon:icons) {
        const auto asset=std::string("Texture2D /Game/Aki/UI/T_")+icon.name+"_UI";
        assert(Identify(asset,image) && Identify(asset,image).slot==icon.slot);
        assert(!Identify(asset+"Shadow",image));
    }
    assert(!Identify("T_",image));
    assert(Identify("SP_FuncIconPaizhao",image).priority>Identify("SP_FightIconPaizhao",image).priority);
    Poster poster;
    poster.Base();
    skin::Skin theme{};
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
    ComPtr<IWICImagingFactory> factory;
    assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))));
    poster.Illustrate(theme,42,0);
    assert(theme.wordmark && theme.panorama && theme.backdrop && !poster.logo);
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
    assert(!poster.Artwork(42,-1) && !poster.Artwork(42,header_count));
    assert(theme.panorama.begin.y==theme.trim.begin.y);
    assert(!poster.Artwork(42,rovers_header));
    poster.present[cast_header]=true;
    for (int choice : {cast_header,split_header,rovers_header}) {
        const auto image=poster.Artwork(42,choice);
        assert(image && image.texture==42 && image.begin.y==poster.Artwork(42,cast_header).begin.y);
    }
    for (int choice : {0,cast_header,split_header,rovers_header,12,30}) {
        poster.Illustrate(theme,42,choice);
        assert(theme.panorama.begin.y==poster.Artwork(42,cast_header).begin.y);
    }
    poster.present[news_header]=true;
    poster.Illustrate(theme,42,default_header);
    assert(theme.panorama.begin.y==poster.Artwork(42,news_header).begin.y);
    assert(std::abs(theme.panorama.aspect-1920.f/622.f)<.01f);
    poster.Illustrate(theme,42,split_header);
    assert(theme.panorama.begin.y==poster.Artwork(42,cast_header).begin.y);
    poster.present[news_header]=false;
    poster.present[cast_header]=false;
    poster.Illustrate(theme,42,1);
    assert(theme.panorama.texture==42 && !theme.sprites[skin::Wallpaper]);
    assert(theme.signature && theme.signature.aspect>4);
    assert(TitleWidth(theme.signature_face,"RenoDX")>0);
    assert(TitleWidth(theme.signature_face,"RenoDX")==TitleWidth(theme.signature_face,"RENODX"));
    assert(TitleWidth(theme.signature_face,"Add-ons")>0);
    assert(TitleWidth(theme.signature_face,"")==0);
    assert(TitleWidth(theme.signature_face,"\xe9\xa6\x96\xe9\xa1\xb5")==0);
    for (char c : std::string_view("RENODX")) {
        const int i=TitleGlyph(c);
        int alpha=0;
        for (int y=0;y<cell;++y) for (int x=0;x<cell;++x)
            alpha+=poster.Pixel(i%columns*cell+x,title_top+i/columns*cell+y)[3];
        assert(alpha>0);
    }
    // A verified, previously cached image must not require a launcher or a network request.
    if (argc==3 && std::wstring_view(argv[1])==L"--offline") {
        assert(ValidArtwork(cast_source,CachedArtwork(cast_source,argv[2],{},nullptr)));
        const auto news=fs::path(argv[2]).parent_path()/L"homebound-4.0.jpg";
        assert(ValidArtwork(news_source,CachedArtwork(news_source,news,{},nullptr)));
        factory.Reset();
        CoUninitialize();
        return 0;
    }
    // Optional real-client integration check.
    if(argc>1) {
        poster.Read(factory.Get(),argv[1],argc>2?Library():fs::path{});
        poster.Illustrate(theme,42,0);
        assert(!theme.tab_icons[size_t(Glyph::Input)]);
        for (int i=2;i<header_count;++i) if (poster.present[i]) {
            poster.Illustrate(theme,42,i);
            assert(theme.panorama && !theme.sprites[skin::Wallpaper]);
        }
        std::printf("Wordmark %d, Anna %d, headers",poster.logo,poster.anna);
        for(int i=1;i<header_count;++i)if(poster.Artwork(42,i))std::printf(" %s",headers[i].id);
        std::puts("");
        if(argc>2)assert(poster.logo && poster.present[2]);
        else assert(!poster.logo && !poster.present[2]);
    }
    factory.Reset();
    CoUninitialize();
}
