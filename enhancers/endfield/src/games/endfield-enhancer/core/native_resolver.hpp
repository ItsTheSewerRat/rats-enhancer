#pragma once
#include <algorithm>
#include <array>
#include <span>
#include "../compatibility/compatibility.hpp"

namespace endfield::native_resolver {
template <size_t Size>
struct BytePattern {
  std::array<uint8_t, Size> bytes{}, mask{};
  bool Matches(std::span<const uint8_t> candidate) const {
    if (candidate.size() < Size) return false;
    for (size_t i = 0; i < Size; ++i)
      if ((candidate[i] & mask[i]) != (bytes[i] & mask[i])) return false;
    return true;
  }
};
template <size_t N>
consteval auto Pattern(const char (&bytes)[N], const char (&mask)[N]) {
  static_assert(N > 1 && N % 2 == 1);
  BytePattern<(N - 1) / 2> result;
  const auto digit = [](char c) -> uint8_t {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    throw "Invalid instruction contract";
  };
  for (size_t i = 0; i < result.bytes.size(); ++i) {
    result.bytes[i] = digit(bytes[i * 2]) * 16 + digit(bytes[i * 2 + 1]);
    result.mask[i] = digit(mask[i * 2]) * 16 + digit(mask[i * 2 + 1]);
  }
  return result;
}
// The same matcher is exercised against synthetic images and offline PE data.
// A second match always invalidates the result; addresses are never guessed.
template <size_t N>
bool Search(std::span<const uint8_t> bytes, const BytePattern<N>& pattern, const uint8_t** match) {
  size_t anchor = 0, length = 0;
  for (size_t i = 0; i < N;) {
    if (pattern.mask[i] != 255) {
      ++i;
      continue;
    }
    const size_t begin = i;
    while (i < N && pattern.mask[i] == 255) ++i;
    if (i - begin > length) {
      anchor = begin;
      length = i - begin;
    }
  }
  if (length < 4) return false;
  auto next = bytes.begin();
  while (next != bytes.end()) {
    auto found = std::search(next, bytes.end(), pattern.bytes.begin() + anchor, pattern.bytes.begin() + anchor + length);
    if (found == bytes.end()) break;
    const size_t offset = static_cast<size_t>(found - bytes.begin());
    next = found + 1;
    if (offset < anchor || offset - anchor > bytes.size() || N > bytes.size() - (offset - anchor)) continue;
    const auto candidate = bytes.subspan(offset - anchor, N);
    if (!pattern.Matches(candidate)) continue;
    if (*match) return false;
    *match = candidate.data();
  }
  return true;
}
template <size_t N>
void* FindUnique(HMODULE module, const BytePattern<N>& pattern) {
  const auto image = compatibility::LoadedImage(module);
  const auto* header = image.Header();
  if (!header) return nullptr;
  const uint8_t* match = nullptr;
  const auto* sections = IMAGE_FIRST_SECTION(header);
  for (size_t i = 0; i < header->FileHeader.NumberOfSections; ++i) {
    const auto& section = sections[i];
    if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE) || !section.Misc.VirtualSize) continue;
    auto bytes = image.bytes.subspan(section.VirtualAddress, section.Misc.VirtualSize);
    for (size_t offset = 0; offset < bytes.size();) {
      MEMORY_BASIC_INFORMATION region{};
      if (VirtualQuery(bytes.data() + offset, &region, sizeof(region)) != sizeof(region)
          || region.AllocationBase != module || region.State != MEM_COMMIT
          || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))
          || !(region.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return nullptr;
      const size_t available = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize
                               - reinterpret_cast<uintptr_t>(bytes.data() + offset);
      if (!available) return nullptr;
      offset += std::min(available, bytes.size() - offset);
    }
    if (!Search(bytes, pattern, &match)) return nullptr;
  }
  return const_cast<uint8_t*>(match);
}
}  // namespace endfield::native_resolver
