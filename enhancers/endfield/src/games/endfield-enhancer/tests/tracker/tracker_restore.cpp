#define NOMINMAX
#include "../../tracker/tracker.hpp"
#include <cassert>

extern "C" __declspec(dllexport) const char* const NAME = "Activity Record restore tests";
static std::map<std::string, std::string> config;
extern "C" __declspec(dllexport) bool ReShadeGetConfigValue(
    void*, reshade::api::effect_runtime*, const char* section, const char* key, char* value, size_t* size) {
  const auto found = config.find(std::string(section) + ":" + key);
  if (found == config.end()) return false;
  if (value && *size > found->second.size()) memcpy(value, found->second.c_str(), found->second.size() + 1);
  *size = found->second.size();
  return true;
}
extern "C" __declspec(dllexport) void ReShadeSetConfigValue(
    void*, reshade::api::effect_runtime*, const char* section, const char* key, const char* value) {
  config[std::string(section) + ":" + key] = value;
}

int main() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  using namespace endfield::tracker;
  Snapshot source{.account="restore-test", .server_time=100, .daily_reset=1000, .weekly_reset=2000};
  Row trial{.group="swordmancy", .id="daily", .current=3, .target=3};
  source.rows = {trial};
  source.received = GetTickCount64();
  snapshot = std::make_shared<Snapshot>(source);
  UpdateProgress();
  assert(DisplayCurrent(trial) == 3);
  assert(HudRowHidden(trial, source, {}));

  // A restarted collector has no live clears, but the persisted daily result survives.
  progress.clear();
  progress_account.clear();
  trial.current = 0;
  source.rows = {trial};
  snapshot = std::make_shared<Snapshot>(source);
  UpdateProgress();
  assert(DisplayCurrent(trial) == 3);
  assert(HudRowHidden(trial, source, {}));
  assert(!HudRowHidden(trial, source, {.hide_complete=false}));

  Row growth{.group="growth", .id="room:1", .target=1, .state=5, .next_time=1500};
  progress[PreferenceKey(growth)] = {.reset=1000, .eligible=true, .complete=true, .observed=true};
  assert(HudRowHidden(growth, source, {}));
  assert(!HudRowHidden(growth, source, {.hide_complete=false}));
  progress[PreferenceKey(growth)].complete = false;
  assert(!HudRowHidden(growth, source, {}));
  progress[PreferenceKey(growth)].complete = true;
  progress[PreferenceKey(growth)].reset = 999;
  assert(!HudRowHidden(growth, source, {}));

  // A new daily reset discards the old completion rather than hiding today's trial.
  source.daily_reset = 2000;
  snapshot = std::make_shared<Snapshot>(source);
  UpdateProgress();
  assert(DisplayCurrent(trial) == 0);
  assert(!HudRowHidden(trial, source, {}));
}
