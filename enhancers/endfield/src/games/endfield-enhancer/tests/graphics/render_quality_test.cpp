#include <array>
#include <cassert>
#include <cstdio>

#include "../../graphics/render_quality.hpp"

int main() {
  std::array<int32_t, 19> settings{};
  endfield::enhancer::RenderQualityOverrides overrides;
  for (size_t i = 0; i < settings.size(); ++i) overrides.Set<int32_t>(settings.data(), i * sizeof(int32_t), 42);
  for (const auto value : settings) assert(value == 42);
  // A game-owned change made during rendering must survive restoration.
  settings[7] = 99;
  assert(overrides.Restore());
  for (size_t i = 0; i < settings.size(); ++i) assert(settings[i] == (i == 7 ? 99 : 0));
  assert(overrides.count == 0);
  assert(overrides.Restore());
  std::puts("Combined quality overrides and ownership-aware restoration passed");
}
