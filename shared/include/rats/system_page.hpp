// SPDX-License-Identifier: MIT
#pragma once
#include <string>
#include <string_view>
#include <windows.h>
namespace reshade::api { struct effect_runtime; }

namespace rats::ui {
// Row callbacks execute inside the relevant two-column table.
struct SystemExtensions {
    const char* (*translate)(const char*) = nullptr;
    bool (*matches)(std::string_view, std::string_view) = nullptr;
    void (*runtime_rows)(reshade::api::effect_runtime*) = nullptr;
    void (*component_rows)() = nullptr;
    void (*credit_rows)() = nullptr;
    void (*after_runtime)() = nullptr;
    void (*after_about)() = nullptr;
    const char* runtime_search = "";
    const char* after_runtime_search = "";
    const char* credit_search = "";
};
void CopyableRow(const char* label, const char* value, const char* help = nullptr);
std::string LoadedVersion(HMODULE module);
bool SystemPage(reshade::api::effect_runtime* runtime, const char* search, const SystemExtensions& extra = {});
void BaseOverlay(reshade::api::effect_runtime* runtime);
void RegisterSystemEvents();
void UnregisterSystemEvents();
}
