#pragma once

#include <Windows.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace endfield::compatibility {

// A mapped PE image, never a raw file. Also used by the offline tests, which map
// reference DLLs as ordinary data and never load or execute them.
struct Image {
  std::span<const uint8_t> bytes;
  uint64_t loaded_base = 0;

  bool Contains(size_t offset, size_t length) const {
    return offset <= bytes.size() && length <= bytes.size() - offset;
  }
  const IMAGE_NT_HEADERS64* Header() const {
    if (!Contains(0, sizeof(IMAGE_DOS_HEADER))) return nullptr;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < sizeof(IMAGE_DOS_HEADER)
        || !Contains(dos->e_lfanew, sizeof(IMAGE_NT_HEADERS64))) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64
        || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC
        || nt->FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64)
        || !nt->FileHeader.NumberOfSections || nt->FileHeader.NumberOfSections > 96
        || nt->OptionalHeader.SizeOfImage != bytes.size()
        || nt->OptionalHeader.NumberOfRvaAndSizes != IMAGE_NUMBEROF_DIRECTORY_ENTRIES
        || !Contains(dos->e_lfanew + sizeof(*nt), nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER))) return nullptr;
    const auto* sections = IMAGE_FIRST_SECTION(nt);
    for (size_t i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
      const auto& section = sections[i];
      if (!Contains(section.VirtualAddress, section.Misc.VirtualSize)) return nullptr;
      for (size_t j = 0; j < i; ++j)
        if (section.Misc.VirtualSize && sections[j].Misc.VirtualSize
            && section.VirtualAddress < uint64_t(sections[j].VirtualAddress) + sections[j].Misc.VirtualSize
            && sections[j].VirtualAddress < uint64_t(section.VirtualAddress) + section.Misc.VirtualSize) return nullptr;
    }
    return nt;
  }
  bool Executable(size_t rva, size_t size) const {
    const auto* nt = Header();
    if (!nt || !size || !Contains(rva, size)) return false;
    const auto* sections = IMAGE_FIRST_SECTION(nt);
    for (size_t i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
      const auto& s = sections[i];
      if ((s.Characteristics & IMAGE_SCN_MEM_EXECUTE) && rva >= s.VirtualAddress
          && rva - s.VirtualAddress <= s.Misc.VirtualSize
          && size <= s.Misc.VirtualSize - (rva - s.VirtualAddress)) return true;
    }
    return false;
  }
};
}  // namespace endfield::compatibility
