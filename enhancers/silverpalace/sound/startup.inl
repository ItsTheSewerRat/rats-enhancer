// SPDX-License-Identifier: MIT
namespace startup_mix {
using Settings = sound::BankSettings;
enum class Result { Default, Waiting, AlreadyLoaded, Unsupported, Mismatch, Submitted, Rejected };
std::atomic<Result> result{Result::Default};
Settings requested;
std::once_flag prepared;
std::vector<uint8_t> source, copy;

// Only intercept the public memory-copy overloads. A memory-view bank is
// caller-owned and must keep the original address through unload.
template<class... Args> struct CopyLoad {
    using Function = int (*)(const void*,uint32_t,Args...);
    static inline Function original = nullptr;
    static int Load(const void* bytes, uint32_t size, Args... args) {
        if (!bytes || !sound::InitBank::Matches({static_cast<const uint8_t*>(bytes),size}))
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
    static bool Bind(const char* symbol) {
        auto* entry = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(nullptr),symbol));
        if (!entry || !rats::inline_hook::startup_slot) return false;
        return rats::inline_hook::Change(reinterpret_cast<uintptr_t>(entry),&original,&Load,true);
    }
};

void Start() {
    if (!mix.enabled || mix.settings.init == Settings{}) return;
    requested = mix.settings.init;
    if (Audio().BankReady()) { result = Result::AlreadyLoaded; return; }
    result = Result::Waiting;
    using Callback = void (*)(uint32_t,const void*,int,void*);
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&Start),&pinned)) { result = Result::Unsupported; return; }
    bool installed = CopyLoad<uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI@Z");
    installed |= CopyLoad<uint32_t*,uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI1@Z");
    installed |= CopyLoad<Callback,void*,uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIP6AXI0W43@PEAX@Z2AEAI@Z");
    installed |= CopyLoad<Callback,void*,uint32_t*,uint32_t*>::Bind("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIP6AXI0W43@PEAX@Z2AEAI4@Z");
    if (!installed) result = Result::Unsupported;
}

bool Pending() { return (mix.enabled ? mix.settings.init : Settings{}) != requested; }

const char* Status() {
    if (Pending()) return "Restart the game to apply audio HDR and state changes.";
    switch (result.load()) {
    case Result::Default: return "";
    case Result::AlreadyLoaded: return "Wwise initialized before the addon. Original HDR and states active.";
    case Result::Unsupported: return "Wwise initialization callback unavailable.";
    case Result::Mismatch: return "Unknown Init bank. Original HDR and states retained.";
    case Result::Submitted: return "Wwise accepted the customized Init bank request.";
    case Result::Rejected: return "Wwise rejected the customized Init bank. Retried original.";
    case Result::Waiting: return Audio().BankReady() ? "Init bank loaded through another path. Original HDR and states active."
                                                   : "Waiting for Wwise initialization.";
    }
    return "";
}
}
