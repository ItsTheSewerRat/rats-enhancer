#define NOMINMAX
#include <cassert>
#include <iostream>
#include "../../core/native_resolver.hpp"
int main() {
  using namespace endfield;
  using compatibility::Feature;
  compatibility::Environment env{};
  assert(!compatibility::Require(Feature::Tracker, env));
  assert(compatibility::Allowed(Feature::Tracker));  // Missing dependency is retryable.
  env.game = env.unity = true;
  assert(compatibility::Require(Feature::Tracker, env));
  assert(compatibility::Require(Feature::UtilityWheel, env));
  assert(!compatibility::Missing(Feature::Ssr, env));
  compatibility::Reject(Feature::UtilityWheel, "test script failure");
  assert(!compatibility::Allowed(Feature::UtilityWheel));
  assert(compatibility::Allowed(Feature::Tracker));
  assert(compatibility::Allowed(Feature::LuaBridge));
  compatibility::Reject(Feature::LuaBridge, "test bridge failure");
  assert(!compatibility::Allowed(Feature::Tracker));
  assert(compatibility::Allowed(Feature::Ssr));
  assert(!compatibility::ExecutableTarget(nullptr, nullptr));
  assert(!compatibility::ExecutableTarget(GetModuleHandleW(nullptr), &env));
  assert(compatibility::ExecutableTarget(GetModuleHandleW(nullptr), reinterpret_cast<void*>(&main)));
  constexpr auto pattern = native_resolver::Pattern("aabbccdd0011", "ffffffff00ff");
  std::array<uint8_t, 16> bytes{0xaa, 0xbb, 0xcc, 0xdd, 0xfe, 0x11};
  const uint8_t* match = nullptr;
  assert(native_resolver::Search(bytes, pattern, &match) && match == bytes.data());
  match = nullptr;
  bytes[0] = 0;
  assert(native_resolver::Search(bytes, pattern, &match) && !match);
  bytes[0] = 0xaa;
  std::copy_n(bytes.begin(), 6, bytes.begin() + 8);
  assert(!native_resolver::Search(bytes, pattern, &match));  // Never accept duplicates.
  match = nullptr;
  assert(native_resolver::Search(std::span(bytes).first(5), pattern, &match) && !match);
  constexpr auto weak = native_resolver::Pattern("aabbccdd", "ff000000");
  assert(!native_resolver::Search(bytes, weak, &match));
  std::cout << "Passed dependency isolation, executable bounds and unique native patterns\n";
}
