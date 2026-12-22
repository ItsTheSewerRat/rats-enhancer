// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

namespace silverpalace::engine {
struct Range {
    uintptr_t begin = 0, end = 0;
    bool Contains(uintptr_t p, size_t size = 1) const {
        return p >= begin && p < end && size <= end - p;
    }
};
// Startup and the recurring engine tick dispatch the same sink from
// different call sites. Cache validation, never require the first caller.
struct Dispatch {
    DWORD thread = 0;
    uintptr_t caller = 0, manager = 0;
    bool updating = false;

    template<class Verify>
    bool Accept(DWORD current, uintptr_t site, uintptr_t instance, Verify verify) {
        if (updating || !site || !instance || (thread && current != thread)) return false;
        if (site == caller && instance == manager) return true;
        if (!verify()) return false;
        thread = current;
        caller = site;
        manager = instance;
        return true;
    }
};
// The console lookup delegates to the next virtual overload. Only accept
// one such contract on this manager after the verified sink entry.
template<class Lookup>
size_t ConsoleLookupSlot(std::span<const uintptr_t> table, uintptr_t sink, Lookup delegates_to) {
    if (!sink) return 0;
    bool seen = false;
    size_t result = 0;
    for (size_t i = 0; i + 1 < table.size() && table[i]; ++i) {
        if (table[i] == sink) {
            if (seen) return 0;
            seen = true;
        } else if (seen && table[i+1] && delegates_to(table[i]) == (i+1)*sizeof(uintptr_t)) {
            if (result) return 0;
            result = i*sizeof(uintptr_t);
        }
    }
    return result;
}
struct ResolutionFunctions {
    uintptr_t list = 0, to_integer = 0, absolute = 0, number_type = 0, length = 0, substring = 0;
    bool Complete() const { return list && to_integer && absolute && number_type && length && substring; }
};
struct DialogueFunctions {
    uintptr_t pcall = 0, xpcall = 0, select = 0, next = 0, rawset = 0, rawget = 0;
    uintptr_t ipairs = 0, gmatch = 0, io_close = 0, io_lines = 0;
    bool Complete() const {
        return pcall && xpcall && select && next && rawset && rawget && ipairs && gmatch && io_close && io_lines;
    }
};
struct Bindings {
    Range code, data;
    ResolutionFunctions resolutions;
    DialogueFunctions dialogue;
    uintptr_t tls_index = 0, sinks = 0, predicate = 0, release_string = 0;
    uintptr_t get_opacity = 0, set_opacity = 0, visibility = 0;
    struct TextLayout {
        uintptr_t height = 0, bottom = 0;
        int32_t offset = 0;
        uintptr_t snap = 0;
        int32_t snap_offset = 0;
        uintptr_t wrap = 0;
        int32_t wrap_offset = 0;

        // The generated UMG setters may skip an unchanged value even if
        // SetFont rebuilt the Slate layout. Refresh in one game-thread
        // call so validation can't fail halfway through a pair of writes.
        bool Apply(void* widget, int64_t field, uint32_t bits) const {
            if (!widget || !height || !bottom || field < 0 || field > 7) return false;
            using Setter = void (*)(void*, const void*);
            if (field == 4 || field == 5) {
                if (!snap || !snap_offset || bits > 2) return false;
                const auto set = reinterpret_cast<Setter>(snap);
                // Inherit is distinct from explicitly disabling snapping.
                const auto value = static_cast<uint8_t>(bits);
                if (field == 5) {
                    const uint8_t alternate = value == 2 ? 0 : 2;
                    set(widget, &alternate);
                }
                set(widget, &value);
            } else if (field == 0 || field == 2 || field >= 6) {
                const bool width = field >= 6;
                if (width && (!wrap || !wrap_offset)) return false;
                const auto value = std::bit_cast<float>(bits);
                // Zero restores the native, unconstrained WrapTextAt.
                if (!std::isfinite(value) || (width ? value < 0.f || value > 32768.f : value <= 0.f || value > 16.f)) return false;
                const auto set = reinterpret_cast<Setter>(width ? wrap : height);
                if (field == 2 || field == 7) {
                    const float step = width ? .01f : .001f;
                    const float adjacent = value > 1.f ? value - step : value + step;
                    set(widget, &adjacent);
                }
                set(widget, &value);
            } else {
                if (bits > 1) return false;
                const bool value = bits != 0;
                const auto set = reinterpret_cast<Setter>(bottom);
                if (field == 3) {
                    const bool opposite = !value;
                    set(widget, &opposite);
                }
                set(widget, &value);
            }
            return true;
        }
    } text_layout;
    uintptr_t hover = 0, focus = 0, descendants = 0;
    uintptr_t paint_geometry = 0;
    std::vector<uintptr_t> navigation, in_fight, ignore_dither, mesh_dither, material_dither, indoor_camera;
    uint8_t material_reason = 0;
    bool mesh_dither_options = false;
    std::vector<uintptr_t> add_view, remove_view, zoom_info, mesh_part, socket_exists;
    std::vector<uintptr_t> component_by_class, actor_rotation, set_relative_rotation, socket_location;
    std::vector<uintptr_t> locomotion, character_states, get_strafe, special_move;
    uint8_t tps_state = 0, hook_state = 0, ascent_state = 0, descent_state = 0;
    uint8_t jump_state = 0, fall_state = 0, falling_mode = 0;
    std::vector<uintptr_t> riding, riding_detail, current_character, horse;
    std::vector<uintptr_t> bone_index;
    uint8_t high_priority_view_tag = 0;
    std::array<uint8_t, 4> view_states{};
    uint8_t view_tag = 0;
    uint8_t dither_reason = 0;
    uintptr_t lua_hover = 0, lua_keyboard = 0, lua_capture = 0;

    // Unwind entries delimit compiler-generated function fragments. Only use
    // unique candidates, then check their actual instructions before use.
    void Functions(uintptr_t base, std::span<const RUNTIME_FUNCTION> entries) {
        const auto length = [&](size_t i) { return entries[i].EndAddress - entries[i].BeginAddress; };
        unsigned predicates = 0, releases = 0, callbacks = 0;
        for (size_t i = 3; i + 1 < entries.size(); ++i) {
            const auto address = base + entries[i].BeginAddress;
            if (!code.Contains(address, length(i))) continue;
            if (length(i) == 0x40 && length(i-1) == 0x68 && length(i+1) == 0x53)
                predicate = ++predicates == 1 ? address : 0;
            if (length(i) == 0x34 && length(i-3) == 0x12 && length(i-2) == 0x3f && length(i-1) == 1 && length(i+1) == 0x55)
                release_string = ++releases == 1 ? address : 0;
            if (length(i) == 0x12 && length(i-2) == 0x1d && length(i-1) == 0x1d && length(i+1) == 0x47)
                sinks = ++callbacks == 1 ? address : 0;
        }
    }

    // UWidget and UINavigationManager registrations are pairs of name and
    // function pointers. Identify the owner by neighboring registrations.
    template<class Check>
    void Registrations(std::span<const uintptr_t> words, Check check, std::span<const RUNTIME_FUNCTION> functions = {}, uintptr_t base = 0) {
        const auto named = [&](size_t i, std::string_view name) {
            return i < words.size() && words.size()-i >= 2 && data.Contains(words[i], name.size()+1)
                && words[i]-data.begin + name.size()+1 <= words.size_bytes()
                && std::memcmp(reinterpret_cast<const char*>(words.data()) + (words[i]-data.begin),
                               name.data(), name.size()+1) == 0;
        };
        unsigned widgets = 0, lua = 0, tables = 0, layouts = 0, snapping = 0;
        size_t snap_index = 0;
        bool snap_values = false;
        text_layout = {};
        resolutions = {};
        dialogue = {};
        bool duplicate_dialogue_function = false;
        bool duplicate_resolution_function = false;
        navigation.clear(); in_fight.clear(); ignore_dither.clear(); mesh_dither.clear();
        material_dither.clear(); indoor_camera.clear();
        material_reason = 0;
        mesh_dither_options = false;
        add_view.clear(); remove_view.clear(); zoom_info.clear(); view_states = {}; view_tag = 0;
        mesh_part.clear(); socket_exists.clear();
        component_by_class.clear(); actor_rotation.clear(); set_relative_rotation.clear(); socket_location.clear();
        locomotion.clear(); character_states.clear(); get_strafe.clear(); special_move.clear();
        tps_state = hook_state = ascent_state = descent_state = 0;
        jump_state = fall_state = falling_mode = 0;
        riding.clear(); riding_detail.clear(); current_character.clear(); horse.clear();
        bone_index.clear();
        high_priority_view_tag = dither_reason = 0;
        uintptr_t callback = 0;
        for (size_t i = 0; i + 3 < words.size(); ++i) {
            // The console manager shares one implementation across three
            // alternating overloads. Its sink dispatch is independent of Find.
            if (i + 20 < words.size() && code.Contains(words[i+10]) && code.Contains(words[i+15])
                && words[i+15] == words[i+17] && words[i+17] == words[i+19]
                && words[i+14] != words[i+15] && words[i+16] != words[i+18]
                && code.Contains(words[i+14]) && code.Contains(words[i+16]) && code.Contains(words[i+18])
                && check(words[i+10]))
                callback = ++tables == 1 ? words[i+10] : 0;
            if (!data.Contains(words[i])) continue;
            // UWidget's enum has both a generated setter and a getter.
            // Validate it independently so a missing snap binding leaves
            // line spacing available, regardless of descriptor order.
            if (i >= 26 && i+17 < words.size() && words[i+3] == 0x450000001eULL
                && named(i, "PixelSnapping") && named(i-26, "RenderOpacity") && named(i+16, "AccessibleWidgetData")
                && words[i-23] == 0x450000000aULL && code.Contains(words[i+4]) && code.Contains(words[i+5])
                && words[i+4] != words[i+5] && (words[i+6] & 0xffff) == 1
                && (words[i+6] >> 16) < 4096 && words[i+6] == words[i-20] + (4ull << 16)) {
                snap_index = i;
                ++snapping;
            }
            if (i+5 < words.size() && words[i+1] == 0 && named(i, "EWidgetPixelSnapping::Inherit")
                && named(i+2, "EWidgetPixelSnapping::Disabled") && words[i+3] == 1
                && named(i+4, "EWidgetPixelSnapping::SnapToPixel") && words[i+5] == 2)
                snap_values = true;
            // UTextLayoutWidget's generated property descriptors have setters
            // but no callable UFunctions. Require the complete adjacent pair,
            // their types and the preceding layout properties.
            if (i >= 16 && i+17 < words.size() && words[i+3] == 0x450000000aULL
                && named(i, "LineHeightPercentage") && named(i-8, "Margin") && named(i-16, "WrapTextAt")
                && named(i+10, "ApplyLineHeightToBottomLine") && words[i+13] == 0x450000004cULL
                && !words[i+5] && !words[i+15] && code.Contains(words[i+4]) && code.Contains(words[i+14])
                && words[i+4] != words[i+14] && (words[i+6] & 0xffff) == 1
                && (words[i+6] >> 16) < 4096 && words[i+6] == words[i-2] + (16ull << 16)) {
                text_layout = ++layouts == 1 ? TextLayout{words[i+4], words[i+14], int32_t(words[i+6] >> 16)} : TextLayout{};
                // The optional WrapTextAt setter precedes the 16-byte margin.
                // A stale descriptor must leave the line setters usable.
                if (layouts == 1 && words[i-13] == 0x450000000aULL && !words[i-11]
                    && code.Contains(words[i-12]) && words[i-12] != words[i+4] && words[i-12] != words[i+14]
                    && (words[i-10] >> 16) < 4096 && words[i+6] == words[i-10] + (20ull << 16)) {
                    text_layout.wrap = words[i-12];
                    text_layout.wrap_offset = int32_t(words[i-10] >> 16);
                }
            }
            if (i + 5 < words.size() && named(i, "EDitherByCameraOption::FollowMesh") && words[i+1] == 0
                && named(i+2, "EDitherByCameraOption::ForceOn") && words[i+3] == 1
                && named(i+4, "EDitherByCameraOption::ForceOff") && words[i+5] == 2)
                mesh_dither_options = true;
            // The material collection has its own mask. Reserve a separate bit
            // only for the known layout, never borrow a story or inspect bit.
            if (i + 9 < words.size() && named(i, "ECameraIgnoreUpdateDitherMPCReason::None") && !words[i+1]
                && named(i+2, "ECameraIgnoreUpdateDitherMPCReason::Dialogue") && words[i+3] == 1
                && named(i+4, "ECameraIgnoreUpdateDitherMPCReason::Scenario") && words[i+5] == 2
                && named(i+6, "ECameraIgnoreUpdateDitherMPCReason::CaseInspect") && words[i+7] == 4
                && !data.Contains(words[i+8])) material_reason = 8;
            // Keep the camera override independent of dialogue and homestead.
            if (words[i+1] && words[i+1] <= 255 && !(words[i+1] & (words[i+1]-1))
                && named(i, "ECameraIgnoreDitherReason::CameraDebugger"))
                dither_reason = static_cast<uint8_t>(words[i+1]);
            if (words[i+1] && words[i+1] <= 255 && data.Contains(words[i])) {
                if (named(i, "ETPSOrStrafeState::TPS")) tps_state = static_cast<uint8_t>(words[i+1]);
                if (named(i, "ECharacterSpecialMoveState::CS_SM_HookMove")) hook_state = static_cast<uint8_t>(words[i+1]);
                if (named(i, "ECharacterSpecialMoveState::CS_SM_RapidAscent")) ascent_state = static_cast<uint8_t>(words[i+1]);
                if (named(i, "ECharacterSpecialMoveState::CS_SM_RapidDescent")) descent_state = static_cast<uint8_t>(words[i+1]);
                if (named(i, "ECharacterSpecialMoveState::CS_SM_JumpUp")) jump_state = static_cast<uint8_t>(words[i+1]);
                if (named(i, "ECharacterSpecialMoveState::CS_SM_EnterFall")) fall_state = static_cast<uint8_t>(words[i+1]);
                if (named(i, "MOVE_Falling")) falling_mode = static_cast<uint8_t>(words[i+1]);
                constexpr std::array states{
                    "EModifyCameraStateAvailableEPID::VELOCITY_EXPLORE",
                    "EModifyCameraStateAvailableEPID::EXPLORE_STRAFE",
                    "EModifyCameraStateAvailableEPID::VELOCITY_BATTLE",
                    "EModifyCameraStateAvailableEPID::STRAFE_BATTLE"};
                for (size_t j = 0; j < states.size(); ++j)
                    if (named(i, states[j])) view_states[j] = static_cast<uint8_t>(words[i+1]);
                if (named(i, "EStateModifyTag::PlayerSkillModify")) view_tag = static_cast<uint8_t>(words[i+1]);
                if (named(i, "EStateModifyTag::PlayerSkillModify_HighPri")) high_priority_view_tag = static_cast<uint8_t>(words[i+1]);
            }
            if (!code.Contains(words[i+1]) && words[i+1]) continue;
            const auto nearby = [&](std::string_view name) {
                for (size_t distance = 2; distance <= 32; distance += 2) {
                    if ((i >= distance && named(i-distance, name)) || named(i+distance, name)) return true;
                }
                return false;
            };
            // These are Lua C library registrations, not reflected UFunctions.
            if (code.Contains(words[i+1])) {
                const auto record = [&](uintptr_t& slot) {
                    if (slot && slot != words[i+1]) duplicate_resolution_function = true;
                    slot = words[i+1];
                };
                if (named(i, "GetSupportResolutions_CPP") && nearby("GetSubdirectories_CPP") && nearby("SetCVar_CPP"))
                    record(resolutions.list);
                if (named(i, "tointeger") && nearby("abs") && nearby("floor")) record(resolutions.to_integer);
                if (named(i, "abs") && nearby("tointeger") && nearby("acos")) record(resolutions.absolute);
                if (named(i, "type") && nearby("tointeger") && nearby("tan")) record(resolutions.number_type);
                if (named(i, "sub") && nearby("reverse") && nearby("upper")) record(resolutions.substring);
                if (named(i, "len") && nearby("gsub") && nearby("lower")) record(resolutions.length);
                const auto dialogue_method = [&](uintptr_t& slot) {
                    if (slot && slot != words[i+1]) duplicate_dialogue_function = true;
                    slot = words[i+1];
                };
                if (named(i, "pcall") && nearby("xpcall") && nearby("ipairs")) dialogue_method(dialogue.pcall);
                if (named(i, "xpcall") && nearby("pcall") && nearby("rawget")) dialogue_method(dialogue.xpcall);
                if (named(i, "select") && nearby("pcall") && nearby("rawset")) dialogue_method(dialogue.select);
                if (named(i, "next") && nearby("pcall") && nearby("pairs")) dialogue_method(dialogue.next);
                if (named(i, "rawset") && nearby("pcall") && nearby("rawget")) dialogue_method(dialogue.rawset);
                if (named(i, "rawget") && nearby("pcall") && nearby("rawset")) dialogue_method(dialogue.rawget);
                if (named(i, "ipairs") && nearby("pairs") && nearby("pcall")) dialogue_method(dialogue.ipairs);
                if (named(i, "gmatch") && nearby("gsub") && nearby("sub")) dialogue_method(dialogue.gmatch);
                if (named(i, "close") && named(i+2, "flush") && named(i+4, "input") && named(i+6, "lines")) {
                    dialogue_method(dialogue.io_close);
                    if (code.Contains(words[i+7])) dialogue.io_lines = words[i+7];
                }
            }
            const bool fight = named(i, "IsInFight") && nearby("IsRoleManagerFsmActivated") && nearby("IsRoleManagerReady");
            const bool focus_widget = named(i, "GetCurrentFocusWidget") && nearby("HandleVirtualCursorBeforeTravel");
            const bool dither = named(i, "SetIgnoreDither") && nearby("ResetStrafeCameraOnVehicle")
                && nearby("StopStateEntryPointModify");
            const bool add = named(i, "EnableStateEntryPointModify") && nearby("EnableStateEntryPointModifyByPreset")
                && nearby("GetArmOrigin");
            const bool remove = named(i, "StopStateEntryPointModify") && nearby("ResetAllCameraState")
                && nearby("UnMarkResetCameraRotation");
            std::vector<uintptr_t>* view_method = nullptr;
            if (named(i, "Qm_IsCharacterInNormalLocomotion") && nearby("Qm_HasCurrentCharacter") && nearby("QuickGetOffVehicle"))
                view_method = &locomotion;
            if (named(i, "GetCharacterSpecialMoveState") && nearby("GetCharacterSocketTransform") && nearby("GetCharacterWalkMode"))
                view_method = &special_move;
            if (named(i, "K2_HasCharacterStatesComponent") && nearby("K2_GetActiveTPSOrStrafeState") && nearby("K2_GetLockedScreenPosition"))
                view_method = &character_states;
            if (named(i, "K2_GetActiveTPSOrStrafeState") && nearby("K2_HasCharacterStatesComponent") && nearby("K2_GetLockedScreenPosition"))
                view_method = &get_strafe;
            if (named(i, "Vr_IsRidingState") && nearby("Vr_IsVehicleInFloatState")) view_method = &riding;
            if (named(i, "Vr_GetRidingStateDetail") && nearby("Vr_GetRidingTransitionState")) view_method = &riding_detail;
            if (named(i, "Ca_GetCurrentCharacter") && nearby("Ca_GetCurrentCharacterID")) view_method = &current_character;
            if (named(i, "GetHorseActor") && nearby("GetHeroSkinNameByID")) view_method = &horse;
            if (named(i, "IsIndoorCameraActive") && nearby("GetZoomInfo") && nearby("MarkInBattleZoomInput"))
                view_method = &indoor_camera;
            if (named(i, "SetCameraDitherState") && nearby("GetSPCharacterPawnID") && nearby("SetCharacterChargeAttackEffect"))
                view_method = &material_dither;
            if (named(i, "SetDitherByCameraOption") && nearby("SetEmissiveLightSource") && nearby("SetEnableGravity"))
                view_method = &mesh_dither;
            if (named(i, "GetZoomInfo") && nearby("GetArmOrigin") && nearby("MarkInBattleZoomInput")) view_method = &zoom_info;
            if (named(i, "GetSkeletalMeshPartComponent") && nearby("HasPawnPartVisibilityGroup")) view_method = &mesh_part;
            if (named(i, "DoesSocketExist") && nearby("GetAllSocketNames")) view_method = &socket_exists;
            if (named(i, "GetBoneIndex") && nearby("FindClosestBone_K2")) view_method = &bone_index;
            if (named(i, "GetComponentByClass") && nearby("GetComponentsByInterface")) view_method = &component_by_class;
            if (named(i, "K2_GetActorRotation") && nearby("K2_GetActorLocation")) view_method = &actor_rotation;
            if (named(i, "K2_SetRelativeRotation") && nearby("K2_SetRelativeLocationAndRotation") && nearby("K2_SetRelativeTransform"))
                view_method = &set_relative_rotation;
            if (named(i, "GetSocketLocation") && nearby("GetSocketQuaternion")) view_method = &socket_location;
            if (code.Contains(words[i+1]) && (fight || focus_widget || dither || add || remove || view_method)) {
                // Constructors and exec methods can share names. Keep the
                // candidates until their return contracts can be checked.
                const auto rva = words[i+1] - base;
                const auto it = std::lower_bound(functions.begin(), functions.end(), rva,
                    [](const auto& entry, uintptr_t key) { return entry.BeginAddress < key; });
                if (it != functions.end() && it->BeginAddress == rva && it->EndAddress > rva)
                    (view_method ? *view_method : add ? add_view : remove ? remove_view : dither ? ignore_dither : fight ? in_fight : navigation)
                        .push_back(words[i+1]);
            }
            const bool native = named(i, "IsInViewport") && nearby("IsRendered") && nearby("IsVisible")
                && nearby("K2_AddFieldValueChangedDelegate") && nearby("RemoveFromParent")
                && !nearby("OnPointerEvent__DelegateSignature") && !nearby("OnReply__DelegateSignature");
            const bool script = named(i, "IsVisible") && nearby("GetRenderOpacity") && nearby("ForceVolatile")
                && !nearby("K2_AddFieldValueChangedDelegate");
            if (!native && !script) continue;
            const bool unique = native ? ++widgets == 1 : ++lua == 1;
            const auto method = [&](std::string_view name) -> uintptr_t {
                if (!unique) return 0;
                uintptr_t result = 0;
                for (int j = -1; j <= 1; j += 2) {
                    for (int k = j; k >= -64 && k <= 64; k += j) {
                        const auto index = i + k*2;
                        if (index >= words.size()-1 || !data.Contains(words[index])) break;
                        if (!code.Contains(words[index+1])) continue;
                        if (named(index, name)) {
                            if (result) return 0;
                            result = words[index+1];
                        }
                    }
                }
                return result;
            };
            if (native) {
                paint_geometry = method("GetPaintSpaceGeometry");
                get_opacity = method("GetRenderOpacity"); set_opacity = method("SetRenderOpacity");
                visibility = method("SetVisibility"); hover = method("IsHovered");
                focus = method("HasAnyUserFocus"); descendants = method("HasFocusedDescendants");
            } else {
                lua_hover = method("IsHovered"); lua_keyboard = method("HasKeyboardFocus"); lua_capture = method("HasMouseCapture");
            }
        }
        if (snapping == 1 && snap_values) {
            text_layout.snap = words[snap_index+4];
            text_layout.snap_offset = int32_t(words[snap_index+6] >> 16);
        }
        if (duplicate_resolution_function) resolutions = {};
        if (duplicate_dialogue_function) dialogue = {};
        if (tables) sinks = callback;
    }
};

template<class Reader, class Check>
Bindings Discover(uintptr_t image, Reader read, Check check) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!read(image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || dos.e_lfanew > 0x1000
        || !read(image + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE
        || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC || nt.FileHeader.NumberOfSections > 64) return {};
    Bindings result;
    const Range module{image, image + nt.OptionalHeader.SizeOfImage};
    const auto sections = image + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!read(sections + i*sizeof(section), &section, sizeof(section))) return {};
        const auto address = image + section.VirtualAddress;
        const auto size = section.Misc.VirtualSize;
        if (!module.Contains(address, size) || !(section.Characteristics & IMAGE_SCN_MEM_READ)
            || (section.Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        auto& range = (section.Characteristics & IMAGE_SCN_MEM_EXECUTE) ? result.code : result.data;
        if (size > range.end-range.begin) range = {address, address+size};
    }
    const auto tls = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
    IMAGE_TLS_DIRECTORY64 directory{};
    if (module.Contains(image + tls.VirtualAddress, sizeof(directory))
        && read(image + tls.VirtualAddress, &directory, sizeof(directory)) && module.Contains(directory.AddressOfIndex, sizeof(DWORD)))
        result.tls_index = directory.AddressOfIndex;
    std::vector<RUNTIME_FUNCTION> entries;
    const auto exceptions = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (exceptions.Size && exceptions.Size <= 32*1024*1024 && exceptions.Size % sizeof(RUNTIME_FUNCTION) == 0
        && module.Contains(image + exceptions.VirtualAddress, exceptions.Size)) {
        entries.resize(exceptions.Size/sizeof(RUNTIME_FUNCTION));
        if (read(image + exceptions.VirtualAddress, entries.data(), exceptions.Size)) result.Functions(image, entries);
        else entries.clear();
    }
    const auto size = result.data.end - result.data.begin;
    if (size && size <= 128*1024*1024) {
        std::vector<uintptr_t> words(size/sizeof(uintptr_t));
        if (read(result.data.begin, words.data(), words.size()*sizeof(uintptr_t))) result.Registrations(words, check, entries, image);
    }
    return result;
}
}
