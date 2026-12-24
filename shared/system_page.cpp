// SPDX-License-Identifier: MIT
#ifndef ImTextureID
#define ImTextureID ImU64
#endif
#include <imgui.h>
#include <reshade.hpp>
#include <rats/page_menu.hpp>
#include <rats/skin_color.hpp>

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

namespace rats::ui {
namespace api = reshade::api;

static const char* api_name(api::device_api value) {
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

static std::string format_name(api::format value) {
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

static const char* color_space_name(api::color_space value) {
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
    std::string vendor_driver;
    api::color_space color_space = api::color_space::unknown;
};

// ReShade normalizes NVIDIA's release number on both Vulkan and DirectX.
// AMD and Intel retain their complete adapter-specific driver package version;
// their Vulkan version encoding must not be interpreted as NVIDIA's scheme.
inline std::string FormatDriverVersion(uint32_t vendor, uint64_t windows_version, uint32_t nvidia_version = 0) {
  const char* name = vendor == 0x10de ? "NVIDIA " : vendor == 0x1002 ? "AMD "
                                                : vendor == 0x8086   ? "Intel "
                                                                     : "";
  char text[96];
  if (vendor == 0x10de) {
    if (!nvidia_version && windows_version)
      nvidia_version = ((windows_version >> 16) & 0xffff) % 10 * 10000 + (windows_version & 0xffff);
    if (nvidia_version) {
      std::snprintf(text, sizeof(text), "%s%u.%02u", name, nvidia_version / 100, nvidia_version % 100);
      return text;
    }
  }
  if (!windows_version) return std::string(name) + "Unavailable";
  std::snprintf(text, sizeof(text), "%s%u.%u.%u.%u", name,
                unsigned((windows_version >> 48) & 0xffff), unsigned((windows_version >> 32) & 0xffff),
                unsigned((windows_version >> 16) & 0xffff), unsigned(windows_version & 0xffff));
  return text;
}

static RuntimeInfo read_adapter(api::device* device) {
    RuntimeInfo info;
    if (!device) return info;
    device->get_property(api::device_properties::description, info.gpu);
    info.gpu[sizeof(info.gpu) - 1] = '\0';

    uint32_t vendor = 0, reported = 0;
    device->get_property(api::device_properties::vendor_id, &vendor);
    if (vendor == 0x10de) device->get_property(api::device_properties::driver_version, &reported);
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
    info.vendor_driver = FormatDriverVersion(vendor, static_cast<uint64_t>(version.QuadPart), reported);
    return info;
}

// The ReShade runtime exposes the native handle of its own swapchain.
static std::mutex outputs_mutex;
static std::unordered_map<uint64_t, RuntimeInfo> outputs;

static void on_init_swapchain(api::swapchain* chain, bool) {
    auto info = read_adapter(chain->get_device());
    info.color_space = chain->get_color_space();
    std::lock_guard lock(outputs_mutex);
    outputs.insert_or_assign(chain->get_native(), info);
}

static void on_destroy_swapchain(api::swapchain* chain, bool) {
    std::lock_guard lock(outputs_mutex);
    outputs.erase(chain->get_native());
}

skin::OverlayOutput skin::ReadOverlayOutput(api::effect_runtime* runtime) {
    const auto chain = runtime->get_native();
    api::color_space space = api::color_space::unknown;
    {
        const std::lock_guard lock(outputs_mutex);
        if (const auto it = outputs.find(chain); it != outputs.end()) space = it->second.color_space;
    }
    uint32_t override_space = 0;
    float brightness = 203.f;
    reshade::get_config_value(runtime, "STYLE", "HdrOverlayOverwriteColorSpaceTo", override_space);
    reshade::get_config_value(runtime, "STYLE", "HdrOverlayBrightness", brightness);
    return OverlayOutput::Resolve(space, override_space, brightness);
}

void CopyableRow(const char* label, const char* value, const char* help) {
    ImGui::TableNextRow();
    for (const char* text : {label, value}) {
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", text);
        CopyOnClick(label, value, help);
    }
}

static void draw_runtime(api::effect_runtime* runtime, const SystemExtensions& extra, const char* reshade_version) {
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

    uint32_t width = 0, height = 0;
    runtime->get_screenshot_width_and_height(&width, &height);
    char dimensions[32];
    std::snprintf(dimensions, sizeof(dimensions), "%u x %u", width, height);
    const auto count = runtime->get_back_buffer_count();
    const auto buffer = count ? runtime->get_current_back_buffer() : api::resource{};
    const auto format = buffer.handle ? format_name(runtime->get_device()->get_resource_desc(buffer).texture.format) : "Unavailable";
    const auto buffers = std::to_string(count);
    const RuntimeOverview data{
        api_name(runtime->get_device()->get_api()), info.gpu[0] ? info.gpu : "Unavailable",
        !info.vendor_driver.empty() && info.vendor_driver.find("Unavailable") == std::string::npos ? info.vendor_driver.c_str() : nullptr,
        info.driver[0] ? info.driver : "Unavailable", width && height ? dimensions : "Unavailable",
        format.c_str(), buffers.c_str(), color_space_name(info.color_space), reshade_version
    };
    if (extra.overview) return extra.overview(data);

    if (!ImGui::BeginTable("runtime", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) return;
    ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, .55f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, .45f);
    const auto tr = [&](const char* text) { return extra.translate ? extra.translate(text) : text; };
    CopyableRow(tr("Graphics API"), data.api);
    CopyableRow(tr("GPU"), data.gpu);
    if (data.driver) CopyableRow(tr("GPU Driver"), data.driver);
    CopyableRow(tr("Windows GPU driver"), data.windows_driver);
    CopyableRow(tr("Backbuffer size"), data.dimensions);
    CopyableRow(tr("Backbuffer format"), data.format);
    CopyableRow(tr("Backbuffer count"), data.count);
    CopyableRow(tr("Output color space"), data.color_space);

    if (extra.runtime_rows) extra.runtime_rows(runtime);
    ImGui::EndTable();
}

std::string LoadedVersion(HMODULE module) {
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

static void draw_components(const SystemExtensions& extra, const char* reshade_version) {
    if (!ImGui::BeginTable("modules", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) return;
    ImGui::TableSetupColumn(extra.translate ? extra.translate("Component") : "Component", ImGuiTableColumnFlags_WidthStretch, .55f);
    ImGui::TableSetupColumn(extra.translate ? extra.translate("Version") : "Version", ImGuiTableColumnFlags_WidthStretch, .45f);
    ImGui::TableHeadersRow();
    CopyableRow(rats::addon::name, rats::addon::version);
    CopyableRow("ReShade", reshade_version);
    if (extra.component_rows) extra.component_rows();
    ImGui::EndTable();
}

static void draw_links(const SystemExtensions& extra) {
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
        const int count = std::min(extra.overview ? std::clamp(int(available / (10.f * ImGui::GetFontSize())), 1, 5) : 3, 5 - first);
        const float width = std::max(1.f, (available - gap * (count - 1)) / count);
        for (int i = 0; i < count; ++i) {
            if (i) ImGui::SameLine();
            const auto& link = links[first + i];
            for (auto color : {ImGuiCol_Border, ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive})
                ImGui::PushStyleColor(color, rats::ui::TintColor(color, link.color));
            if (rats::ui::skin::Button(extra.translate ? extra.translate(link.label) : link.label, {width, ImGui::GetFrameHeight() + 12.f}))
                ShellExecuteA(nullptr, "open", link.url, nullptr, nullptr, SW_SHOWNORMAL);
            ImGui::PopStyleColor(4);
        }
        first += count;
    }
    ImGui::PopStyleVar(2);
}

static bool matches(std::string_view text, std::string_view filter) {
    return filter.empty() || std::search(text.begin(), text.end(), filter.begin(), filter.end(),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != text.end();
}

bool SystemPage(api::effect_runtime* runtime, const char* search, const SystemExtensions& extra) {
    const auto tr = [&](const char* text) { return extra.translate ? extra.translate(text) : text; };
    const auto match = extra.matches ? extra.matches : matches;
    const bool system = match("System Runtime Information Graphics API GPU Windows driver backbuffer size resolution format count output color space HDR SDR Component Version ReShade", search) || match(extra.runtime_search, search);
    const bool about = match("About Enhancer ItsTheSewerRat Credits thanks ShortFuse RenoDX Account risk", search) || match(addon::name, search) || match(extra.credit_search, search);
    const bool links = match("Links Discord GitHub More Mods Ko-fi Rat ShortFuse Support", search);
    if (system) {
        rats::ui::skin::SeparatorText(tr("Runtime Information"));
        static const std::string reshade_version = LoadedVersion(reshade::internal::get_reshade_module_handle());
        draw_runtime(runtime, extra, reshade_version.c_str());
        if (!extra.overview || !runtime || !runtime->get_device()) draw_components(extra, reshade_version.c_str());
    }
    const bool after_runtime = extra.after_runtime && match(extra.after_runtime_search, search);
    if (after_runtime) extra.after_runtime();
    if (about) {
        rats::ui::skin::SeparatorText(tr("About"));
        static const std::string byline = std::string(addon::name) + " by " + addon::author;
        if (extra.credits) extra.credits(tr(byline.c_str()));
        else {
            ImGui::TextWrapped("%s", tr(byline.c_str()));
            rats::ui::skin::SeparatorText(tr("Credits & thanks"));
            if (ImGui::BeginTable("credits", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings)) {
                ImGui::TableSetupColumn("Contributor", ImGuiTableColumnFlags_WidthStretch, .55f);
                ImGui::TableSetupColumn("Contribution", ImGuiTableColumnFlags_WidthStretch, .45f);
                CopyableRow("ShortFuse", "RenoDX");
                if (extra.credit_rows) extra.credit_rows();
                ImGui::EndTable();
            }
            ImGui::Spacing();
            ImGui::Separator();
        }
        if (extra.notice) extra.notice(tr("Account risk"), tr(risk_text));
        else rats::ui::About(tr("Account risk"), tr(risk_text));
        if (extra.after_about) extra.after_about();
    }
    if (links) {
        rats::ui::skin::SeparatorText(tr("Links"));
        draw_links(extra);
    }
    return system || after_runtime || about || links;
}

void BaseOverlay(api::effect_runtime* runtime) {
    static PageMenu menu;
    menu.Draw(runtime, std::array<GamePage, 0>{});
}

void RegisterSystemEvents() {
    reshade::register_event<reshade::addon_event::init_swapchain>(on_init_swapchain);
    reshade::register_event<reshade::addon_event::destroy_swapchain>(on_destroy_swapchain);
}
void UnregisterSystemEvents() {
    reshade::unregister_event<reshade::addon_event::destroy_swapchain>(on_destroy_swapchain);
    reshade::unregister_event<reshade::addon_event::init_swapchain>(on_init_swapchain);
}
} // namespace rats::ui
