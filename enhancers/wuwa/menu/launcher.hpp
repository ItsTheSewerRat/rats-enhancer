// SPDX-License-Identifier: MIT
#pragma once
#include "artwork.hpp"
#include "../http.hpp"
#include <bcrypt.h>
#include <filesystem>
#include <fstream>
#include <span>
#include <wincodec.h>
#include <wrl/client.h>

namespace wuwa::artwork {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

// Read the named PNG streams from the WPF resource directory as data. Never load a launcher DLL.
class Resources {
    std::ifstream input;
    std::array<uint32_t,5> offsets{};
public:
    explicit Resources(const fs::path& path) : input(path,std::ios::binary) {
        if (!input) return;
        std::vector<char> table(256*1024);
        input.read(table.data(),table.size());
        table.resize(static_cast<size_t>(input.gcount()));
        if (table.empty()) return;
        input.clear();
        const std::string_view bytes(table.data(),table.size());
        const auto start=bytes.find("\xce\xca\xef\xbe");
        if (start==bytes.npos) return;
        const auto resource=bytes.substr(start);
        const auto word=[&](size_t pos) {
            uint32_t v=0;
            if (pos+4<=resource.size()) std::memcpy(&v,resource.data()+pos,4);
            return v;
        };
        if (word(4)!=1) return;
        const size_t body=12ull+word(8);
        const auto entries=word(body+4);
        if (word(body)!=2 || word(body+8)!=0 || !entries || entries>2048) return;
        const size_t positions=((body+12+7)&~size_t(7))+4*entries;
        const size_t names=positions+4*entries+4, data=word(names-4);
        if (names>=data || data>resource.size()) return;
        for (size_t i=0; i<entries; ++i) {
            const size_t pos=names+word(positions+i*4);
            if (pos>=data) continue;
            const size_t length=static_cast<uint8_t>(resource[pos]);
            constexpr std::wstring_view prefix=L"resources/aki/images/mainpagebg";
            if (length!=(prefix.size()+5)*2 || pos+1+length+4>data) continue;
            std::wstring name(length/2,L'\0');
            std::memcpy(name.data(),resource.data()+pos+1,length);
            const auto num=name[prefix.size()];
            if (!name.starts_with(prefix) || !name.ends_with(L".png") || num<L'0' || num>L'4') continue;
            const auto at=start+data+word(pos+1+length);
            if (at<64*1024*1024) offsets[num-L'0']=static_cast<uint32_t>(at);
        }
    }

    std::vector<uint8_t> Read(size_t index) {
        if (index>=offsets.size() || !offsets[index]) return {};
        input.clear();
        input.seekg(offsets[index]);
        uint32_t size=0;
        if (input.get()!=33 || !input.read(reinterpret_cast<char*>(&size),4) || size<32 || size>8*1024*1024) return {};
        std::vector<uint8_t> png(size);
        if (!input.read(reinterpret_cast<char*>(png.data()),size) ||
            std::memcmp(png.data(),"\x89PNG\r\n\x1a\n",8)) return {};
        return png;
    }
};

// Resolve optional installed artwork without relying on process names, working directory or a launcher API.
inline fs::path KuroResources(fs::path client) {
    for (int level=0; level<3 && client.has_parent_path(); ++level) {
        client=client.parent_path();
        std::error_code ec;
        if (!fs::is_regular_file(client/L"launcher.exe",ec)) continue;
        fs::path found;
        fs::file_time_type latest=fs::file_time_type::min();
        auto it=fs::directory_iterator(client,ec);
        for (int n=0; !ec && it!=fs::directory_iterator{} && n<96; it.increment(ec),++n) {
            const auto name=it->path().filename().wstring();
            if (name.empty() || name.find_first_not_of(L"0123456789.")!=name.npos) continue;
            auto file=it->path()/L"KRLauncherUpdater.SkinRes.dll";
            std::error_code error;
            const auto time=fs::last_write_time(file,error);
            if (!error && time>latest) { found=file; latest=time; }
        }
        if (!found.empty()) return found;
    }
    return {};
}

inline fs::path Library() {
    wchar_t path[1024]{};
    DWORD size=sizeof(path);
    if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath",RRF_RT_REG_SZ,
                     nullptr,path,&size)!=ERROR_SUCCESS || !*path) return {};
    return fs::path(path)/L"appcache/librarycache/3513350";
}

// Validate the exact 4.0 still before passing any downloaded or cached bytes to WIC.
struct BannerSource {
    const wchar_t* host;
    const wchar_t* path;
    size_t bytes;
    std::array<uint8_t,32> digest;
};
inline constexpr BannerSource cast_source{
    L"hw-pcdownload-qcloud.aki-game.net",
    L"/launcher/game/50009/G153/google/assets/background/20261218/624ff87c4a9244b4a61c444a5d884fc7.webp",279580,
    {0xc5,0x54,0x62,0x02,0x62,0xec,0x2a,0xc9,0xfc,0xcb,0x04,0xc1,0x9c,0xe3,0xf9,0xf4,
        0x63,0x6f,0x09,0x35,0xe4,0xa0,0xb4,0xee,0x8a,0x7b,0x93,0x3d,0xe1,0x57,0x3c,0x09}};
inline constexpr BannerSource news_source{
    L"clan.akamai.steamstatic.com",
    L"/images/45549498/e32fae660e394b9dece606b07decc585c2ca16da.jpg",1332403,
    {0x0a,0x7f,0x76,0x45,0xa1,0xf3,0x5d,0x9d,0x91,0xd0,0xa2,0x5d,0x86,0x88,0x8d,0x47,
     0xcc,0xcc,0xf3,0xc1,0x46,0x01,0x42,0xcb,0x66,0x4f,0x83,0xc0,0x0a,0xbc,0xd9,0x3d}};

inline bool ValidArtwork(const BannerSource& source,std::span<const uint8_t> data) {
    std::array<uint8_t,32> hash{};
    return data.size()==source.bytes &&
        BCRYPT_SUCCESS(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(data.data()),
                                  ULONG(data.size()),hash.data(),ULONG(hash.size()))) && hash==source.digest;
}

inline bool DownloadArtwork(const BannerSource& source,std::vector<uint8_t>& data) {
    http::Handle session(WinHttpOpen(L"RatsEnhancer",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     nullptr,nullptr,0),WinHttpCloseHandle);
    std::string body;
    if (!session || !WinHttpSetTimeouts(session.get(),1500,1500,1500,2500) ||
        !http::Get(session.get(),source.host,source.path,
            body,source.bytes,GetTickCount64()+6000) || body.size()!=source.bytes) return false;
    data.assign(body.begin(),body.end());
    return true;
}

// The launcher assigns its own cache filenames. Limit the search to WuWa profiles.
inline std::vector<uint8_t> CachedArtwork(const BannerSource& source,const fs::path& cache,const fs::path& launcher,
                                        bool (*download)(const BannerSource&,std::vector<uint8_t>&)=DownloadArtwork) {
    std::vector<uint8_t> data;
    const auto read=[&](const fs::path& path) {
        std::error_code ec;
        if (path.empty() || fs::file_size(path,ec)!=source.bytes || ec) return false;
        data.resize(source.bytes);
        return std::ifstream(path,std::ios::binary).read(reinterpret_cast<char*>(data.data()),source.bytes)
            && ValidArtwork(source,data);
    };
    if (read(cache)) return data;
    std::error_code ec;
    bool found=false;
    if (!launcher.empty()) {
        auto clients=fs::directory_iterator(launcher,ec);
        unsigned remaining=4096;
        for (int i=0;!found && !ec && clients!=fs::directory_iterator{} && i<32;++i,clients.increment(ec)) {
            const auto name=clients->path().filename().wstring();
            if (!name.starts_with(L"C500") || name.size()!=6) continue;
            std::error_code error;
            auto it=fs::directory_iterator(clients->path()/L"KRWebViewUserData/EBWebView/Default/Cache/Cache_Data",error);
            for (;remaining && !error && it!=fs::directory_iterator{};it.increment(error)) {
                --remaining;
                if (it->path().filename().wstring().starts_with(L"f_") && read(it->path())) {
                    found=true;
                    break;
                }
            }
        }
    }
    if (!found && (!download || !download(source,data) || !ValidArtwork(source,data))) return {};
    if (cache.empty()) return data;
    fs::create_directories(cache.parent_path(),ec);
    if (ec) return data;
    auto temp=cache;
    temp+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetCurrentThreadId())+L".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    if (out) {
        out.write(reinterpret_cast<const char*>(data.data()),data.size());
        out.close();
        if (!out || !MoveFileExW(temp.c_str(),cache.c_str(),MOVEFILE_REPLACE_EXISTING)) fs::remove(temp,ec);
    }
    return data;
}

struct Poster : Atlas {
    std::atomic<bool> ready=false;
    HMODULE module=nullptr;

    // Always decode into a fixed-size atlas. Reject wrong aspect ratios before scaling.
    void Read(IWICImagingFactory* factory, const fs::path& client, const fs::path& library) {
        const auto decode=[&](const fs::path& file, std::span<uint8_t> png, int w, int h,
                              int top, int x, int y, int rows, int offset=0) {
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICStream> stream;
            if (!png.empty()) {
                if (FAILED(factory->CreateStream(&stream)) ||
                    FAILED(stream->InitializeFromMemory(png.data(),static_cast<DWORD>(png.size()))) ||
                    FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder))) return false;
            } else {
                std::error_code error;
                if (file.empty() || fs::file_size(file,error)>12*1024*1024 || error ||
                    FAILED(factory->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))) return false;
            }
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICBitmapScaler> scale;
            ComPtr<IWICFormatConverter> convert;
            UINT a=0,b=0;
            if (FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&a,&b)) || a<32 || b<32 ||
                a>4096 || b>4096 || std::abs(double(a)*h/(double(b)*w)-1)>.06 ||
                top<0 || top+rows>h || x<0 || offset<0 || offset>=w || x+w-offset>width || y<0 || y+rows>int(image.height) ||
                FAILED(factory->CreateBitmapScaler(&scale)) ||
                FAILED(scale->Initialize(frame.Get(),w,h,WICBitmapInterpolationModeFant)) ||
                FAILED(factory->CreateFormatConverter(&convert)) ||
                FAILED(convert->Initialize(scale.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,
                                           nullptr,0,WICBitmapPaletteTypeCustom))) return false;
            WICRect rect{offset,top,w-offset,rows};
            return SUCCEEDED(convert->CopyPixels(&rect,image.pitch,image.pitch*(rows-1)+rect.Width*4,Pixel(x,y)));
        };
        wchar_t local[2048]{}, roaming[2048]{};
        const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,DWORD(std::size(local)));
        const auto m=GetEnvironmentVariableW(L"APPDATA",roaming,DWORD(std::size(roaming)));
        const auto cache=[&](const wchar_t* name) {
            return n && n<std::size(local) ? fs::path(local)/L"RatsEnhancer/WuWa"/name : fs::path{};
        };
        auto news=CachedArtwork(news_source,cache(L"homebound-4.0.jpg"),{});
        present[news_header]=!news.empty() && decode({},news,width,news_height,0,0,news_top,news_height);
        auto cast=CachedArtwork(cast_source,cache(L"cast-4.0.webp"),
                              m && m<std::size(roaming) ? fs::path(roaming)/L"KRLauncher" : fs::path{});
        present[cast_header]=!cast.empty() && decode({},cast,width,608,0,0,cast_top,news_top-cast_top);
        if (!library.empty()) {
            fs::path hero,mark;
            std::error_code ec;
            auto it=fs::directory_iterator(library,ec);
            for (int n=0; !ec && it!=fs::directory_iterator{} && n<64; it.increment(ec),++n) {
                for (auto* best : {&hero,&mark}) {
                    auto file=it->path()/(best==&hero ? L"library_hero.jpg" : L"logo.png");
                    std::error_code error;
                    const auto time=fs::last_write_time(file,error);
                    if (!error && (best->empty() || time>fs::last_write_time(*best,error))) *best=file;
                }
            }
            const bool portrait=hero.parent_path().filename()==L"9347fb4ac15d97524fec465b4d550a3078e14471";
            present[2]=portrait ? decode(hero,{},1610,521,103,0,height,height,1610-width)
                                : decode(hero,{},1024,332,6,0,height,height);
            // Steam reuses the filename across updates. Only name the known 4.0 illustration.
            anna=present[2] && portrait;
            logo=decode(mark,{},230,128,0,536,footer,128);
            if (logo) for (int y=footer;y<footer+128;++y) for (int x=536;x<766;++x) {
                auto* pixel=Pixel(x,y);
                for (int i=0;i<3;++i) pixel[i]=uint8_t(std::min(255,pixel[i]*3/2+32));
            }
        }
        Resources resources(KuroResources(client));
        constexpr int crop[]={0,0,0,0,110};
        constexpr int widths[]={960,960,930,1024,1024};
        for (size_t i=0; i<std::size(crop); ++i) {
            auto bytes=resources.Read(i);
            const int left=width-widths[i], top=int(i+2)*height;
            present[3+i]=!bytes.empty() && decode({},bytes,widths[i],(widths[i]*3+2)/5,crop[i],left,top,height);
            if (!present[3+i] || !left) continue;
            for (int x=0;x<96;++x) for (int y=top;y<top+height;++y)
                Pixel(left+x,y)[3]=uint8_t(x*255/96);
        }
    }

    static void CALLBACK Decode(PTP_CALLBACK_INSTANCE instance,void* data) {
        const std::unique_ptr<std::shared_ptr<Poster>> job(static_cast<std::shared_ptr<Poster>*>(data));
        auto& self=**job;
        FreeLibraryWhenCallbackReturns(instance,self.module);
        const bool com=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        try {
            self.Base();
            ComPtr<IWICImagingFactory> factory;
            wchar_t path[2048]{};
            const DWORD count=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
            if (com && count && count<std::size(path) &&
                SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))
                self.Read(factory.Get(),fs::path(path).parent_path().parent_path().parent_path(),Library());
        } catch (...) { /* The built-in theme remains usable if optional artwork is missing. */ }
        if (com) CoUninitialize();
        self.ready.store(true,std::memory_order_release);
    }

    static std::shared_ptr<Poster> Start() {
        auto poster=std::make_shared<Poster>();
        auto job=std::make_unique<std::shared_ptr<Poster>>(poster);
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&Decode),
                                &poster->module)) return {};
        if (!TrySubmitThreadpoolCallback(Decode,job.get(),nullptr)) {
            FreeLibrary(poster->module);
            return {};
        }
        job.release();
        return poster;
    }
};
} // namespace wuwa::artwork
