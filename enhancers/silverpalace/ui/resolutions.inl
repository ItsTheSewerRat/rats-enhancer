// SPDX-License-Identifier: MIT
namespace windowed {
resolutions::Lua lua;
std::atomic<HWND> window{};

// Check the preloaded face before asking Lua to load a source asset.
// No engine object or Lua reference crosses the worker boundary.
int ResidentWeight(void* state, ui_capture::Session& reader) {
    namespace font = dialogue::fonts;
    const auto& player = dialogue::player;
    struct Weight {
        std::string asset;
        std::shared_ptr<font_files::ThinFont> job, previous;
        int64_t revision;
        uint32_t generation;
    };
    static std::array<Weight, std::tuple_size_v<decltype(font::paths)>> weights;
    int valid = 0;
    const auto slot = player.to_integer(state,2,&valid);
    if (!valid) return 0;
    if (slot == 0 && player.top(state) == 2) {
        weights = {};
        return 0;
    }
    if (slot < 1 || slot > int(weights.size()) || (player.top(state) != 5 && player.top(state) != 6)) return 0;
    const auto code = player.to_integer(state,3,&valid);
    if (!valid || code < 0 || code > 0xffff) return 0;
    const auto holder = player.to_integer(state,4,&valid);
    if (!valid) return 0;
    const auto revision = player.to_integer(state,5,&valid);
    if (!valid) return 0;
    const auto manager = player.top(state) == 6 ? player.to_integer(state,6,&valid) : 0;
    if (!valid) return 0;
    const auto index = size_t(slot-1);
    int mode, reduction;
    uint32_t generation;
    {
        const std::lock_guard lock(font::mutex);
        if (font::revision != revision || !dialogue::active) return 0;
        generation = font::cache_generation;
        mode = (font::selection.load() >> (4*index)) & 15;
        const auto bits = font::styles[index];
        if (mode == 5 || mode > 6 || !(bits & (1ull << 32))) return 0;
        reduction = int((bits >> 17) & 127);
        if (!reduction || reduction > 100) return 0;
    }
    const char language[] = {char(code >> 8),char(code & 255)};
    const auto faces = ui_capture::FontNames::ForLanguage({language,2});
    const auto asset = faces[mode == 6 ? 4 : mode ? size_t(mode-1) : index].asset;
    auto& weight = weights[index];
    const auto matches = [&](const Weight& entry) {
        return entry.generation == generation && entry.asset == asset && entry.job && entry.job->reduction == reduction
            && (entry.revision == revision || !entry.job->ready.load(std::memory_order_acquire) || !entry.job->output.empty());
    };
    if (!matches(weight)) {
        const auto same = std::find_if(weights.begin(),weights.end(),matches);
        if (same != weights.end()) {
            weight = {asset,same->job,weight.job,revision,generation};
        } else if (weight.job && !weight.job->ready.load(std::memory_order_acquire)) {
            // Bound work during a slider drag. Only start the latest request.
            player.push_integer(state,0);
            return 1;
        } else {
            if (!manager && !holder) return 0;
            auto bytes = manager ? ui_capture::FontNames::Cached(reader,manager,asset)
                                 : ui_capture::FontNames::Resident(reader,holder,asset);
            if (bytes.empty()) return 0;
            auto job = font_files::ThinFont::Start(
                std::make_shared<const std::vector<uint8_t>>(std::move(bytes)),reduction);
            weight = {asset,std::move(job),weight.job,revision,generation};
        }
    }
    if (weight.job->ready.load(std::memory_order_acquire)) player.push_string(state,weight.job->output.c_str());
    else player.push_integer(state,0);
    return 1;
}

// UMG's generated setters update the live Slate widget. Assigning the Lua
// property alone can leave a constructed label at its old height or wrap width.
int TextLayout(void* state, bool resident) {
    const auto& player = dialogue::player;
    const auto& api = engine::bindings.text_layout;
    if (!api.height || !api.bottom || !engine::bindings.predicate || !engine::IsGameThread()) return 0;
    engine::ReadScope reads;
    static std::unique_ptr<ui_capture::Session> reader;
    if (resident) {
        if (!reader) return 0;
        try { return ResidentWeight(state,*reader); }
        catch (...) { return 0; } // Allocation failure keeps the original game face.
    }
    if (player.top(state) == 1) {
        if (!reader) {
            std::unique_lock lock(probe::callback_mutex, std::try_to_lock);
            if (lock) {
                if (!ui_binding_capture) ui_binding_capture = CreateWidgetSession(true);
                if (!ui_binding_capture) return 0;
                if (!ui_binding_capture->Done()) ui_binding_capture->Step(std::chrono::microseconds(400));
                if (ui_binding_capture->Done()) {
                    auto session = CreateWidgetSession(true);
                    if (!session || !session->BindTextLayout(*ui_binding_capture)) return 0;
                    reader = std::move(session);
                }
            }
        }
        if (reader) reader->BeginWidgetRead();
        player.push_integer(state, reader ? 1 : 0);
        return 1;
    }
    if (!reader || player.top(state) != 5) return 0;
    int valid = 0;
    const auto handle = player.to_integer(state, 2, &valid);
    if (!valid) return 0;
    const auto outer = player.to_integer(state, 3, &valid);
    if (!valid) return 0;
    const auto field = player.to_integer(state, 4, &valid);
    if (!valid || field < 0 || field > 7) return 0;
    const bool snap = field == 4 || field == 5, wrap = field >= 6;
    if ((snap && (!api.snap || !api.snap_offset)) || (wrap && (!api.wrap || !api.wrap_offset))) return 0;
    const auto value = player.to_integer(state, 5, &valid);
    if (!valid || value < 0 || value > UINT32_MAX) return 0;
    const auto widget = reader->TextLayoutWidget(handle, outer, api.offset,
                                                 snap ? api.snap_offset : 0, wrap ? api.wrap_offset : 0);
    if (!api.Apply(reinterpret_cast<void*>(widget), field, static_cast<uint32_t>(value))) return 0;
    player.push_integer(state, 1);
    return 1;
}

// The fast tick gets an identity only while the final local camera pass
// is live. A numeric request collects movement state without a view body.
int Gameplay(void* state) {
    namespace view = camera_controls::view;
    namespace third = camera_controls::third;
    if (!runtime_active.load()) return 0;
    const int args = dialogue::player.top(state);
    if (args == 2) {
        int valid = 0;
        const auto mode = dialogue::player.to_integer(state, 1, &valid);
        third::activity.mode = valid && mode >= 0 && mode <= 4 ? static_cast<int>(mode) : -1;
        const auto bars = dialogue::player.to_integer(state, 2, &valid);
        third::bars_status = valid ? static_cast<int>(bars) : -1;
        third::activity.sampled = GetTickCount64();
        return 0;
    }
    const auto finish = [state](int count) {
        const int flags = (third::activity.watch.load() ? 1 : 0) | (third::remove_bars.load() ? 2 : 0);
        if (!flags) return count;
        while (count++ < 4) dialogue::player.push_integer(state, 0);
        dialogue::player.push_integer(state, flags);
        if (!(flags & 1)) return 5;
        // Jump and wheel samples can continue only a fresh dynamic view.
        dialogue::player.push_integer(state, third::activity.Current(GetTickCount64()));
        return 6;
    };
    if (args && framegen::enabled) {
        int valid = 0;
        const auto mode = dialogue::player.to_integer(state, 3, &valid);
        framegen::menu_mode = valid ? static_cast<int>(mode) : 0;
        framegen::sampled = GetTickCount64();
    }
    if (!view::look_active && !view::leaving) {
        if (args) return 0;
        // A temporary gap in camera ownership during possession is distinct
        // from leaving first person or shutting down the runtime.
        if (view::body_requested || !framegen::enabled) {
            dialogue::player.push_integer(state, view::body_requested ? 1 : -2);
            return finish(1);
        }
        // Menu only. Force a fresh sample every 250 ms even without an input event.
        const auto last = framegen::sampled.load();
        dialogue::player.push_integer(state, last && GetTickCount64() - last < 250 ? -1 : 0);
        return finish(1);
    }
    if (!args) {
        if (!view::player.view_actor.empty() && (view::leaving ||
            (view::last_player_view && GetTickCount64() - view::last_player_view < 250))) {
            dialogue::player.push_string(state, view::player.view_actor.c_str());
            dialogue::player.push_string(state, view::player.view_controller.c_str());
            // Possession can precede the input system's switch to Riding.
            dialogue::player.push_integer(state, view::self_shadows);
            dialogue::player.push_integer(state, view::mounted ? 1 : 0);
            return finish(4);
        }
        view::body_status = 0;
        view::player.body_ready = false;
        if (view::leaving && !framegen::enabled) return 0;
        dialogue::player.push_integer(state, 1);
        return finish(1);
    }
    int valid = 0;
    const auto result = dialogue::player.to_integer(state, 2, &valid);
    view::body_status = valid ? static_cast<int>(result) : 0;
    view::player.body_ready = valid && result > 0;
    if (view::mounted || view::leaving) return 0;
    const auto active = dialogue::player.to_integer(state, 1, &valid);
    if (valid) {
        view::player.gameplay_until = active ? GetTickCount64() + 100 : 0;
        if (!active) view::player.movement.landing = 0;
    }
    return 0;
}

int WindowSizes(void* state) {
    if (!dialogue::active.load()) return 0;
    // Keep a confirmed extra size alongside the native ID it supplements.
    // The game can still store and restore its own valid row 103 selection.
    constexpr char key[] = "Windowed.Resolution";
    const auto& player = dialogue::player;
    const int args = player.top(state);
    if (args == 1) {
        char saved[32]{};
        size_t length = sizeof(saved);
        if (!rats::config::Get(kConfigSection, key, saved, &length)) return 0;
        player.push_string(state, saved);
        return 1;
    }
    if (args == 3) {
        int valid = 0;
        const auto id = player.to_integer(state, 1, &valid);
        if (!valid || id < 0 || id > std::ssize(resolutions::presets)) return 0;
        const auto width = player.to_integer(state, 2, &valid);
        if (!valid || width < 0 || width > INT_MAX) return 0;
        const auto height = player.to_integer(state, 3, &valid);
        if (!valid || height < 0 || height > INT_MAX) return 0;
        const rats::windowed::Size size{int(width), int(height)};
        if (!id && !width && !height)
            rats::config::Set(kConfigSection, key, static_cast<const char*>(nullptr));
        else if (id && size.Valid())
            rats::config::Set(kConfigSection, key, (std::to_string(id) + "@" + size.Text()).c_str());
        return 0;
    }
    if (args != 0) return 0;
    static rats::windowed::Display display;
    player.push_string(state, display.List(window.load()));
    return 1;
}

int List(void* state) {
    dialogue::player.Connect(state);
    return lua.Query(state, window.load(), resolutions::MonitorSize);
}

void Install() {
    static unsigned attempts = 0;
    static ULONGLONG retry = 0;
    if (lua.original || attempts >= 10 || !window.load() || GetTickCount64() < retry) return;
    const auto& functions = engine::bindings.resolutions;
    if (!functions.Complete() && !hook_attempted) return;
    retry = GetTickCount64() + 1000;
    ++attempts;
    const char* failure = "Lua bindings unavailable";
    if (lua.Bind(functions)) {
        // Like the engine callback, keep the trampoline alive through runtime
        // recreation. With no window the callback forwards the original call.
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&List), &pinned)) return;
        if (const auto error = dialogue::player.Bind(engine::bindings, lua, Gameplay)) dialogue::status = error;
        else {
            dialogue::player.text_layout = TextLayout;
            dialogue::player.resolutions_list = WindowSizes;
        }
        MH_STATUS status = MH_UNKNOWN;
        if (rats::inline_hook::Change(functions.list, &lua.original, &List, true, &status)) {
            runtime_log.emplace_back("Windowed resolutions: native selector ready");
            return;
        }
        lua.original = nullptr;
        failure = MH_StatusToString(status);
    }
    if (attempts == 10) {
        runtime_log.emplace_back(std::string("Windowed resolutions: using game defaults. ") + failure);
        dialogue::status = "Game settings callback unavailable";
    }
}
}
