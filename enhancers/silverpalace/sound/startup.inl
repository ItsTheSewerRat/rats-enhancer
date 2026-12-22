// SPDX-License-Identifier: MIT
namespace startup_mix {
using Settings = sound::BankSettings;
enum class Result { Default, Waiting, Mismatch, Submitted, Rejected };
std::atomic<Result> result{Result::Default};
Settings requested;
std::once_flag prepared;
std::vector<uint8_t> source, copy;
std::atomic<bool> enable_center=false;

struct Routing;
extern Routing routing;
struct Routing {
    std::vector<uint8_t> cached;
    std::atomic<bool> ready=false, live=false;
    static void CALLBACK File(PTP_CALLBACK_INSTANCE,void* context) {
        std::unique_ptr<std::vector<uint8_t>> save(static_cast<std::vector<uint8_t>*>(context));
        // Warm the immutable label index outside the rendering and audio threads.
        try {
            if (!save) sound::Bundle::Labels();
            wchar_t path[32768]{};
            const DWORD count=GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)));
            if (!count || count>=std::size(path)) {
                if (!save) routing.ready.store(true,std::memory_order_release);
                return;
            }
            sound::RoutingCache cache(std::filesystem::path(path).parent_path().parent_path().parent_path());
            if (save) cache.Store(*save);
            else routing.cached=cache.Read();
        } catch (...) {} // A missing or unwritable cache must not affect audio.
        if (!save) routing.ready.store(true,std::memory_order_release);
    }
    void Publish(std::vector<uint8_t> batch) {
        if (!catalog.Read(batch,true)) return;
        runtime_log.emplace_back("Sound: live Wwise Init bank, "+std::to_string(catalog.buses.size())+" buses");
        auto data=std::make_unique<std::vector<uint8_t>>(std::move(batch));
        if (TrySubmitThreadpoolCallback(File,data.get(),nullptr)) data.release();
    }
    void Restore() {
        if (!ready.load(std::memory_order_relaxed) || !ready.exchange(false,std::memory_order_acquire)) return;
        if (!live) {
            const bool local=!cached.empty() && catalog.Seed(cached);
            if (local || catalog.Seed(sound::Bundle::Routing()))
                runtime_log.emplace_back(std::string("Sound: ")+(local ? "cached" : "embedded")+
                    " Wwise routing, "+std::to_string(catalog.buses.size())+" buses");
        }
        cached.clear();
    }
};
Routing routing;

// Observe bank metadata only. The caller retains all media and memory views.
// Parse on the consumer side, never under Wwise's loader lock.
struct Inbox {
    std::mutex mutex;
    std::set<uint64_t> seen;
    std::set<sound::Id> prepared_voices;
    struct Batch { std::vector<uint8_t> data; bool init; };
    std::deque<Batch> queue;
    size_t bytes=0;
    std::atomic<bool> ready=false, overflow=false;
    void Capture(sound::Bytes bank) {
        const auto data=sound::Hierarchy(bank);
        if (data.empty()) return;
        const auto id=sound::InitBank::Word(bank,12);
        if (id==sound::control_bank::bank || id==sound::control_bank::Page(sound::control_bank::bank,1)) return;
        const uint64_t key=uint64_t{id}<<32 | sound::InitBank::Word(bank,16);
        const std::lock_guard lock(mutex);
        if (seen.contains(key)) return;
        if (bytes+data.size()>32*1024*1024 || seen.size()>=65536) {
            overflow=true;
            return;
        }
        const bool init=sound::InitBank::Matches(bank);
        queue.push_back({{data.begin(),data.end()},init});
        if (init) routing.live=true;
        seen.insert(key);
        bytes+=data.size();
        ready=true;
    }
    void Drain() {
        routing.Restore();
        if (!ready) return;
        size_t used=0;
        for (int i=0;i<32 && used<65536;++i) {
            Batch batch;
            {
                const std::lock_guard lock(mutex);
                if (!prepared_voices.empty()) {
                    const auto previous=centers.owners.size();
                    centers.owners.merge(prepared_voices);
                    prepared_voices.clear();
                    if (previous!=centers.owners.size() && mix.enabled && !mix.settings.centers.empty())
                        centers.retry=true;
                }
                if (queue.empty()) { ready=false; break; }
                batch=std::move(queue.front());
                queue.pop_front();
                bytes-=batch.data.size();
                ready=!queue.empty();
            }
            used+=batch.data.size();
            if (batch.init) routing.Publish(std::move(batch.data));
            else catalog.Read(batch.data);
            if (!ready) break;
        }
    }
};
Inbox inbox;
// Memory views retain the caller's address for unload. Only extend copy
// requests, preserving the original bank ID, bank type and completion cookie.
// Asynchronous submissions may outlive Load. Keep immutable metadata buffers
// in the pinned module, sharing repeated submissions of the same bank.
struct AsyncCenters {
    std::mutex mutex;
    size_t size=0;
    std::map<std::pair<sound::Id,sound::Id>,std::vector<uint8_t>> buffers;
    sound::Bytes Keep(std::vector<uint8_t>& data) {
        const auto key=std::pair{sound::InitBank::Word(data,12),sound::InitBank::Word(data,16)};
        const std::lock_guard lock(mutex);
        const auto it=buffers.find(key);
        if (it!=buffers.end()) return it->second==data ? sound::Bytes(it->second) : sound::Bytes{};
        if (data.size()>32*1024*1024-size) return {};
        const auto& retained=buffers.emplace(key,std::move(data)).first->second;
        size+=retained.size();
        return retained;
    }
};
AsyncCenters async_centers;
template<bool view, class... Args> struct LoadBank {
    using Function = int (*)(const void*,uint32_t,Args...);
    static inline Function original = nullptr;
    static int Load(const void* bytes, uint32_t size, Args... args) {
        if (!bytes) return original(bytes,size,args...);
        const sound::Bytes bank{static_cast<const uint8_t*>(bytes),size};
        try { inbox.Capture(bank); } catch (...) { inbox.overflow=true; }
        if constexpr (!view) {
            if (enable_center.load(std::memory_order_relaxed) && !sound::InitBank::Matches(bank)) {
                sound::CenterBank control;
                sound::Bytes data;
                try {
                    if (control.Prepare(bank)) {
                        if constexpr (sizeof...(Args)>2) data=async_centers.Keep(control.bytes);
                        else data=control.bytes;
                    }
                } catch (...) { inbox.overflow=true; }
                if (!data.empty()) {
                    const int rc=original(data.data(),static_cast<uint32_t>(data.size()),args...);
                    if (rc==sound::Engine::success) {
                        try {
                            const std::lock_guard lock(inbox.mutex);
                            inbox.prepared_voices.insert(control.owners.begin(),control.owners.end());
                            inbox.ready=true;
                        } catch (...) { inbox.overflow=true; }
                        return rc;
                    }
                    return original(bytes,size,args...);
                }
            }
        }
        if (view || requested==Settings{} || !sound::InitBank::Matches(bank))
            return original(bytes,size,args...);
        std::call_once(prepared,[&] {
            const auto* begin = static_cast<const uint8_t*>(bytes);
            source.assign(begin,begin+size);
            if (!sound::InitBank::Prepare(source,requested,&copy))
                result = Result::Mismatch;
        });
        if (copy.empty() || bytes == copy.data()) return original(bytes,size,args...);
        if (size != source.size() || std::memcmp(source.data(),bytes,size)) {
            result = Result::Mismatch;
            return original(bytes,size,args...);
        }
        const auto rc = original(copy.data(),static_cast<uint32_t>(copy.size()),args...);
        if (rc == sound::Engine::success) {
            result = Result::Submitted;
            return rc;
        }
        result = Result::Rejected;
        return original(bytes,size,args...);
    }
    static bool Bind(const char* symbol, const char** failure) {
        static bool installed=false;
        if (installed) return true;
        const auto entry=GetProcAddress(GetModuleHandleW(nullptr),symbol);
        MH_STATUS code=MH_UNKNOWN;
        if (entry)
            installed=rats::inline_hook::Change(reinterpret_cast<uintptr_t>(entry),&original,&Load,true,&code);
        if (!installed && !*failure) *failure=entry ? MH_StatusToString(code) : "export unavailable";
        return installed;
    }
};

// The first init_device can belong to a throwaway graphics device. Keep
// startup preferences immutable, but retry any unavailable bank listeners.
std::atomic<unsigned> observers=0;
std::atomic<bool> callbacks_safe=false;
std::atomic<ULONGLONG> retry_listeners=0;
void Listen(bool device=false) {
    constexpr unsigned total=8;
    const auto now=GetTickCount64();
    if (observers==total || (!device && now<retry_listeners)) return;
    static std::mutex binding;
    const std::unique_lock lock(binding,std::try_to_lock);
    if (!lock || observers==total) return;
    static const ULONGLONG started=now;
    static unsigned attempts=0;
    ++attempts;
    retry_listeners=now+(attempts<6 ? 250 : attempts<15 ? 1000 : 10000);
    HMODULE pinned=nullptr;
    if (!callbacks_safe && !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&Listen),&pinned)) {
        if (attempts==1) reshade::log::message(reshade::log::level::warning,"Sound: unable to retain the addon for Wwise callbacks");
        return;
    }
    callbacks_safe=true;
    if (attempts==1) {
        if (!TrySubmitThreadpoolCallback(Routing::File,nullptr,nullptr)) routing.ready=true;
        // Some devices initialize before the first present. Retry the existing
        // bank listeners during that gap, then leave normal refresh in charge.
        TrySubmitThreadpoolCallback([](PTP_CALLBACK_INSTANCE,void*) {
            for (int i=0;i<80 && observers<8 && !routing.live;++i) {
                Sleep(125);
                Listen(true);
            }
        },nullptr,nullptr);
    }
    using Callback = void (*)(uint32_t,const void*,int,void*);
    unsigned installed=0;
    const char* failure=nullptr;
    installed += LoadBank<false,uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI@Z",&failure);
    installed += LoadBank<false,uint32_t*,uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI1@Z",&failure);
    installed += LoadBank<false,Callback,void*,uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIP6AXI0W43@PEAX@Z2AEAI@Z",&failure);
    installed += LoadBank<false,Callback,void*,uint32_t*,uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIP6AXI0W43@PEAX@Z2AEAI4@Z",&failure);
    installed += LoadBank<true,uint32_t*>::Bind("?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI@Z",&failure);
    installed += LoadBank<true,uint32_t*,uint32_t*>::Bind("?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI1@Z",&failure);
    installed += LoadBank<true,Callback,void*,uint32_t*>::Bind("?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIP6AXI0W43@PEAX@Z2AEAI@Z",&failure);
    installed += LoadBank<true,Callback,void*,uint32_t*,uint32_t*>::Bind("?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIP6AXI0W43@PEAX@Z2AEAI4@Z",&failure);
    // Bank exports can become executable partway through the startup retries.
    // Report persistent failures once and log recovery after a warning.
    static unsigned reported=total;
    if (now>=started+10000 && installed!=reported) {
        char line[128];
        if (failure) std::snprintf(line,sizeof(line),"Sound: %u/%u Wwise bank callbacks registered. Retrying (%s)",installed,total,failure);
        reshade::log::message(failure ? reshade::log::level::warning : reshade::log::level::info,
            failure ? line : "Sound: all Wwise bank callbacks registered");
        reported=installed;
    }
    observers=installed;
}

void Start() {
    if (mix.enabled) requested=mix.settings.init;
    enable_center=mix.enabled && Audio().set_rtpc && Audio().reset_rtpc;
    if (requested!=Settings{}) result=Result::Waiting;
}

bool Pending() { return (mix.enabled ? mix.settings.init : Settings{}) != requested; }

const char* Status() {
    if (!observers) return "Retrying Wwise bank callbacks.";
    if (Pending()) return "Restart the game to apply audio HDR and state changes.";
    switch (result.load()) {
    case Result::Default: return "";
    case Result::Mismatch: return "Unknown Init bank. Original HDR and states retained.";
    case Result::Submitted: return "Wwise accepted the customized Init bank request.";
    case Result::Rejected: return "Wwise rejected the customized Init bank. Retried original.";
    case Result::Waiting: return Audio().BankReady() ? "Init bank loaded through another path. Original HDR and states active."
                                                   : "Waiting for Wwise initialization.";
    }
    return "";
}
}
