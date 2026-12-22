#pragma once

#include <filesystem>
#include <fstream>
#include "fps_state.hpp"
#include "../core/enhancer.hpp"

namespace endfield::fps {
inline float enabled = 0.f;
inline std::atomic_bool blocked = false;
inline Override vsync{0}, rate{9999};
inline enhancer::detail::Il2CppMethod get_rate, set_rate, get_sync, set_sync;

// Identify this process's log even if another instance owns ReShade.log.
// After startup, only parse complete lines appended since the previous check.
inline bool RendererRegistered() {
  static std::filesystem::path path;
  static SessionLog session;
  const auto& registrations = session.registrations;
  static bool searched = false;
  if (searched && path.empty()) return RendererAddon() != nullptr;
  const bool initial = !searched;
  searched = true;
  std::string marker;
  if (initial) {
    marker = "Endfield FPS control check " + std::to_string(GetCurrentProcessId()) + "/" + std::to_string(GetTickCount64());
    reshade::log::message(reshade::log::level::info, marker.c_str());
    size_t size = 0;
    reshade::get_reshade_base_path(nullptr, &size);
    std::u8string base(size, u8'\0');
    reshade::get_reshade_base_path(reinterpret_cast<char*>(base.data()), &size);
    base.resize(size);
    path = std::filesystem::path(base) / L"ReShade.log";
  }
  for (int i = 0; i <= (initial ? 10 : 0); ++i) {
    if (i) path.replace_extension(L".log" + std::to_wstring(i));
    std::ifstream log(path, std::ios::binary);
    if (session.Read(log, marker)) return registrations.production || registrations.debug;
  }
  if (initial) path.clear();
  return registrations.production || registrations.debug || RendererAddon() != nullptr;
}

inline void Update(bool unlock) {
  using namespace enhancer::detail;
  if (!unlock && !rate.original && !vsync.original) return;
  if (!compatibility::Require(compatibility::Feature::FrameRate) || !ResolveApi()) return;
  if (!get_rate || !set_rate || !get_sync || !set_sync) {
    const auto image = FindImage("UnityEngine.CoreModule");
    if (!image) return;
    get_rate = FindMethod(image, "UnityEngine", "Application", "get_targetFrameRate", 0);
    set_rate = FindMethod(image, "UnityEngine", "Application", "set_targetFrameRate", 1);
    get_sync = FindMethod(image, "UnityEngine", "QualitySettings", "get_vSyncCount", 0);
    set_sync = FindMethod(image, "UnityEngine", "QualitySettings", "set_vSyncCount", 1);
    if (!get_rate || !set_rate || !get_sync || !set_sync) {
      compatibility::Reject(compatibility::Feature::FrameRate, "Unity frame rate controls unavailable");
      return;
    }
    compatibility::Activated(compatibility::Feature::FrameRate, true);
  }
  int fps = 0, sync = 0;
  if (!ReadInt(get_rate, &fps) || !ReadInt(get_sync, &sync)) return;
  const auto write_sync = [](int value) { return WriteInt(set_sync, value); };
  const auto write_rate = [](int value) { return WriteInt(set_rate, value); };
  if (!unlock) {
    rate.Update(fps, false, write_rate);
    vsync.Update(sync, false, write_sync);
  } else if (vsync.Update(sync, true, write_sync) && !rate.Update(fps, true, write_rate)) {
    vsync.Update(0, false, write_sync);
  }
}

inline void OnPresent() {
  static std::mutex mutex;
  const std::lock_guard lock(mutex);
  static ULONGLONG next = 0;
  static bool requested = false;
  const auto now = GetTickCount64();
  if (now < next && requested == (enabled >= .5f)) return;
  next = now + 1000;
  requested = enabled >= .5f;
  blocked = RendererRegistered();
  Update(requested && !blocked.load());
}
}  // namespace endfield::fps
