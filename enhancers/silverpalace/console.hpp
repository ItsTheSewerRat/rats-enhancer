// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <bcrypt.h>
#include <intrin.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

namespace silverpalace::console {
enum class Kind {Integer, Float, String, Boolean};
inline constexpr uint32_t priority_mask = 0xff000000;
inline constexpr uint32_t code_priority = 0x0d000000;
inline uintptr_t image = 0, manager = 0;
inline const char* error = "Waiting for the engine";

inline bool Read(uintptr_t address, void* output, size_t count) {
    MEMORY_BASIC_INFORMATION region{};
    if (!address || !VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region))
        || region.State != MEM_COMMIT || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))
        || !(region.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
        || count > region.RegionSize - (address - reinterpret_cast<uintptr_t>(region.BaseAddress))) return false;
    SIZE_T copied = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), output, count, &copied) && copied == count;
}
inline bool Matches(uintptr_t address, std::initializer_list<unsigned char> expected) {
    std::array<unsigned char, 96> actual{};
    return expected.size() <= actual.size() && Read(address, actual.data(), expected.size())
        && std::equal(expected.begin(), expected.end(), actual.begin());
}
inline uintptr_t Slot(uintptr_t object, size_t offset) {
    uintptr_t table = 0, method = 0;
    MEMORY_BASIC_INFORMATION region{};
    if (!Read(object, &table, sizeof(table)) || table < image + 0x9158000 || table >= image + 0xe5e2000
        || !Read(table + offset, &method, sizeof(method)) || method < image + 0x1000 || method >= image + 0x915726c
        || !VirtualQuery(reinterpret_cast<void*>(method), &region, sizeof(region)) || region.State != MEM_COMMIT
        || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))
        || !(region.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return 0;
    return method;
}

// Only file identity work runs on the worker. Live validation uses the overlay
// context that resolved these interfaces in the successful read/write/restore probe.
inline bool Prepare() {
    error = "Unsupported Silver Palace executable";
    wchar_t path[32768]{};
    if (!GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)))) return false;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::array<unsigned char, 32> digest{};
    bool valid = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0
        && BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    std::vector<unsigned char> buffer(1024 * 1024);
    DWORD count = 0;
    while (valid) {
        valid = ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr) != FALSE;
        if (!valid || !count) break;
        valid = BCryptHashData(hash, buffer.data(), count, 0) >= 0;
    }
    if (valid) valid = BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    CloseHandle(file);
    constexpr std::array<unsigned char,32> supported{0x3d,0x43,0x8d,0xcd,0xaa,0xa2,0x88,0xa3,0x65,0xf2,0x22,0x76,0x70,0x6a,0x60,0x41,0x7a,0x51,0xef,0x1d,0xa8,0xf0,0x4c,0x6a,0x75,0xf3,0xe3,0x6a,0xb4,0x47,0x4c,0xba};
    return valid && digest == supported;
}
inline bool ValidateEngine() {
    error = "Live CVars: executable mapping unavailable";
    image = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!Read(image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || dos.e_lfanew > 0x100000
        || !Read(image + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE
        || nt.FileHeader.TimeDateStamp != 0x4d4fde3c || nt.OptionalHeader.SizeOfImage != 0xe5e2000) return false;
    error = "Live CVars: console manager pointer unavailable";
    uintptr_t table = 0;
    if (!Read(image + 0xc4d6dd0, &manager, sizeof(manager)) || !Read(manager, &table, sizeof(table))) return false;
    error = "Live CVars: console manager vtable mismatch";
    if (table != image + 0x91e0070) return false;
    error = "Live CVars: console lookup slot unavailable";
    if (Slot(manager, 0xb8) != image + 0x12b8910) return false;
    error = "Live CVars: engine callback slot unavailable";
    if (Slot(manager, 0x50) != image + 0x12b36c0) return false;
    // Named registration and the verified FEngineLoop::Tick call, rather than a render callback.
    wchar_t name[25]{};
    error = "Live CVars: saturation name unavailable";
    if (!Read(image + 0x96822e8, name, sizeof(name)) || std::wcscmp(name, L"r.Color.OutputSaturation") != 0) return false;
    error = "Live CVars: engine callback instructions unavailable";
    if (!Matches(image + 0x12b36c0, {0x40,0x57,0x48,0x83,0xec,0x20,0x80,0xb9,0x70,0x01,0,0,0,0x48,0x8b,0xf9})) return false;
    error = "Live CVars: console lookup instructions unavailable";
    if (!Matches(image + 0x12b8910, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0xff,0x90,0xc0,0,0,0})) return false;
    error = "Live CVars: engine tick call unavailable";
    if (!Matches(image + 0x45f5746, {0x48,0x8b,0x01,0xff,0x50,0x50})) return false;
    error = "Live CVars: game-thread predicate unavailable";
    if (!Matches(image + 0x12f8510, {0x48,0x83,0xec,0x28,0x80,0x3d,0x59,0xef,0x1f,0x0b,0,0x74,0x2c})) return false;
    error = "Waiting for GameThread";
    return true;
}
inline bool IsGameThread() {
    DWORD index = 0;
    uintptr_t block = 0;
    uint32_t tag = 0;
    return Read(image + 0xcd1c384, &index, sizeof(index)) && index < 4096
        && Read(__readgsqword(0x58) + index * sizeof(uintptr_t), &block, sizeof(block))
        && Read(block + 0xb00, &tag, sizeof(tag)) && tag == 2
        && reinterpret_cast<bool (*)()>(image + 0x12f8510)();
}
inline uintptr_t Find(const wchar_t* name) {
    uintptr_t current = 0;
    if (!Read(image + 0xc4d6dd0, &current, sizeof(current)) || current != manager
        || Slot(manager, 0xb8) != image + 0x12b8910) return 0;
    return reinterpret_cast<uintptr_t (*)(uintptr_t, const wchar_t*)>(image + 0x12b8910)(manager, name);
}
struct Variable { uintptr_t address = 0, table = 0, setter = 0, unsetter = 0, getter = 0; Kind kind = Kind::Float; };
inline bool Bind(uintptr_t address, Variable* out) {
    Variable value;
    value.address = address;
    if (!address || !Read(address, &value.table, sizeof(value.table)) || Slot(address, 0x18) != image + 0x12bb530) return false;
    int types = 0;
    constexpr Kind kinds[]{Kind::Boolean, Kind::Integer, Kind::Float, Kind::String};
    for (size_t i = 0; i < std::size(kinds); ++i) {
        const auto method = Slot(address, 0x38 + 8 * i);
        if (Matches(method, {0xb0,0x01,0xc3})) { value.kind = kinds[i]; ++types; }
        else if (!Matches(method, {0x32,0xc0,0xc3})) return false;
    }
    if (types != 1) return false;
    if (value.kind == Kind::String && !Matches(image + 0x12ed9a0, {0x48,0x85,0xc9,0x74,0x2e,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9})) return false;
    value.setter = Slot(address, 0x88);
    value.unsetter = Slot(address, 0x90);
    value.getter = Slot(address, value.kind == Kind::Boolean ? 0x98 : value.kind == Kind::Integer ? 0xa0 : value.kind == Kind::Float ? 0xa8 : 0xb0);
    if (!value.setter || !value.unsetter || !value.getter) return false;
    *out = value;
    return true;
}
inline bool Validate(const Variable& variable, uint32_t* flags) {
    uintptr_t table = 0;
    return Read(variable.address, &table, sizeof(table)) && table == variable.table
        && Slot(variable.address, 0x88) == variable.setter && Slot(variable.address, 0x90) == variable.unsetter
        && Read(variable.address + 0x18, flags, sizeof(*flags)) && !(*flags & 0x1c);
}
inline bool Utf8(const wchar_t* data, int length, std::string* out) {
    out->clear();
    if (!length) return true;
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data, length, nullptr, 0, nullptr, nullptr);
    if (size <= 0 || size > 65535) return false;
    out->resize(size);
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data, length, out->data(), size, nullptr, nullptr) == size;
}
inline bool ReadValue(const Variable& variable, double* value, uint32_t* flags) {
    if (!Validate(variable, flags)) return false;
    if (variable.kind == Kind::Float) *value = reinterpret_cast<float (*)(uintptr_t)>(variable.getter)(variable.address);
    else if (variable.kind == Kind::Integer) *value = reinterpret_cast<int (*)(uintptr_t)>(variable.getter)(variable.address);
    else if (variable.kind == Kind::Boolean) *value = reinterpret_cast<bool (*)(uintptr_t)>(variable.getter)(variable.address) ? 1 : 0;
    else return false;
    return std::isfinite(*value);
}
inline bool ReadValue(const Variable& variable, std::string* value, uint32_t* flags) {
    if (!Validate(variable, flags) || variable.kind != Kind::String) return false;
    struct String { uintptr_t data; int32_t count, capacity; } string{};
    // MS x64 hidden FString return pointer follows the instance pointer.
    reinterpret_cast<void (*)(uintptr_t, String*)>(variable.getter)(variable.address, &string);
    bool valid = string.count >= 0 && string.count <= 65536 && string.capacity >= string.count;
    if (valid && string.count) {
        std::wstring text(string.count, L'\0');
        valid = Read(string.data, text.data(), text.size() * sizeof(wchar_t)) && text.back() == L'\0'
            && Utf8(text.data(), string.count - 1, value);
    } else value->clear();
    // Matching engine allocator, also used to destroy the registration's FString.
    if (string.data) reinterpret_cast<void (*)(uintptr_t)>(image + 0x12ed9a0)(string.data);
    return valid;
}
inline void Set(const Variable& variable, const std::string& value, uint32_t priority) {
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), -1, nullptr, 0);
    if (length <= 0) return;
    std::wstring wide(length, L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), -1, wide.data(), length))
        reinterpret_cast<void (*)(uintptr_t, const wchar_t*, uint32_t, uint64_t)>(variable.setter)(variable.address, wide.c_str(), priority, 0);
}
inline void Set(const Variable& variable, double value, uint32_t priority) {
    wchar_t text[48]{};
    swprintf_s(text, L"%.17g", value);
    reinterpret_cast<void (*)(uintptr_t, const wchar_t*, uint32_t, uint64_t)>(variable.setter)(variable.address, text, priority, 0);
}
inline void Unset(const Variable& variable, uint32_t priority) {
    reinterpret_cast<void (*)(uintptr_t, uint32_t, uint64_t)>(variable.unsetter)(variable.address, priority, 0);
}
inline std::string Help(const Variable& variable) {
    const auto method = Slot(variable.address, 8);
    if (!method) return {};
    const auto address = reinterpret_cast<uintptr_t (*)(uintptr_t)>(method)(variable.address);
    std::wstring text;
    for (size_t i = 0; i < 65535; ++i) {
        wchar_t ch = 0;
        if (!Read(address + i * sizeof(ch), &ch, sizeof(ch))) return {};
        if (!ch) { std::string result; return Utf8(text.data(), static_cast<int>(text.size()), &result) ? result : std::string{}; }
        text.push_back(ch);
    }
    return {};
}
}
