// SPDX-License-Identifier: MIT
#pragma once
#include "../engine.hpp"
#include "../ui/capture.hpp"
#include <hde64.h>

namespace silverpalace::camera {
// Recognize UObject::ProcessEvent on the camera and UFunction vtables.
// Match the actual UFunction layout, not a particular slot, register choice
// or a call inside the compiler-generated SetIgnoreDither wrapper.
struct EventShape {
    bool object = false, parameters = false, size = false, returns = false;
    uint32_t tests = 0;
    bool Matches() const {
        // The shipping dispatcher tests the ubergraph and output flags and
        // reads both parameter fields. FUNC_Native is independently required
        // on the reflected function, even if its test is folded into a load.
        return object && parameters && (tests & 0x400000)
            && (((tests & 0x400) && (tests & 0x8000))
                || (size && returns && (tests & (0x400 | 0x8000))));
    }
};

inline EventShape EventContract(const unsigned char* bytes, size_t count, uint32_t flags) {
    EventShape shape;
    // Windows x64 passes the object, UFunction and parameter block in that order.
    int function = -1;
    for (size_t i = 0; i < count;) {
        hde64s op{};
        auto length = hde64_disasm(bytes+i, &op);
        if (!length || length > count-i || (op.flags & F_ERROR)) break;
        i += length;
        const int reg = op.modrm_reg + 8 * op.rex_r;
        const int rm = op.modrm_rm + 8 * op.rex_b;
        if (op.rex_w && op.modrm_mod == 3 && (op.opcode == 0x8b || op.opcode == 0x89)) {
            const int from = op.opcode == 0x8b ? rm : reg;
            const int to = op.opcode == 0x8b ? reg : rm;
            if (to == 3 || to == 5 || to == 6 || to == 7 || to >= 12) {
                if (from == 2 && function < 0) function = to;
                if (from == 1) shape.object = true;
                if (from == 8) shape.parameters = true;
            }
        }
        if (op.opcode == 0xc3 || op.opcode == 0xcc) break;
        if (op.modrm_mod != 2 || (rm != function && !(function < 0 && rm == 2))) continue;
        const auto field = op.disp.disp32;
        // UE checks FUNC_Native, FUNC_UbergraphFunction and FUNC_HasOutParms.
        // Optimized builds may test just the byte containing each bit.
        if (op.modrm_reg == 0 && field >= flags && field < flags+4) {
            uint32_t test = 0;
            if (op.opcode == 0xf7 && field == flags) test = op.imm.imm32;
            if (op.opcode == 0xf6) test = static_cast<uint32_t>(op.imm.imm8) << (8*(field-flags));
            if (test == 0x400 || test == 0x8000 || test == 0x400000) shape.tests |= test;
        }
        if ((op.opcode == 0x0f && op.opcode2 == 0xb7) || (op.p_66 && (op.opcode == 0x8b || op.opcode == 0x83))) {
            shape.size |= field == flags+6;
            shape.returns |= field == flags+8;
        }
    }
    return shape;
}

struct CameraEvent {
    uintptr_t dispatch = 0;
    const char* Bind(uintptr_t system, uintptr_t event, uint32_t flags) {
        dispatch = 0;
        std::array<uintptr_t,128> camera{}, function{};
        const auto table = [](uintptr_t object, auto* entries) {
            uintptr_t address = 0;
            return engine::Read(object, &address, sizeof(address)) && engine::bindings.data.Contains(address, sizeof(*entries))
                && engine::Read(address, entries->data(), sizeof(*entries));
        };
        if (!table(system, &camera) || !table(event, &function))
            return "Camera event table unavailable";
        for (size_t i = 0; i < camera.size(); ++i) {
            const auto method = camera[i];
            if (method != function[i] || !engine::bindings.code.Contains(method)) continue;
            DWORD64 base = 0;
            const auto entry = RtlLookupFunctionEntry(method, &base, nullptr);
            if (!entry || base != engine::image || base + entry->BeginAddress != method || entry->EndAddress <= entry->BeginAddress) continue;
            // Keep HDE's lookahead within the buffer even on a truncated instruction.
            std::array<unsigned char, 2048+16> bytes{};
            const auto count = (std::min<size_t>)(2048, entry->EndAddress - entry->BeginAddress);
            if (!engine::bindings.code.Contains(method, count) || !engine::Read(method, bytes.data(), count)) continue;
            if (!EventContract(bytes.data(), count, flags).Matches()) continue;
            if (dispatch) { dispatch = 0; return "Ambiguous camera event dispatcher"; }
            dispatch = method;
        }
        return dispatch ? nullptr : "Camera event dispatcher not recognized";
    }
};

struct DitherMethod : CameraEvent {
    uint8_t reason = 0;
    const char* Resolve(ui_capture::Session& session) {
        dispatch = 0;
        reason = engine::bindings.dither_reason;
        if (!reason) return "Camera dither reason unavailable";
        if (!session.CameraFunctionCurrent()) return "SetIgnoreDither not found on the active camera";
        if (!session.CameraSignature()) return "SetIgnoreDither parameters not recognized";
        const auto flags = session.CameraFunctionFlagsOffset(engine::bindings.ignore_dither);
        if (!flags) return "SetIgnoreDither native registration mismatch";
        return Bind(session.Camera().address, session.CameraFunction().address, *flags);
    }
    void operator()(uintptr_t system, uintptr_t function, bool ignore) const {
        struct Parameters { uint8_t ignore, reason; } params{static_cast<uint8_t>(ignore), reason};
        static_assert(sizeof(params) == 2);
        using ProcessEvent = void (*)(uintptr_t, uintptr_t, void*);
        reinterpret_cast<ProcessEvent>(dispatch)(system, function, &params);
    }
};
}
