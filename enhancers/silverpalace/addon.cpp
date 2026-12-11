// SPDX-License-Identifier: MIT
#include <imgui.h>
#include <reshade.hpp>
#include <rats/overlay.hpp>

#include <dxgi1_4.h>
#include <shellapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace {
namespace api = reshade::api;

const char* api_name(api::device_api value) {
    switch (value) {
    case api::device_api::d3d9: return "Direct3D 9";
    case api::device_api::d3d10: return "Direct3D 10";
    case api::device_api::d3d11: return "Direct3D 11";
    case api::device_api::d3d12: return "Direct3D 12";
    case api::device_api::opengl: return "OpenGL";
    case api::device_api::vulkan: return "Vulkan";
    default: return "Unknown";
    }
}

std::string format_name(api::format value) {
    switch (value) {
    case api::format::unknown: return "Unknown";
    case api::format::r8g8b8a8_unorm: return "R8G8B8A8_UNORM";
    case api::format::r8g8b8a8_unorm_srgb: return "R8G8B8A8_UNORM_SRGB";
    case api::format::r8g8b8a8_typeless: return "R8G8B8A8_TYPELESS";
    case api::format::b8g8r8a8_unorm: return "B8G8R8A8_UNORM";
    case api::format::b8g8r8a8_unorm_srgb: return "B8G8R8A8_UNORM_SRGB";
    case api::format::b8g8r8a8_typeless: return "B8G8R8A8_TYPELESS";
    case api::format::r10g10b10a2_unorm: return "R10G10B10A2_UNORM";
    case api::format::r16g16b16a16_float: return "R16G16B16A16_FLOAT";
    default: return "Format ID " + std::to_string(static_cast<uint32_t>(value));
    }
}

const char* color_space_name(api::color_space value) {
    switch (value) {
    case api::color_space::srgb: return "sRGB / BT.709";
    case api::color_space::scrgb: return "scRGB (linear)";
    case api::color_space::hdr10_pq: return "HDR10 (PQ / BT.2020)";
    case api::color_space::hdr10_hlg: return "HLG / BT.2020";
    default: return "Unknown";
    }
}

struct RuntimeInfo {
    // The D3D12 backend converts a 128-character DXGI name to UTF-8.
    char gpu[512] = {};
    char driver[32] = {};
    api::color_space color_space = api::color_space::unknown;
};

RuntimeInfo read_adapter(api::device* device) {
    RuntimeInfo info;
    if (!device) return info;
    device->get_property(api::device_properties::description, info.gpu);
    info.gpu[sizeof(info.gpu) - 1] = '\0';

    LUID luid{};
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    LARGE_INTEGER version{};
    if (device->get_property(api::device_properties::adapter_luid, &luid)
        && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))
        && SUCCEEDED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter)))
        && SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version))
        && version.QuadPart != 0) {
        std::snprintf(info.driver, sizeof(info.driver), "%u.%u.%u.%u",
            unsigned(HIWORD(version.HighPart)), unsigned(LOWORD(version.HighPart)),
            unsigned(HIWORD(version.LowPart)), unsigned(LOWORD(version.LowPart)));
    }
    return info;
}

// The ReShade runtime exposes the native handle of its own swapchain.
std::mutex outputs_mutex;
std::unordered_map<uint64_t, RuntimeInfo> outputs;

void on_init_swapchain(api::swapchain* chain, bool) {
    auto info = read_adapter(chain->get_device());
    info.color_space = chain->get_color_space();
    std::lock_guard lock(outputs_mutex);
    outputs.insert_or_assign(chain->get_native(), info);
}

void on_destroy_swapchain(api::swapchain* chain, bool) {
    std::lock_guard lock(outputs_mutex);
    outputs.erase(chain->get_native());
}

void draw_copyable_row(const char* label, const char* value) {
    ImGui::TableNextRow();
    for (const char* text : {label, value}) {
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", text);
        if (ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("Click to copy");
            if (ImGui::IsItemClicked()) ImGui::SetClipboardText(value);
        }
    }
}

void draw_runtime(api::effect_runtime* runtime) {
    if (!runtime || !runtime->get_device()) {
        ImGui::TextDisabled("Runtime information unavailable");
        return;
    }
    RuntimeInfo info;
    {
        const uint64_t chain = runtime->get_native();
        std::unique_lock lock(outputs_mutex);
        auto it = outputs.find(chain);
        if (it == outputs.end()) {
            lock.unlock();
            const auto adapter = read_adapter(runtime->get_device());
            lock.lock();
            it = outputs.try_emplace(chain, adapter).first;
        }
        info = it->second;
    }

    if (!ImGui::BeginTable("runtime", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) return;
    ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, .55f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, .45f);
    draw_copyable_row("Graphics API", api_name(runtime->get_device()->get_api()));
    draw_copyable_row("GPU", info.gpu[0] ? info.gpu : "Unavailable");
    draw_copyable_row("Windows GPU driver", info.driver[0] ? info.driver : "Unavailable");
    uint32_t width = 0, height = 0;
    runtime->get_screenshot_width_and_height(&width, &height);
    char dimensions[32];
    std::snprintf(dimensions, sizeof(dimensions), "%u x %u", width, height);
    draw_copyable_row("Backbuffer size", width && height ? dimensions : "Unavailable");
    const auto count = runtime->get_back_buffer_count();
    const auto buffer = count ? runtime->get_current_back_buffer() : api::resource{};
    draw_copyable_row("Backbuffer format", buffer.handle ? format_name(runtime->get_device()->get_resource_desc(buffer).texture.format).c_str() : "Unavailable");
    draw_copyable_row("Backbuffer count", std::to_string(count).c_str());
    draw_copyable_row("Output color space", color_space_name(info.color_space));

    ImGui::EndTable();
}

inline std::string LoadedVersion(HMODULE module) {
  if (module == nullptr) return "Not loaded";
  const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(VS_VERSION_INFO), MAKEINTRESOURCEW(16));
  if (resource == nullptr) return "Loaded (version unavailable)";
  const DWORD size = SizeofResource(module, resource);
  const auto* bytes = static_cast<const unsigned char*>(LockResource(LoadResource(module, resource)));
  constexpr wchar_t key[] = L"VS_VERSION_INFO";
  constexpr size_t value_offset = (6 + sizeof(key) + 3) & ~size_t(3);
  if (bytes == nullptr || size < value_offset + sizeof(VS_FIXEDFILEINFO)) return "Loaded (version unavailable)";
  std::array<WORD, 3> header;
  std::memcpy(header.data(), bytes, sizeof(header));
  if (header[0] > size || header[0] < value_offset + sizeof(VS_FIXEDFILEINFO)
      || header[1] < sizeof(VS_FIXEDFILEINFO) || header[2] != 0
      || std::memcmp(bytes + 6, key, sizeof(key)) != 0) return "Loaded (version unavailable)";
  VS_FIXEDFILEINFO version;
  std::memcpy(&version, bytes + value_offset, sizeof(version));
  if (version.dwSignature != VS_FFI_SIGNATURE) return "Loaded (version unavailable)";
  return std::to_string(HIWORD(version.dwFileVersionMS)) + "."
         + std::to_string(LOWORD(version.dwFileVersionMS)) + "."
         + std::to_string(HIWORD(version.dwFileVersionLS)) + "."
         + std::to_string(LOWORD(version.dwFileVersionLS));
}

void draw_components() {
    if (!ImGui::BeginTable("modules", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) return;
    ImGui::TableSetupColumn("Component", ImGuiTableColumnFlags_WidthStretch, .55f);
    ImGui::TableSetupColumn("Version", ImGuiTableColumnFlags_WidthStretch, .45f);
    ImGui::TableHeadersRow();
    static const std::string reshade_version = LoadedVersion(reshade::internal::get_reshade_module_handle());
    draw_copyable_row(rats::addon::name, rats::addon::version);
    draw_copyable_row("ReShade", reshade_version.c_str());
    ImGui::EndTable();
}

void draw_links() {
    struct Link { const char* label; const char* url; unsigned color; };
    static constexpr Link links[] = {
        {"Discord", "https://discord.com/invite/renodx", 0x5865F2},
        {"GitHub", "https://github.com/ItsTheSewerRat/rats-enhancer", 0x2B3137},
        {"More Mods", "https://github.com/clshortfuse/renodx/wiki/Mods", 0x2B3137},
        {"Ko-fi Rat", "https://ko-fi.com/itsarat", 0xFF5A16},
        {"Ko-fi ShortFuse", "https://ko-fi.com/shortfuse", 0xFF5A16},
    };
    const float available = ImGui::GetContentRegionAvail().x;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
    for (int first = 0; first < 5;) {
        const int count = std::min(3, 5 - first);
        const float width = std::max(1.f, (available - gap * (count - 1)) / count);
        for (int i = 0; i < count; ++i) {
            if (i) ImGui::SameLine();
            const auto& link = links[first + i];
            for (auto color : {ImGuiCol_Border, ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive})
                ImGui::PushStyleColor(color, rats::ui::TintColor(color, link.color));
            if (ImGui::Button(link.label, {width, ImGui::GetFrameHeight() + 12.f}))
                ShellExecuteA(nullptr, "open", link.url, nullptr, nullptr, SW_SHOWNORMAL);
            ImGui::PopStyleColor(4);
        }
        first += count;
    }
    ImGui::PopStyleVar(2);
}

bool matches(std::string_view text, std::string_view filter) {
    return filter.empty() || std::search(text.begin(), text.end(), filter.begin(), filter.end(),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != text.end();
}

void draw_overlay(api::effect_runtime* runtime) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase);
    rats::ui::Frame frame;
    static int page = 0;
    static char search[128] = {};
    static constexpr rats::ui::Page pages[] = {{"System & About", 0xA6B1C2}};
    rats::ui::Navigation(page, search, pages, "Search this page...");
    const bool system = matches("System Runtime Information Graphics API GPU Windows driver backbuffer size resolution format count output color space HDR SDR Component Version Silver Palace Enhancer ReShade", search);
    const bool about = matches("About Silver Palace Enhancer ItsTheSewerRat Credits thanks ShortFuse RenoDX Account risk", search);
    const bool links = matches("Links Discord GitHub More Mods Ko-fi Rat ShortFuse Support", search);
    if (system) {
        ImGui::SeparatorText("Runtime Information");
        draw_runtime(runtime);
        draw_components();
    }
    if (about) {
        ImGui::SeparatorText("About");
        ImGui::TextWrapped("%s by %s", rats::addon::name, rats::addon::author);
        ImGui::SeparatorText("Credits & thanks");
        if (ImGui::BeginTable("credits", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn("Contributor", ImGuiTableColumnFlags_WidthStretch, .55f);
            ImGui::TableSetupColumn("Contribution", ImGuiTableColumnFlags_WidthStretch, .45f);
            draw_copyable_row("ShortFuse", "RenoDX");
            ImGui::EndTable();
        }
        ImGui::Spacing();
        ImGui::Separator();
        rats::ui::About();
    }
    if (links) {
        ImGui::SeparatorText("Links");
        draw_links();
    }
    if (!system && !about && !links) ImGui::TextDisabled("No matching information");
    ImGui::PopFont();
}
} // namespace

namespace rats::game {
void attach(HMODULE) {
    reshade::register_event<reshade::addon_event::init_swapchain>(on_init_swapchain);
    reshade::register_event<reshade::addon_event::destroy_swapchain>(on_destroy_swapchain);
    reshade::register_overlay(addon::name, draw_overlay);
}

void detach(HMODULE) {
    reshade::unregister_overlay(addon::name, draw_overlay);
    reshade::unregister_event<reshade::addon_event::destroy_swapchain>(on_destroy_swapchain);
    reshade::unregister_event<reshade::addon_event::init_swapchain>(on_init_swapchain);
}
} // namespace rats::game

#include <rats/entry.hpp>
