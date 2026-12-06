#include "system_page.hpp"

#include <windows.h>
#include <dxgi1_4.h>
#include <shellapi.h>
#include <wrl/client.h>

#include <imgui.h>
#include <reshade.hpp>
#include <rats/overlay.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

namespace
{
    constexpr char k_unavailable[] = "Unavailable";
    constexpr char k_risk[] =
        "ReShade loads this unofficial addon into the Arknights process. Its shortcuts call the "
        "game's Unity UI handlers. Anti-cheat software may detect this, and using the addon can "
        "result in an account warning or ban.";

    const char *api_name(reshade::api::device_api api)
    {
        using reshade::api::device_api;
        switch (api)
        {
        case device_api::d3d9: return "Direct3D 9";
        case device_api::d3d10: return "Direct3D 10";
        case device_api::d3d11: return "Direct3D 11";
        case device_api::d3d12: return "Direct3D 12";
        case device_api::opengl: return "OpenGL";
        case device_api::vulkan: return "Vulkan";
        default: return k_unavailable;
        }
    }

    std::string module_version(HMODULE module)
    {
        if (!module)
            return "Not loaded";

        std::wstring path(32768, L'\0');
        const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (!length || length >= path.size())
            return k_unavailable;
        path.resize(length);
        DWORD ignored = 0;
        const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
        if (!size)
            return k_unavailable;
        std::vector<BYTE> resource(size);
        void *block = nullptr;
        UINT bytes = 0;
        if (!GetFileVersionInfoW(path.c_str(), 0, size, resource.data()) ||
            !VerQueryValueW(resource.data(), L"\\", &block, &bytes) || bytes < sizeof(VS_FIXEDFILEINFO))
            return k_unavailable;
        const auto *info = static_cast<const VS_FIXEDFILEINFO *>(block);
        if (info->dwSignature != VS_FFI_SIGNATURE)
            return k_unavailable;
        char version[32];
        sprintf_s(version, "%u.%u.%u.%u", unsigned(HIWORD(info->dwFileVersionMS)),
            unsigned(LOWORD(info->dwFileVersionMS)), unsigned(HIWORD(info->dwFileVersionLS)),
            unsigned(LOWORD(info->dwFileVersionLS)));
        return version;
    }

    std::string driver_version(reshade::api::device *device)
    {
        using reshade::api::device_properties;
        uint32_t vendor = 0, release = 0;
        char text[48];
        if (device->get_property(device_properties::vendor_id, &vendor) && vendor == 0x10DE &&
            device->get_property(device_properties::driver_version, &release) && release)
        {
            sprintf_s(text, "%u.%02u", release / 100, release % 100);
            return text;
        }

        LUID luid{};
        Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        LARGE_INTEGER version{};
        if (!device->get_property(device_properties::adapter_luid, &luid) ||
            FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
            FAILED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter))) ||
            FAILED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version)) || !version.QuadPart)
            return k_unavailable;
        sprintf_s(text, "%u.%u.%u.%u", unsigned(HIWORD(version.HighPart)),
            unsigned(LOWORD(version.HighPart)), unsigned(HIWORD(version.LowPart)), unsigned(LOWORD(version.LowPart)));
        return text;
    }

    struct graphics_info
    {
        std::array<char, 256> gpu{};
        const char *api;
        std::string driver;

        explicit graphics_info(reshade::api::device *device)
            : api(api_name(device->get_api())), driver(driver_version(device))
        {
            if (!device->get_property(reshade::api::device_properties::description, gpu.data()))
                gpu.front() = '\0';
            gpu.back() = '\0';
        }
    };
    std::optional<graphics_info> g_graphics;

    void info_row(const char *label, const char *value)
    {
        static ImGuiID copied = 0;
        static double copied_until = 0;
        ImGui::TableNextRow();
        for (const char *text : {label, value})
        {
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", text);
            if (!ImGui::IsItemHovered())
                continue;
            const ImGuiID id = ImGui::GetID(label);
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsItemClicked())
            {
                ImGui::SetClipboardText(value);
                copied = id;
                copied_until = ImGui::GetTime() + 1.5;
            }
            ImGui::SetTooltip("%s", copied == id && ImGui::GetTime() < copied_until ? "Copied" : "Click to copy");
        }
    }

    struct link
    {
        const char *label;
        const char *url;
        unsigned tint;
        const char *help = nullptr;
    };
    constexpr link k_community_links[] = {
        { "Discord", "https://discord.com/invite/renodx", 0x5865F2, "Report issues on Discord." },
        { "GitHub", "https://github.com/ItsTheSewerRat/rats-enhancer", 0x2B3137 },
        { "More Mods", "https://github.com/clshortfuse/renodx/wiki/Mods", 0x2B3137 },
    };
    constexpr link k_support_links[] = {
        { "Ko-fi Rat", "https://ko-fi.com/itsarat", 0xFF5A16 },
        { "Ko-fi ShortFuse", "https://ko-fi.com/shortfuse", 0xFF5A16 },
    };

    template<std::size_t N>
    void draw_link_row(const link (&row)[N])
    {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float available = std::max(1.f, ImGui::GetContentRegionAvail().x);
        const float width = (available - spacing * (N - 1)) / N;
        const float text_width = width - 2 * ImGui::GetStyle().FramePadding.x;
        const bool fits = std::all_of(std::begin(row), std::end(row), [text_width](const link &item) {
            return ImGui::CalcTextSize(item.label).x <= text_width;
        });
        for (std::size_t i = 0; i < N; ++i)
        {
            if (i && fits)
                ImGui::SameLine();
            const auto &item = row[i];
            ImGui::PushStyleColor(ImGuiCol_Border, rats::ui::TintColor(ImGuiCol_SliderGrab, item.tint));
            for (const auto color : {ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive})
                ImGui::PushStyleColor(color, rats::ui::TintColor(color, item.tint));
            if (ImGui::Button(item.label, ImVec2(fits ? width : available, ImGui::GetFrameHeight() + 12.f)))
                ShellExecuteA(nullptr, "open", item.url, nullptr, nullptr, SW_SHOWNORMAL);
            if (item.help)
                ImGui::SetItemTooltip("%s\n%s", item.help, item.url);
            else
                ImGui::SetItemTooltip("%s", item.url);
            ImGui::PopStyleColor(4);
        }
    }
}

namespace arknights
{
    bool menu_matches(std::string_view text, std::string_view query)
    {
        return query.empty() || std::search(text.begin(), text.end(), query.begin(), query.end(),
            [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != text.end();
    }

    void reset_system_page() noexcept
    {
        g_graphics.reset();
    }

    bool draw_system_page(reshade::api::effect_runtime *runtime, std::string_view query)
    {
        constexpr auto table_flags = ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings;
        const bool runtime_info = menu_matches("Runtime Information GPU Driver Graphics API Resolution", query);
        const bool components = menu_matches("Runtime Information Components Version Arknights Enhancer ReShade Unity Player", query);
        const bool about = menu_matches("About Credits & thanks ItsTheSewerRat ACK72 THRM-EX WASD deployment positioning", query) ||
            menu_matches(rats::addon::description, query);
        const bool risk = menu_matches("About Account risk disclaimer", query) || menu_matches(k_risk, query);
        const auto matches_link = [query](const link &item) {
            return menu_matches(item.label, query) || menu_matches(item.url, query) ||
                (item.help && menu_matches(item.help, query));
        };
        const bool links = menu_matches("Links Community Support", query) ||
            std::any_of(std::begin(k_community_links), std::end(k_community_links), matches_link) ||
            std::any_of(std::begin(k_support_links), std::end(k_support_links), matches_link);
        const auto padding = ImGui::GetStyle().SeparatorTextPadding;
        const float spare_width = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("Runtime Information").x;
        ImGui::PushStyleVar(ImGuiStyleVar_SeparatorTextPadding, ImVec2(std::clamp(spare_width * .5f, 0.f, padding.x), padding.y));
        if (runtime_info)
        {
            ImGui::SeparatorText("Runtime Information");
            if (ImGui::BeginTable("runtime", 2, table_flags))
            {
                if (!g_graphics && runtime && runtime->get_device())
                    g_graphics.emplace(runtime->get_device());
                info_row("GPU", g_graphics && g_graphics->gpu.front() ? g_graphics->gpu.data() : k_unavailable);
                info_row("GPU Driver", g_graphics ? g_graphics->driver.c_str() : k_unavailable);
                info_row("Graphics API", g_graphics ? g_graphics->api : k_unavailable);
                uint32_t width = 0, height = 0;
                if (runtime)
                    runtime->get_screenshot_width_and_height(&width, &height);
                char resolution[32];
                sprintf_s(resolution, "%u x %u", width, height);
                info_row("Resolution", width && height ? resolution : k_unavailable);
                ImGui::EndTable();
            }
        }
        if (components)
        {
            ImGui::SeparatorText("Components");
            if (ImGui::BeginTable("components", 2, table_flags | ImGuiTableFlags_RowBg))
            {
                ImGui::TableSetupColumn("Component");
                ImGui::TableSetupColumn("Version");
                ImGui::TableHeadersRow();
                static const std::string reshade_version = module_version(reshade::internal::get_reshade_module_handle());
                static const std::string unity_version = module_version(GetModuleHandleW(L"UnityPlayer.dll"));
                info_row(rats::addon::name, rats::addon::version);
                info_row("ReShade", reshade_version.c_str());
                info_row("Unity Player", unity_version.c_str());
                ImGui::EndTable();
            }
        }
        if (about)
        {
            ImGui::SeparatorText("About");
            ImGui::TextWrapped("%s by %s", rats::addon::name, rats::addon::author);
            ImGui::TextWrapped("%s", rats::addon::description);
            ImGui::SeparatorText("Credits & thanks");
            ImGui::TextWrapped("WASD deployment positioning is based on ACK72's THRM-EX.");
        }
        if (risk)
            rats::ui::About("Account risk", k_risk);
        if (links)
        {
            ImGui::SeparatorText("Links");
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
            draw_link_row(k_community_links);
            draw_link_row(k_support_links);
            ImGui::PopStyleVar(2);
        }
        ImGui::PopStyleVar();
        return runtime_info || components || about || risk || links;
    }
}
