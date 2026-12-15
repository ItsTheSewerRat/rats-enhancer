// SPDX-License-Identifier: MIT
// All UI state is protected by probe::callback_mutex. Native calls run on GameThread.
std::vector<std::string> runtime_log;
size_t runtime_log_index = 0;
bool ui_enabled = true, whole_ui_hidden = false, ui_restoring = false, ui_failed = false;
uint32_t whole_ui_hotkey = 0;
std::unique_ptr<ui_capture::Session> ui_binding_capture;
std::unique_ptr<ui_hide::NativeTarget> ui_target;
ui_hide::Override ui_override;
std::string ui_hide_status = "Ready";
ULONGLONG ui_next_bind = 0;

std::unique_ptr<ui_capture::Session> CreateWidgetSession(bool root_only) {
    std::vector<ui_capture::Range> ranges;
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    if (!engine::Read(engine::image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || dos.e_lfanew > 0x1000
        || !engine::Read(engine::image + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.NumberOfSections > 32) {
        return nullptr;
    }
    const auto sections = engine::image + dos.e_lfanew + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader;
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!engine::Read(sections + i * sizeof(section), &section, sizeof(section))) continue;
        if ((section.Characteristics & IMAGE_SCN_MEM_WRITE) && !(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)
            && section.VirtualAddress < nt.OptionalHeader.SizeOfImage && section.Misc.VirtualSize <= nt.OptionalHeader.SizeOfImage - section.VirtualAddress)
            ranges.push_back({engine::image + section.VirtualAddress, section.Misc.VirtualSize});
    }
    return std::make_unique<ui_capture::Session>(engine::Read, ranges, engine::image, nt.OptionalHeader.SizeOfImage, root_only);
}
void LogUIHide(const std::string& status) {
    ui_hide_status = status;
    runtime_log.push_back("UI visibility: " + status);
}
void UIHideTick() {
    const bool requested = ui_enabled && whole_ui_hidden && runtime_active.load(std::memory_order_relaxed);
    if (!requested) ui_failed = false;
    if (ui_target) {
        if (requested && !ui_restoring) {
            bool upgraded = false;
            if ((!ui_target->HasOpacity() || !ui_target->VisibilitySetter()) && GetTickCount64() >= ui_next_bind) {
                ui_next_bind = GetTickCount64() + 2000;
                const auto before = ui_target->BindingStatus();
                upgraded = ui_target->RefreshMissing();
                if (upgraded || before != ui_target->BindingStatus())
                    runtime_log.push_back("UI visibility retry: " + ui_target->BindingStatus());
            }
            if (ui_override.Maintain(ui_target.get(), upgraded)) {
                if (upgraded) LogUIHide(ui_override.status);
                return;
            }
        }
        if (requested && !ui_restoring) LogUIHide(ui_override.status);
        ui_restoring = !ui_override.Restore(ui_target.get());
        if (ui_hide_status != ui_override.status) LogUIHide(ui_override.status);
        if (ui_restoring) return;
        ui_target.reset();
        ui_next_bind = GetTickCount64() + (requested ? 100 : 0);
        return;
    }
    if (!requested) {
        // Reflection discovery is also shared by the individual widget controls.
        return;
    }
    if (ui_failed || GetTickCount64() < ui_next_bind) return;
    if (!ui_binding_capture) {
        ui_binding_capture = CreateWidgetSession(true);
        if (!ui_binding_capture) { ui_hide_status = "Image data headers unavailable"; ui_next_bind = GetTickCount64() + 5000; return; }
    }
    if (!ui_binding_capture->Done()) {
        ui_binding_capture->Step();
        ui_hide_status = ui_binding_capture->Status();
        if (!ui_binding_capture->Done()) return;
        if (!ui_binding_capture->MainWidget()) {
            runtime_log.push_back("UI visibility: " + ui_hide_status);
            ui_binding_capture.reset(); ui_next_bind = GetTickCount64() + 5000; return;
        }
        // Metadata stays cached; repeated toggles re-read the manager's root.
    }
    const auto binding = ui_binding_capture->RefreshMainWidget();
    if (!binding) {
        ui_hide_status = "Waiting for the live UI manager and main widget";
        ui_binding_capture.reset(); ui_next_bind = GetTickCount64() + 1000; return;
    }
    ui_target = std::make_unique<ui_hide::NativeTarget>(*binding);
    ui_override = {};
    if (!ui_target->Prepare()) {
        LogUIHide(std::string(ui_target->error) + " " + ui_target->BindingStatus());
        ui_target.reset();
        ui_next_bind = GetTickCount64() + 5000;
        return;
    }
    const bool visibility = ui_target->VisibilitySetter() != 0;
    const bool opacity = ui_target->HasOpacity();
    ui_next_bind = GetTickCount64() + 2000;
    if (!ui_override.Begin(ui_target.get(), visibility, opacity)) {
        LogUIHide(ui_override.status);
        ui_failed = true;
        ui_restoring = ui_override.started;
        if (!ui_restoring) ui_target.reset();
    } else LogUIHide(ui_override.status);
}
