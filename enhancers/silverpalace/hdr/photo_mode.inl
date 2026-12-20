// SPDX-License-Identifier: MIT
namespace photo_mode {
using namespace reshade::api;
namespace fs = std::filesystem;
constexpr char enabled_key[] = "Photo.ExportPNG";
constexpr char preset_key[] = "Photo.RenoDXPreset";
std::atomic<bool> enabled{true}, available{};
std::atomic<int> preset{};
constexpr const char* sections[]{"renodx-preset1","renodx-preset2","renodx-preset3"};

// Check ReShade's addon identity even if the user renamed the file.
bool RendererLoaded() {
    static std::wstring renderer;
    static ULONGLONG retry{};
    if (!renderer.empty() && GetModuleHandleW(renderer.c_str())) return true;
    if (GetTickCount64() < retry) return false;
    retry = GetTickCount64() + 10000;
    HMODULE modules[1024]{};
    DWORD bytes{};
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &bytes)) return false;
    for (size_t i = 0; i < std::min<size_t>(bytes / sizeof(HMODULE), std::size(modules)); ++i) {
        wchar_t path[1024];
        const auto length = GetModuleFileNameW(modules[i], path, DWORD(std::size(path)));
        HMODULE current{};
        if (length < 8 || length >= std::size(path) || _wcsicmp(path + length - 8, L".addon64") ||
            !GetModuleHandleExW(0, path, &current)) continue;
        const auto name = reinterpret_cast<const char* const*>(GetProcAddress(current, "NAME"));
        const auto description = reinterpret_cast<const char* const*>(GetProcAddress(current, "DESCRIPTION"));
        const bool match = name && description && *name && *description &&
            std::string_view(*name) == "RenoDX" && std::string_view(*description) == "RenoDX for Unreal Engine";
        FreeLibrary(current);
        if (match) { renderer = path; return true; }
    }
    return false;
}

// RenoDX exposes the saved values through ReShade, but does not publish
// the currently selected preset index. Never guess between different pairs.
photos::Nits Settings(bool* ambiguous = nullptr) {
    std::array<photos::Nits,3> values{};
    for (size_t i = 0; i < values.size(); ++i) {
        reshade::get_config_value(nullptr, sections[i], "ToneMapGameNits", values[i].white);
        reshade::get_config_value(nullptr, sections[i], "ToneMapPeakNits", values[i].peak);
    }
    return photos::Select(values, preset.load(), ambiguous);
}

struct Job {
    fs::path file;
    photos::Nits nits;
    std::shared_ptr<photos::PreviewRequest> preview;
    HMODULE module{};
};
std::atomic<std::shared_ptr<photos::PreviewRequest>> current;
std::atomic<bool> changed{};
std::atomic<bool> working{};

DWORD WINAPI Worker(void* data) {
    std::unique_ptr<Job> job(static_cast<Job*>(data));
    const auto module = job->module;
    try {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        photos::CapturePhoto(job->file, job->nits, *job->preview, photos::AlbumFolder());
    } catch (...) {}
    job->preview->Cancel();
    working.store(false);
    // FreeLibraryAndExitThread does not unwind C++ objects.
    job.reset();
    FreeLibraryAndExitThread(module, 0);
}

std::mutex mutex;
photos::Watch watch;
std::deque<Job> queue;
swapchain* owner{};
std::atomic<ULONGLONG> next_check{};

void Stop() {
    if (const auto previous = current.exchange({})) {
        previous->Cancel();
        changed.store(true);
    }
    watch.Close();
    queue.clear();
    owner = nullptr;
    next_check = 0;
    available.store(false);
}

void Destroy(swapchain* chain, bool) {
    const std::lock_guard lock(mutex);
    if (owner == chain) Stop();
}

void Present(command_queue*, swapchain* chain, const rect*, const rect*, uint32_t, const rect*) {
    const auto now = GetTickCount64();
    if (now < next_check.load(std::memory_order_relaxed)) return;
    const auto window = windowed::window.load();
    if (!window || window != chain->get_hwnd()) return;
    const std::lock_guard lock(mutex);
    if (now < next_check) return;
    const auto space = chain->get_color_space();
    const bool hdr = space == color_space::hdr10_pq || space == color_space::scrgb;
    const bool loaded = hdr && RendererLoaded();
    if (!loaded || !enabled.load()) {
        if (owner) Stop();
        available.store(loaded);
        next_check = now + 1000;
        return;
    }
    available.store(true);
    owner = chain;
    next_check = now + 150;
    try {
        if (!watch.Active()) {
            wchar_t path[32768]{};
            const DWORD size = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
            if (!size || size >= std::size(path) ||
                !watch.Start(fs::path(path).parent_path().parent_path().parent_path() / L"Saved")) {
                next_check = now + 5000;
                return;
            }
        }
        watch.Poll([&](const fs::path& file) {
            if (std::any_of(queue.begin(), queue.end(), [&](const Job& job) { return job.file == file; })) return;
            const auto nits = Settings();
            if (!photos::Eligible(loaded, hdr, nits)) return;
            auto request = std::make_shared<photos::PreviewRequest>(now);
            queue.push_back({file, nits, request});
            if (const auto previous = current.exchange(request)) previous->Cancel();
            changed.store(true);
        });
        if (queue.empty() || working.load()) return;
        auto job = std::make_unique<Job>(std::move(queue.front()));
        queue.pop_front();
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Worker), &job->module)) return;
        working.store(true);
        if (HANDLE thread = CreateThread(nullptr, 0, Worker, job.get(), 0, nullptr)) {
            job.release();
            CloseHandle(thread);
        } else {
            working.store(false);
            FreeLibrary(job->module);
        }
    } catch (...) { Stop(); }
}

bool Deliver(ui_capture::Session& session, const ui_capture::PhotoScreen& screen, const photos::Preview& pixels) {
    using Receiver = photos::ScreenshotReceiver;
    static Receiver receiver;
    if (!screen.request || !engine::IsGameThread()) return false;
    if (!receiver.Current(screen)) receiver = Receiver::Find(session.PhotoRanges(), screen);
    if (!receiver.list || !engine::bindings.code.Contains(receiver.photo_method) ||
        !engine::bindings.code.Contains(receiver.service_method) ||
        !Receiver::HasCaptureSignature(receiver.photo_table) || !Receiver::HasCaptureSignature(receiver.service_table))
        return false;
    if (!enabled.load() || !available.load() || session.ActivePhoto() != screen || !receiver.Current(screen)) return false;

    // Let the game create the preview texture and handle the Save button.
    const auto count = static_cast<int32_t>(pixels.pixels.size());
    const ui_capture::Array colors{reinterpret_cast<uintptr_t>(pixels.pixels.data()), count, count};
    using Captured = void (*)(uintptr_t, int32_t, int32_t, const ui_capture::Array&);
    reinterpret_cast<Captured>(receiver.photo_method)(screen.photo.address, pixels.width, pixels.height, colors);
    return true;
}

// GameThread only. Never encode or open album files here.
void Tick() {
    static std::shared_ptr<photos::PreviewRequest> request;
    static std::unique_ptr<ui_capture::Session> session;
    static std::optional<ui_capture::PhotoScreen> target;
    static ULONGLONG poll{}, closed{}, candidate{};
    static bool shown{}, saving{};
    if (changed.load(std::memory_order_relaxed) && changed.exchange(false)) {
        request = current.load();
        session.reset();
        target.reset();
        poll = closed = candidate = 0;
        shown = saving = false;
    }
    if (!request) return;
    const auto now = GetTickCount64();
    const auto finish = [] {
        request->Cancel();
        auto expected = request;
        current.compare_exchange_strong(expected, {});
        session.reset();
        request.reset();
    };
    if (!available.load() || !enabled.load() || !runtime_active.load() || !request->Active(now))
        return finish();
    if (request->AwaitingSave() || request->HasCandidate()) {
        if (now < poll) return;
        poll = now + 100;
        const auto status = session->Album(*target);
        if (!status) return finish();
        shown |= status->visible;
        saving |= status->saving;
        if (request->HasCandidate()) {
            if (!candidate) candidate = now;
            if (!status->visible && !status->saving && status->success && request->Confirm()) return finish();
            if (now - candidate >= 5000) return finish();
        } else if (shown && !status->visible && !status->saving) {
            // Allow time for the directory notification on a fast save.
            if (!closed) closed = now;
            if (now - closed >= 1500) {
                if (!saving) request->Discard();
                return finish();
            }
        } else {
            closed = 0;
            if (!shown && now - request->started >= 300000) return finish();
        }
        return;
    }
    if (!session) {
        session = CreateWidgetSession(true);
        if (!session) return finish();
        session->BeginPhotoBinding(ui_binding_capture.get());
    }
    if (!session->Done()) {
        session->Step();
        if (!session->Done()) return;
        target = session->ActivePhoto();
        if (!target) return finish();
    }
    photos::Preview pixels;
    if (!request->Take(now, &pixels)) return;
    if (current.load() != request || session->ActivePhoto() != target ||
        !Deliver(*session, *target, pixels) || !request->Delivered()) finish();
}
}
