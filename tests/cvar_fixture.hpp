// SPDX-License-Identifier: MIT
#pragma once
#include <imgui.h>
#include <rats/skin.hpp>
#include <Windows.h>
#include <rats/cvars/hotkeys.hpp>
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <locale>
#include <memory>
#include <optional>
#include <unordered_map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Exercise the real key/value store in memory without accessing user files.
#include <rats/ini.hpp>
namespace rats::config {
Ini test_settings;
template<class... Args> void Set(Args&&... args) { test_settings.Set(std::forward<Args>(args)...); }
template<class... Args> bool Get(Args&&... args) { return test_settings.Get(std::forward<Args>(args)...); }
}
namespace console { enum class Kind {Integer,Float,String,Boolean}; }
namespace hotkeys = rats::cvars::hotkeys;
namespace i18n {
const char* Tr(const char* v){return v;}
const char* Label(const char* v){return v;}
const char* Items(const char* v){return v;}
}
constexpr char kCVarWaitingStatus[]="Waiting for runtime";
#include <rats/cvars/settings.inl>
const char* kConfigSection="test";
struct GraphicsControl { std::string key;double value=0;bool enabled=false;uint32_t hotkey=0; };
constexpr size_t kConsoleGraphicsControlBase=0;
std::vector<GraphicsControl> graphics_controls;
#include <rats/cvars/config.inl>
namespace probe { std::recursive_mutex callback_mutex; }
constexpr int kGraphicsHotkeyBase=10000;
hotkeys::Bindings GameHotkeys(){return {{-1,0x141,"Hide UI"},{20000,0x141,"FPS limit"}};}
void SetControlHotkey(int id,uint32_t chord){graphics_controls.at(id-kGraphicsHotkeyBase).hotkey=chord;}
void ApplyGraphicsControl(size_t index,bool save_cvars){
    console_graphics_settings.at(index).enabled=graphics_controls.at(index).enabled;
    ApplyLinkedCVars(index);
    if(save_cvars)SaveCVars();
}
void ResetGraphicsControl(size_t){}
#include <rats/cvars/hotkey_widgets.inl>
void DrawPresetDescription(size_t){}
#include <rats/cvars/share.inl>
