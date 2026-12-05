// Run from an isolated build directory, optionally beside the game's older
// msvcp140.dll. The Release probe must use /MT, matching the repository build.
#include <Windows.h>
#include <mutex>
#include <unordered_map>

std::mutex lens_test_mutex;
std::unordered_map<unsigned, unsigned> lens_test_layouts;

int main() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  std::lock_guard lock(lens_test_mutex);
  lens_test_layouts[1] = 16;
  return lens_test_layouts.at(1) == 16 ? 0 : 1;
}
