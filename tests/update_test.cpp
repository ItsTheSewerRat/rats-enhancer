// SPDX-License-Identifier: MIT
#include <rats/updates.hpp>
#include <cassert>
#include <windows.h>
#include <winrt/base.h>
#include <cstdio>

int main(int argc, char** argv) {
    using namespace rats::updates;
    winrt::init_apartment();
    std::string version = "1.0.2";
    detail::Select(R"([
        {"tag_name":"wuwa-v9.0.0","draft":false,"prerelease":false,"assets":[{"name":"wuwa-enhancer.addon64","state":"uploaded"}]},
        {"tag_name":"silverpalace-v1.0.2","draft":false,"prerelease":false,"assets":[{"name":"silverpalace-enhancer.addon64","state":"uploaded"}]},
        {"tag_name":"silverpalace-v2.0.0","draft":true,"prerelease":false,"assets":[{"name":"silverpalace-enhancer.addon64","state":"uploaded"}]},
        {"tag_name":"silverpalace-v2.0.0","draft":false,"prerelease":true,"assets":[{"name":"silverpalace-enhancer.addon64","state":"uploaded"}]},
        {"tag_name":"silverpalace-v2.0.0","draft":false,"prerelease":false,"assets":[{"name":"silverpalace-enhancer-notices.zip","state":"uploaded"}]}
    ])", "silverpalace", version);
    assert(version == "1.0.2");
    assert(!detail::Select("bad response", "silverpalace", version));
    for (auto number : {"01.2.3","1.2","2.0.1-beta","2.0.1/other","65536.0.0","1.0.1","1.0.10","1.0.9"}) {
        const auto json = std::string(R"([{"tag_name":"silverpalace-v)") + number +
            R"(","draft":false,"prerelease":false,"assets":[{"name":"silverpalace-enhancer.addon64","state":"uploaded"}]}])";
        assert(detail::Select(json,"silverpalace",version) == 1);
    }
    assert(version == "1.0.10");
    assert(ReleaseUrl("silverpalace",version.c_str(),true) ==
        "https://github.com/ItsTheSewerRat/rats-enhancer/releases/download/silverpalace-v1.0.10/silverpalace-enhancer.addon64");
    assert(ReleaseUrl("wuwa","1.3.5",false) == "https://github.com/ItsTheSewerRat/rats-enhancer/releases/tag/wuwa-v1.3.5");
    winrt::uninit_apartment();
    // A previous apartment may already have shut down before the overlay opens.
    winrt::init_apartment();
    assert(detail::Select("[]", "silverpalace", version) == 0);
    winrt::uninit_apartment();
    if (argc == 2) {
        for (int i = 0; i < 180; ++i) {
            if (const auto* result = Available(argv[1], "0.0.0")) {
                std::puts(ReleaseUrl(argv[1],result,true).c_str());
                return 0;
            }
            Sleep(100);
        }
        return 1;
    }
}
