// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../ui/method.hpp"
#include "../camera/method.hpp"
#include "../sound/preset.hpp"
#include <cassert>
#include <cstdio>

using namespace silverpalace::engine;

// The executable fixture is mapped as data. Check exports without calling them.
void CheckSoundExports(const unsigned char* bytes, const IMAGE_NT_HEADERS64& nt) {
    const auto& exports = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    assert(exports.VirtualAddress && exports.Size >= sizeof(IMAGE_EXPORT_DIRECTORY));
    const auto& names = *reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(bytes + exports.VirtualAddress);
    const auto strings = reinterpret_cast<const DWORD*>(bytes + names.AddressOfNames);
    const auto ordinals = reinterpret_cast<const WORD*>(bytes + names.AddressOfNameOrdinals);
    const auto addresses = reinterpret_cast<const DWORD*>(bytes + names.AddressOfFunctions);
    silverpalace::sound::Engine api;
    api.Bind([&](const char* name) -> const unsigned char* {
        for (DWORD i = 0; i < names.NumberOfNames; ++i) {
            if (std::strcmp(reinterpret_cast<const char*>(bytes + strings[i]), name) != 0) continue;
            assert(ordinals[i] < names.NumberOfFunctions);
            const auto rva = addresses[ordinals[i]];
            assert(rva && rva < nt.OptionalHeader.SizeOfImage);
            assert(rva < exports.VirtualAddress || rva - exports.VirtualAddress >= exports.Size);
            return bytes + rva;
        }
        return nullptr;
    });
    assert(api.initialized && api.state && api.set_effect);
    assert(api.load && api.unload && api.post && api.positioning);
    std::puts("Wwise mixer, SoundBank exports verified");
}

void CheckAudioInit() {
    using namespace silverpalace::sound;
    // Minimal bus shape with the two HDR properties and center channel setting.
    std::vector<uint8_t> input(32+12+61), result;
    const auto put = [&](size_t pos, auto value) {
        static_assert(sizeof(value)==4);
        std::memcpy(input.data()+pos,&value,4);
    };
    put(0,0x44484b42u); put(4,24u); put(8,154u); put(12,ShortId("init")); put(24,16261u);
    put(32,0x43524948u); put(36,65u); put(40,1u);
    constexpr size_t bus = 44;
    input[bus]=8; put(bus+1,56u); put(bus+5,430599249u); put(bus+9,3803692087u);
    put(bus+13,0x291d1c03u); put(bus+17,2.f); put(bus+21,.08f); put(bus+25,100.f);
    input[bus+29]=1; input[bus+30]=0x15; input[bus+42]=1;
    BankSettings cfg;
    assert(!InitBank::Prepare(input,cfg,&result));
    cfg.bypass=true;
    assert(InitBank::Prepare(input,cfg,&result) && result[bus+42]==0);
    result[bus+42]=1;
    assert(result==input);
    cfg.bypass=false;
    cfg.threshold_override=true;
    cfg.threshold=-6;
    cfg.ratio=3;
    cfg.release=125;
    assert(InitBank::Prepare(input,cfg,&result) && result.size()==input.size()+5);
    assert(InitBank::Word(result,36)==70 && InitBank::Word(result,bus+1)==61);
    assert(InitBank::Word(result,bus+18)==std::bit_cast<uint32_t>(-6.f));
    assert(InitBank::Word(result,bus+22)==std::bit_cast<uint32_t>(3.f));
    assert(InitBank::Word(result,bus+26)==std::bit_cast<uint32_t>(.125f));
    assert(InitBank::Word(result,bus+30)==std::bit_cast<uint32_t>(100.f));
    for (size_t n=0; n<input.size(); ++n)
        assert(!InitBank::Prepare({input.data(),n},cfg,&result));
    cfg.focus_low=0;
    assert(!InitBank::Prepare(input,cfg,&result));
    cfg.focus_low=25;
    input[bus+42]=0;
    assert(!InitBank::Prepare(input,cfg,&result));
}

void CheckCombatBank() {
    using namespace silverpalace::sound;
    Engine api;
    uint32_t bank_id = 0;
    static unsigned loads = 0;
    api.load = [](const void* data, uint32_t size, uint32_t* bank) {
        ++loads;
        assert(size == 2986 && reinterpret_cast<uintptr_t>(data) % 16 == 0);
        const auto* p = static_cast<const uint8_t*>(data);
        assert(std::memcmp(p, "BKHD", 4) == 0 && std::memcmp(p + 48, "HIRC", 4) == 0);
        assert(p[8] == 154 && p[56] == 100);
        constexpr std::array ids{combat_bank::attack, combat_bank::gunfire, combat_bank::impact, combat_bank::secondary, combat_bank::master};
        constexpr float expected[][5] = {
            {-10.f, 3.f, 0.01f, 0.1f, 3.f},
            {-8.f, 3.f, 0.01f, 0.1f, 3.f},
            {-16.f, 3.f, 0.02f, 0.1f, 0.f},
            {-16.f, 3.f, 0.02f, 0.1f, 0.f},
            {-1.f, 50.f, 0.01f, 0.03f, 0.f}
        };
        for (size_t i = 0; i < ids.size(); ++i) {
            const auto* fx = p + 60 + 46 * i;
            uint32_t id = 0, plugin = 0;
            float params[5]{};
            std::memcpy(&id, fx + 5, 4);
            std::memcpy(&plugin, fx + 9, 4);
            std::memcpy(params, fx + 17, sizeof(params));
            assert(fx[0] == 16 && fx[1] == 41 && plugin == 0x006e0003 && fx[13] == 22);
            assert(id == ids[i] && std::memcmp(params, expected[i], sizeof(params)) == 0);
            assert(fx[37] == 1 && fx[38] == 1);
        }
        const auto* eq = p + 60 + 46 * ids.size();
        uint32_t eq_id = 0;
        std::memcpy(&eq_id, eq + 5, 4);
        assert(eq_id == combat_bank::presence && eq[0] == 16 && eq[1] == 75 && eq[13] == 56);
        constexpr float bands[][2] = {{-1.5f, 400.f}, {2.f, 3500.f}, {2.5f, 8000.f}};
        for (size_t i = 0; i < 3; ++i) {
            const auto* band = eq + 17 + 17 * i;
            assert(band[0] == (i == 2 ? 5 : 6) && band[16] == 1);
            assert(std::memcmp(band + 4, bands[i], sizeof(bands[i])) == 0);
        }
        float gain = 0;
        std::memcpy(&gain,p+850+17,4);
        assert(gain == 10.f);
        constexpr uint32_t mixers[]{952822212,662633870,323343167,675021192,134559137,666244544,37611359,896906614,137887355,445314378};
        for (size_t i = 0; i < 2*std::size(mixers); ++i) {
            for (int reset : {0, 1}) {
                const auto* action = p + 1106 + (2*i + reset)*47;
                assert(action[0] == 3 && action[1] == 28 && action[9] == 2 && action[10] == (i < 10 ? 14 + reset : (reset ? 0x30 : 0x20)));
                assert(std::memcmp(action + 11, &mixers[i%10], 4) == 0 && action[19] == 1 - reset);
                float filter = 0;
                std::memcpy(&filter,action+20,4);
                assert(filter == (reset ? 0 : i < 10 ? improved.low[i] : improved.high[i-10]));
                for (int j = 24; j < 33; ++j) assert(action[j] == 0);
                const auto event = combat_bank::FilterEvent(i, reset != 0);
                assert(action[33] == 4 && std::memcmp(action + 38, &event, 4) == 0);
                assert(action[42] == 1 && std::memcmp(action + 43, action + 5, 4) == 0);
            }
        }
        *bank = combat_bank::bank;
        return 1;
    };
    api.unload = [](uint32_t, const void*, uint32_t) { return 1; };
    alignas(16) const auto data = combat_bank::Build(improved,0);
    assert(api.LoadBank(data, combat_bank::bank, &bank_id));
    assert(api.LoadBank(data, combat_bank::bank, &bank_id) && loads == 1);
    api.load = [](const void*, uint32_t, uint32_t*) { return 69; };
    bank_id = 0;
    assert(!api.LoadBank(data, combat_bank::bank, &bank_id) && !bank_id);
}

void CheckCombatFilters() {
    using namespace silverpalace::sound;
    AudioPreset preset;
    preset.loaded = improved;
    Engine api;
    static bool loaded = false, reject = false;
    static std::vector<uint32_t> events;
    api.positioning = [](uint32_t id, void*) {
        return id == combat_bank::mixers[0] && loaded ? Engine::success : 15;
    };
    api.post = [](uint32_t event, uint64_t object, uint32_t, void*, void*, uint32_t, void*, uint32_t) -> uint32_t {
        assert(object == UINT64_MAX);
        events.push_back(event);
        return reject ? 0u : 1u;
    };
    assert(preset.UpdateFilters(api,true) && events.empty());
    loaded = true;
    assert(preset.UpdateFilters(api,true) && preset.UpdateFilters(api,true));
    assert(events == std::vector<uint32_t>{combat_bank::FilterEvent(0,false)});
    loaded = false;
    assert(preset.UpdateFilters(api,true) && preset.applied_filters[0] == -1);
    loaded = true;
    assert(preset.UpdateFilters(api,true) && events.size() == 2);
    reject = true;
    assert(!preset.UpdateFilters(api,false) && preset.applied_filters[0] == 0);
    reject = false;
    assert(preset.UpdateFilters(api,false) && preset.applied_filters[0] == -1);
    assert(events.size() == 4 && events.back() == combat_bank::FilterEvent(0,true));
    assert(preset.UpdateFilters(api,false) && events.size() == 4);
    preset.loaded = vanilla;
    preset.loaded.high[0] = 0;
    preset.page = 1;
    assert(preset.UpdateFilters(api,true) && events.size() == 5);
    assert(events.back() == combat_bank::FilterEvent(10,false,1));
    preset.loaded.high[0] = 44;
    preset.page = 0;
    assert(preset.UpdateFilters(api,true) && events.back() == combat_bank::FilterEvent(10,false,0));
    preset.loaded = vanilla;
    assert(preset.UpdateFilters(api,true) && events.back() == combat_bank::FilterEvent(10,true,0));
    assert(preset.UpdateFilters(api,false) && events.size() == 7);
}

void CheckAudioPreset() {
    using namespace silverpalace::sound;
    AudioPreset preset;
    preset.loaded = improved;
    static_assert(slots.size() == 30);
    std::array<uint32_t,slots.size()> original{};
    for (size_t i = 0; i < slots.size(); ++i) {
        original[i]=slots[i].original;
        for (size_t j = 0; j < i; ++j) assert(slots[i].bus != slots[j].bus || slots[i].index != slots[j].index);
    }
    auto expected = original;
    for (size_t i = 0; i < 11; ++i) expected[i] = slots[i].replacement;
    auto values = original;
    unsigned submitted = 0;
    auto submit = [&](const EffectSlot& slot, uint32_t effect) {
        const auto i = &slot - slots.data();
        if (i == 10 || i == 11) assert(slot.bus == 3803692087u && slot.index == 11-i);
        values[i] = effect;
        ++submitted;
        return true;
    };
    assert(!preset.enabled && !preset.pending);
    assert(preset.Apply(true, submit) && values == expected);
    assert(preset.Apply(true, submit) && submitted == 11);
    assert(preset.Apply(false, submit) && values == original);
    assert(submitted == 22);

    // Partial enables roll back the bus changes.
    assert(!preset.Apply(true, [&](const EffectSlot& slot, uint32_t effect) {
        return slot.bus != 3803692087u && submit(slot, effect);
    }));
    assert(values == original);
    // A restore retries only the entries that the sound engine rejected.
    assert(preset.Apply(true, submit));
    assert(!preset.Apply(false, [&](const EffectSlot& slot, uint32_t effect) {
        return (slot.bus != 2522635885u || slot.index != 3) && submit(slot, effect);
    }));
    assert(values[3] == expected[3]);
    submitted = 0;
    assert(preset.Apply(false, submit) && values == original);
    assert(submitted == 1);

    preset.loaded = vanilla;
    assert(preset.Apply(true,submit) && values == original && submitted == 1);
    preset.loaded.gain = 4;
    preset.loaded.dynamics[2].ratio = 2.5f;
    preset.loaded.bands[0][1].hz = 4510;
    preset.loaded.low[2] = 67;
    preset.loaded.high[0] = 32;
    preset.page = 1;
    assert(preset.Apply(true,submit) && submitted == 3);
    assert(values[11] == combat_bank::Id(combat_bank::gain,1) && values[2] == combat_bank::Id(combat_bank::secondary,1));
    Mix copy;
    assert(copy.Decode(preset.loaded.Encode()) && copy == preset.loaded);
    assert(!copy.Decode("v1 1") && !copy.Decode(copy.Encode()+" extra") && copy == preset.loaded);
    const auto custom = combat_bank::Build(copy,1);
    const auto value = [&](size_t offset) { float x; std::memcpy(&x,custom.data()+offset,4); return x; };
    assert(value(60+3*46+21)==2.5f && value(850+17)==4 && value(1106+4*47+20)==67 && value(1106+20*47+20)==32);
    assert(preset.Apply(false,submit) && values == original);
    assert(copy.Decode(vanilla.Encode()) && copy == vanilla);
    assert(copy.Decode(improved.Encode()) && copy == improved);
    assert(copy.Decode("v1 10 1 -10 3 3 10 100 -8 3 3 10 100 -16 3 0 20 100 -16 3 0 20 100 -1 50 0 10 30 "
                       "-1.5 400 0.82 2 3500 0.85 2.5 8000 1 0 0 0 0 0 0 15 15 10 15 10 10") && copy == improved);
    preset.loaded = vanilla;
    preset.loaded.eq[4] = true;
    preset.loaded.trim[1] = -4;
    preset.loaded.init.health_low = 23;
    preset.loaded.init.ratio = 3.5f;
    preset.loaded.init.threshold_override = true;
    preset.loaded.init.threshold = -8;
    assert(copy.Decode(preset.loaded.Encode()) && copy == preset.loaded);
    assert(preset.Apply(true,submit));
    for (size_t i = 0; i < slots.size(); ++i) {
        const auto id = slots[i].replacement;
        const bool changed = id==combat_bank::eq_base+4 || id==combat_bank::trim+1;
        assert(values[i] == (changed ? combat_bank::Id(id,1) : original[i]));
    }
    assert(preset.Apply(false,submit) && values == original);
}

// Optional offline check. Map as data only, never load or run client code.
void CheckFile(const wchar_t* path) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE section = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    assert(section);
    const auto bytes = static_cast<const unsigned char*>(MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0));
    assert(bytes);
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes + dos->e_lfanew);
    CheckSoundExports(bytes, *nt);
    const auto base = nt->OptionalHeader.ImageBase;
    const Range range{base, base + nt->OptionalHeader.SizeOfImage};
    const auto read = [&](uintptr_t address, void* dest, size_t count) {
        if (!range.Contains(address, count)) return false;
        SIZE_T copied = 0;
        return ReadProcessMemory(GetCurrentProcess(), bytes + (address-base), dest, count, &copied) && copied == count;
    };
    const auto result = Discover(base, read, [](uintptr_t) { return false; });
    unsigned tables = 0;
    for (auto i = result.data.begin + 80; i + 112 < result.data.end; i += 8) {
        const auto candidate = reinterpret_cast<const uintptr_t*>(bytes + (i-base));
        if (*candidate == result.sinks && candidate[5] == candidate[7] && candidate[7] == candidate[9]) {
            ++tables;
        }
    }
    std::printf("TLS=%llx sinks=%llx tables=%u thread=%llx free=%llx opacity=%llx/%llx visibility=%llx hover=%llx focus=%llx/%llx navigation_candidates=%zu lua=%llx/%llx\n",
        result.tls_index, result.sinks, tables, result.predicate, result.release_string, result.get_opacity,
        result.set_opacity, result.visibility, result.hover, result.focus, result.descendants, result.navigation.size(), result.lua_hover, result.lua_keyboard);
    std::printf("Camera dither registrations=%zu reason=%u\n", result.ignore_dither.size(), result.dither_reason);
    std::fflush(stdout);
    assert(result.ignore_dither.size() >= 1 && result.dither_reason);
    std::printf("First person add=%zu remove=%zu tag=%u states=%u,%u,%u,%u\n",
        result.add_view.size(), result.remove_view.size(), result.view_tag, result.view_states[0],
        result.view_states[1], result.view_states[2], result.view_states[3]);
    std::fflush(stdout);
    assert(!result.zoom_info.empty());
    assert(!result.add_view.empty() && !result.remove_view.empty() && result.view_tag);
    assert(!result.mesh_part.empty() && !result.mesh_visible.empty() && !result.mesh_visibility.empty() && !result.socket_exists.empty());
    assert(result.high_priority_view_tag && result.high_priority_view_tag != result.view_tag);
    assert(result.visual_bone_option && !result.hide_bone.empty() && !result.show_bone.empty() && !result.bone_hidden.empty());
    assert(!result.bone_index.empty());
    assert(!result.component_by_class.empty() && !result.socket_location.empty());
    assert(std::find(result.view_states.begin(), result.view_states.end(), 0) == result.view_states.end());
    assert(std::set<uint8_t>(result.view_states.begin(), result.view_states.end()).size() == result.view_states.size());
    assert(result.tls_index && result.sinks && tables == 1 && result.predicate && result.release_string);
    assert(!result.in_fight.empty() && result.paint_geometry && result.get_opacity && result.set_opacity && result.visibility && result.hover && result.focus && result.descendants
        && !result.navigation.empty() && result.lua_hover && result.lua_keyboard);
    UnmapViewOfFile(bytes);
    CloseHandle(section);
    CloseHandle(file);
}
int wmain(int argc, wchar_t** argv) {
    CheckAudioInit();
    CheckCombatBank();
    CheckCombatFilters();
    CheckAudioPreset();
    for (int i = 1; i < argc; ++i) CheckFile(argv[i]);
    // Two common encodings for Unreal's UFunction checks. Changing the
    // observed flags offset, missing parameters or a single flag is insufficient.
    using silverpalace::camera::EventContract;
    std::array<unsigned char, 64> event{
        0x4d,0x8b,0xf8, 0x48,0x8b,0xf2, 0x4c,0x8b,0xe1,
        0xf7,0x86,0xc0,0,0,0,0,4,0,0,
        0xf7,0x86,0xc0,0,0,0,0,0x80,0,0,
        0xf7,0x86,0xc0,0,0,0,0,0,0x40,0,0xc3};
    assert(EventContract(event.data(),40,0xc0).Matches());
    assert(!EventContract(event.data(),40,0xc8).Matches());
    assert(!EventContract(event.data(),37,0xc0).Matches());
    for (size_t index : {2,5,8,11,21,31}) {
        event[index] ^= 1;
        assert(!EventContract(event.data(),40,0xc0).Matches());
        event[index] ^= 1;
    }
    const std::array<unsigned char,64> bytes{
        0x49,0x8b,0xf0, 0x48,0x8b,0xfa, 0x48,0x8b,0xd9,
        0xf6,0x87,0xb9,0,0,0,4, 0xf6,0x87,0xba,0,0,0,0x40,
        0x0f,0xb7,0x87,0xbe,0,0,0, 0x0f,0xb7,0x87,0xc0,0,0,0,0xc3};
    assert(EventContract(bytes.data(),38,0xb8).Matches());
    assert(!EventContract(bytes.data(),30,0xb8).Matches());
    // Observed Global signature: only 0x408000 was tested directly,
    // with both ParmsSize and ReturnValueOffset reads on the same UFunction.
    auto shipping = bytes;
    shipping[15] = 0x80;
    const auto observed = EventContract(shipping.data(),38,0xb8);
    assert(observed.tests == 0x408000 && observed.Matches());
    for (size_t index : {2,5,8,11,18,26,33}) {
        shipping[index] ^= 1;
        assert(!EventContract(shipping.data(),38,0xb8).Matches());
        shipping[index] ^= 1;
    }
    // Exercise the same two-byte reflected parameter block on enable and release.
    static std::vector<uint8_t> states;
    silverpalace::camera::DitherMethod setter;
    setter.reason = 4;
    setter.dispatch = reinterpret_cast<uintptr_t>(+[](uintptr_t camera, uintptr_t function, void* parameters) {
        const auto* values = static_cast<const unsigned char*>(parameters);
        assert(camera == 12 && function == 34 && values[1] == 4);
        states.push_back(values[0]);
    });
    setter(12, 34, true);
    setter(12, 34, false);
    assert(states == std::vector<uint8_t>({1,0}));
    for (uintptr_t base : {0x140000000ull, 0x7ff100000000ull}) {
        std::array<uintptr_t, 40> methods;
        methods.fill(base+80);
        methods[9] = base+20;
        methods[19] = base+40;
        const auto lookup = [&](uintptr_t p) { return p == base+40 ? 20u*8 : p == base+48 ? 23u*8 : 0u; };
        assert(ConsoleLookupSlot(methods, base+20, lookup) == 19*8);
        assert(!ConsoleLookupSlot(methods, base+16, lookup));
        methods[22] = base+48;
        assert(!ConsoleLookupSlot(methods, base+20, lookup));
        methods[19] = base+80;
        assert(ConsoleLookupSlot(methods, base+20, lookup) == 22*8);
        // Layout shifts must not change the result. A second valid
        // dispatch is ambiguous, and a truncated instruction is invalid.
        silverpalace::ui_hide::WidgetMethod wrapper;
        wrapper.address = base;
        bindings.code = {base, base+4096};
        const unsigned char visibility[]{0x48,0x8b,0xcf,0x48,0x8b,0x07,0xff,0x90,0x30,0x02,0,0};
        for (size_t lead : {0, 7, 56, 121}) {
            wrapper.bytes.fill(0x90);
            std::memcpy(wrapper.bytes.data()+lead, visibility, sizeof(visibility));
            wrapper.size = lead+sizeof(visibility);
            assert(wrapper.VisibilitySlot() == 0x230);
            --wrapper.size; assert(!wrapper.VisibilitySlot());
            ++wrapper.size;
            std::memcpy(wrapper.bytes.data()+wrapper.size, visibility, sizeof(visibility));
            wrapper.size += sizeof(visibility);
            assert(!wrapper.VisibilitySlot());
            const unsigned char getter[]{0x48,0x8b,0x42,0x20,0x45,0x33,0xc9,0x48,0x85,0xc0,0x49,0x8b,0xd8,
                0x41,0x0f,0x95,0xc1,0x4c,0x03,0xc8,0x4c,0x89,0x4a,0x20,0xe8,4,0,0,0,0x88,0x03};
            std::memcpy(wrapper.bytes.data()+lead, getter, sizeof(getter));
            wrapper.size = lead+sizeof(getter);
            assert(wrapper.Getter(true) == base+lead+33 && !wrapper.Getter(false));
        }
        // A setter may have no independent unwind entry and unrelated
        // instructions after the reflected store. Only its prefix is needed.
        silverpalace::ui_hide::WidgetMethod setter;
        setter.address = base+512;
        const unsigned char prefix[]{0x48,0x83,0xec,0x48,0x0f,0x29,0x74,0x24,0x30,0x48,0x8d,0x54,0x24,0x20,
            0x0f,0x28,0xf1,0xf3,0x0f,0x11,0xb1,0xf0,0,0,0,0xe8,4,0,0,0,0x0f};
        std::memcpy(setter.bytes.data(), prefix, sizeof(prefix));
        setter.size = sizeof(prefix);
        assert(setter.StoresOpacity(0xf0) && !setter.StoresOpacity(0xf4));
        setter.size -= 2;
        assert(!setter.StoresOpacity(0xf0));
        setter.size = sizeof(prefix);
        const auto verify = [&](uintptr_t address) { return address == setter.address && setter.StoresOpacity(0xf0); };
        wrapper.bytes.fill(0x90);
        for (size_t start : {24, 108}) {
            const unsigned char forward[]{0x48,0x8b,0xcf,0xe8};
            std::memcpy(wrapper.bytes.data()+start, forward, sizeof(forward));
            const auto displacement = static_cast<int32_t>(setter.address-(wrapper.address+start+8));
            std::memcpy(wrapper.bytes.data()+start+4, &displacement, sizeof(displacement));
            wrapper.size = start+8;
            assert(wrapper.OpacitySetter(verify) == (start == 24 ? setter.address : 0));
        }
        wrapper.bytes[24] = 0x90;
        assert(wrapper.OpacitySetter(verify) == setter.address);
        Dispatch dispatch;
        unsigned checks = 0;
        const auto valid = [&] { ++checks; return true; };
        assert(dispatch.Accept(1, base+10, base+80, valid)); // Startup.
        assert(!dispatch.Accept(2, base+20, base+80, valid));
        assert(!dispatch.Accept(1, base+20, base+80, [] { return false; }));
        assert(dispatch.Accept(1, base+30, base+80, valid)); // Recurring tick.
        assert(dispatch.Accept(1, base+30, base+80, valid));
        assert(checks == 2);
        dispatch.updating = true;
        assert(!dispatch.Accept(1, base+30, base+80, valid));
        dispatch.updating = false;
        assert(!dispatch.Accept(1, base+30, base+90, [] { return false; }));
        assert(dispatch.Accept(1, base+30, base+90, valid));
        assert(checks == 3);

        Bindings result{};
        result.code = {base, base+4096};
        std::array<uintptr_t, 128> words{};
        result.data = {base+8192, base+8192+sizeof(words)};
        auto name = [&](size_t i, const char* text) {
            words[i] = result.data.begin + 512 + 32*i;
            std::memcpy(reinterpret_cast<char*>(words.data()) + 512 + 32*i, text, std::strlen(text)+1);
            words[i+1] = base + 16*i;
        };
        name(0, "IsInViewport"); name(2, "IsRendered"); name(4, "IsVisible");
        name(6, "K2_AddFieldValueChangedDelegate"); name(8, "SetVisibility");
        name(10, "GetRenderOpacity"); name(12, "RemoveFromParent"); name(14, "SetRenderOpacity");
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.hover && !result.sinks && result.visibility == words[9] && result.set_opacity == words[15]);
        std::swap(words[2], words[12]);
        std::swap(words[3], words[13]);
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(result.visibility == words[9] && result.set_opacity == words[15]);
        auto reflection = words;
        reflection[16] = result.data.begin + 480;
        reflection[17] = base + 300;
        constexpr char delegate[] = "OnReply__DelegateSignature";
        std::memcpy(reinterpret_cast<char*>(reflection.data())+480, delegate, sizeof(delegate));
        Bindings metadata{};
        metadata.code = result.code; metadata.data = result.data;
        metadata.Registrations(reflection, [](uintptr_t) { return false; });
        assert(!metadata.visibility && !metadata.set_opacity);
        words[9] = 0; // Visibility unavailable. Opacity must still resolve.
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.visibility && result.get_opacity && result.set_opacity);
        words[9] = base+128;
        words[10] = result.data.end - 1;
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.get_opacity && result.visibility && result.set_opacity);
        words[32+10] = base+256;
        words[32+15] = words[32+17] = words[32+19] = base+512;
        words[32+14] = base+16; words[32+16] = base+32; words[32+18] = base+48;
        result.Registrations(words, [](uintptr_t) { return true; });
        assert(result.sinks == base+256 && !words[32+23]); // No lookup slot.
    }
}
