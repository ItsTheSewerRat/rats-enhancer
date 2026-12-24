// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <vector>

namespace silverpalace::artwork::panorama {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
inline constexpr int width = 2560, height = 1297, pitch = width*4;
inline constexpr size_t store_size = 646510;
inline constexpr auto store_hash = "9a740003766e23f59867e0dd3e5a616cb085f51d5df84926324f7ea158d8c743";
inline constexpr auto launcher_hash = "6738875e387048e90d6f53700d65d6197ace596a16f1b9d12f284508ffeaed2b";

inline bool Matches(std::span<const uint8_t> bytes, std::string_view expected) {
    uint8_t digest[32]{};
    if (expected.size()!=64 || bytes.empty() || bytes.size()>MAXDWORD ||
        !BCRYPT_SUCCESS(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(bytes.data()),
                                   static_cast<ULONG>(bytes.size()),digest,sizeof(digest)))) return false;
    constexpr char hex[] = "0123456789abcdef";
    for (size_t i=0;i<32;++i)
        if (hex[digest[i]>>4]!=expected[i*2] || hex[digest[i]&15]!=expected[i*2+1]) return false;
    return true;
}

inline Bytes Read(const fs::path& path, size_t limit) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if (!input || input.tellg()<=0 || input.tellg()>std::streamoff(limit)) return {};
    Bytes data(static_cast<size_t>(input.tellg()));
    if (!input.seekg(0).read(reinterpret_cast<char*>(data.data()),data.size())) return {};
    return data;
}

inline Bytes Fetch() {
    using Handle = std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
    Handle session(WinHttpOpen(L"RatsEnhancer",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(),2500,2500,2500,3500)) return {};
    Handle server(WinHttpConnect(session.get(),L"cdn1.epicgames.com",INTERNET_DEFAULT_HTTPS_PORT,0),WinHttpCloseHandle);
    if (!server) return {};
    Handle request(WinHttpOpenRequest(server.get(),L"GET",
        L"/spt-assets/d57a5df9ceed49b8ba36109ae58ba760/silver-palace-1ec4w.jpg",
        nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE),WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES, status=0, size=sizeof(status);
    if (!request || !WinHttpSetOption(request.get(),WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)) ||
        !WinHttpSendRequest(request.get(),nullptr,0,nullptr,0,0,0) || !WinHttpReceiveResponse(request.get(),nullptr) ||
        !WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr) ||
        status!=200) return {};
    Bytes data(store_size+1);
    const auto deadline = GetTickCount64()+6000;
    for (DWORD pos=0;pos<data.size();) {
        DWORD n=0;
        if (GetTickCount64()>deadline || !WinHttpReadData(request.get(),data.data()+pos,
                static_cast<DWORD>(data.size()-pos),&n)) return {};
        if (!n) {
            if (pos!=store_size) return {};
            data.resize(pos);
            return data;
        }
        pos+=n;
    }
    return {};
}

inline Bytes Decode(Bytes& file,int rows) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> convert;
    UINT w=0,h=0;
    if (file.empty() || file.size()>MAXDWORD || rows<=0 || rows>1440 ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(file.data(),static_cast<DWORD>(file.size()))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder)) ||
        FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) || w!=width || h!=1440 ||
        FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,
                                    nullptr,0,WICBitmapPaletteTypeCustom))) return {};
    Bytes pixels(pitch*rows);
    WICRect rect{0,0,width,rows};
    if (FAILED(convert->CopyPixels(&rect,pitch,pitch*rows,pixels.data()))) return {};
    return pixels;
}

// The launcher moves the seated pair as a unit. Blend above their hats,
// then widen across the city before the store wordmark starts.
inline bool Blend(Bytes& store,const Bytes& launcher) {
    if (store.size()!=pitch*height || launcher.size()<pitch*1330) return false;
    const auto smooth=[](double t){ return t<=0 ? 0. : t>=1 ? 1. : t*t*(3.-2.*t); };
    for (int y=576;y<height;++y) {
        const double sy=y*1.0308-8.8;
        const int iy=int(sy);
        const double b=sy-iy;
        for (int x=0;x<2455;++x) {
            double f=smooth((y-575)/55.)*smooth((x-680)/145.)*smooth((2455-x)/425.);
            if (y>940) f+=(1-f)*smooth((y-940)/142.)*smooth((x-300)/310.)*smooth((2455-x)/360.);
            if (y>1050) f+=(1-f)*smooth((y-1050)/140.)*smooth((2455-x)/360.);
            if (!f) continue;
            const double sx=x*1.0308+24;
            const int ix=int(sx);
            const double a=sx-ix;
            const auto* src=launcher.data()+iy*pitch+ix*4;
            auto* dst=store.data()+y*pitch+x*4;
            for (int c=0;c<3;++c) {
                const double v=((1-a)*src[c]+a*src[c+4])*(1-b)+((1-a)*src[c+pitch]+a*src[c+pitch+4])*b;
                dst[c]=static_cast<uint8_t>(dst[c]*(1-f)+v*f+.5);
            }
        }
    }
    return true;
}

inline void Save(const fs::path& path,const Bytes& data) {
    std::error_code ec;
    fs::create_directories(path.parent_path(),ec);
    if (ec) return;
    auto tmp=path;
    tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetCurrentThreadId())+L".tmp";
    std::ofstream output(tmp,std::ios::binary|std::ios::trunc);
    if (!output) return;
    output.write(reinterpret_cast<const char*>(data.data()),data.size());
    output.close();
    if (!output || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
        fs::remove(tmp,ec);
}
} // namespace silverpalace::artwork::panorama
