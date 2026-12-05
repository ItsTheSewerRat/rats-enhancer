// SPDX-License-Identifier: MIT
// Included in the addon's private namespace.
namespace shutdown_compat {
using Upgrade = void (*)(reshade::api::device*);
using namespace wuwa::shutdown_binding;
Upgrade original=nullptr;
UpgradeBinding upgrade;
ComLayout proxy;
uintptr_t hdr=0,proxy_vtable=0;
DeviceBinding device_binding;
unsigned devices=0;
bool installed=false,attempted=false,proxy_checked=false;
std::array<unsigned char,16> installed_bytes{};
// Event-driven status only; the overlay never probes device memory.
std::atomic<const char*> runtime_status{"Inactive"};

template<size_t N>
bool Matches(uintptr_t address,const std::array<unsigned char,N>& expected) {
  std::array<unsigned char,N> bytes{};
  return Read(address,bytes.data(),bytes.size()) && bytes==expected;
}

__declspec(noinline) void UpgradeDevice(reshade::api::device* device) {
  const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
  // The validated init_device callback owns the lock; the deferred vector loop does not.
  if(!device || (caller!=upgrade.init_return && caller!=upgrade.deferred_return)) {
    runtime_status.store("Unavailable: unknown caller",std::memory_order_relaxed);
    return original(device);
  }
  const auto api=reinterpret_cast<uintptr_t>(device);
  uintptr_t table=0,com_table=0;
  if(api<device_binding.com_delta || !Read(api,&table,8) || table!=device_binding.api_vtable
      || !Read(api-device_binding.com_delta,&com_table,8) || com_table!=device_binding.com_vtable) {
    runtime_status.store("Unavailable: device validation",std::memory_order_relaxed);
    return original(device);
  }
  const bool acquire=caller==upgrade.deferred_return;
  auto* const device_lock=reinterpret_cast<SRWLOCK*>(device_binding.layout.lock);
  if(acquire)AcquireSRWLockExclusive(device_lock);
  const std::unique_ptr<SRWLOCK,decltype(&ReleaseSRWLockExclusive)> unlock(acquire?device_lock:nullptr,&ReleaseSRWLockExclusive);
  uintptr_t before=0,after=0;unsigned refs=0,current_refs=0;
  const auto counter=api-device_binding.com_delta+device_binding.layout.refs;
  const bool valid=Read(api+upgrade.native_offset,&before,8) && before
      && Read(counter,&refs,sizeof(refs)) && refs>0 && refs<=65536;
  original(device);
  if(!valid || !Read(counter,&current_refs,sizeof(current_refs)) || current_refs!=refs
      || !Read(api+upgrade.native_offset,&after,8) || !after) {
    runtime_status.store("Unavailable: device validation",std::memory_order_relaxed);
    return;
  }
  if(after==before)return;
  runtime_status.store("Unavailable: proxy validation",std::memory_order_relaxed);
  if(!Read(after,&table,8))return;
  if(!proxy_checked) {
    proxy_checked=true;
    Image image;
    if(image.Load(Read,reinterpret_cast<uintptr_t>(GetModuleHandleW(L"sl.interposer.dll")))
        && ComPair(Read,image,table,false,&proxy))proxy_vtable=table;
  }
  uintptr_t native=0;unsigned proxy_refs=0;
  if(table==proxy_vtable && Read(after+proxy.native,&native,8) && native==before
      && Read(after+proxy.refs,&proxy_refs,sizeof(proxy_refs)) && proxy_refs>0 && proxy_refs<=65536) {
    // slUpgradeInterface transfers one reference. Transfer the remaining wrapper
    // references through COM, keeping the underlying reference count unchanged.
    wuwa::device_ownership::Transfer(reinterpret_cast<IUnknown*>(before),reinterpret_cast<IUnknown*>(after),refs);
    unsigned transferred_refs=0;
    runtime_status.store(Read(after+proxy.refs,&transferred_refs,sizeof(transferred_refs)) && transferred_refs==proxy_refs+refs-1
        ? (refs>1?"Applied":"Validated: no transfer needed") : "Applied: count not confirmed",std::memory_order_relaxed);
  }
  return;
}

void Init(reshade::api::device* device) {
  if(device->get_api()!=reshade::api::device_api::d3d12)return;
  ++devices;
  if(installed || attempted)return;
  attempted=true;
  // All enabled modes share the validated Streamline device-upgrade path.
  // This includes the SR and RR variants; mode zero is disabled.
  float framegen_support=0;
  if(!reshade::get_config_value(nullptr,"renodx","FrameGenSupport",framegen_support) || !(framegen_support>0.f)) {
    runtime_status.store("Inactive: FrameGenSupport off",std::memory_order_relaxed);
    return;
  }
  hdr=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"renodx-wutheringwaves.addon64"));
  if(!hdr) {
    runtime_status.store("Inactive: RenoDX not loaded",std::memory_order_relaxed);
    return;
  }
  Image hdr_image,reshade_image;
  upgrade={};device_binding={};proxy={};proxy_vtable=0;proxy_checked=false;
  if(!hdr_image.Load(Read,hdr)) {
    runtime_status.store("Unavailable: RenoDX image",std::memory_order_relaxed);return;
  }
  if(!DiscoverUpgrade(Read,hdr_image,&upgrade)) {
    runtime_status.store("Unavailable: RenoDX upgrade contract",std::memory_order_relaxed);return;
  }
  // The device's vtable identifies its owning module regardless of ReShade's
  // proxy filename or injection method. The ownership contract still validates
  // the getter, COM methods, counter and lock inside that same image.
  uintptr_t api_table=0;
  HMODULE reshade_module=nullptr;
  if(!Read(reinterpret_cast<uintptr_t>(device),&api_table,sizeof(api_table)) || !api_table
      || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
          reinterpret_cast<LPCWSTR>(api_table),&reshade_module)
      || !reshade_image.Load(Read,reinterpret_cast<uintptr_t>(reshade_module))
      || !DiscoverDevice(Read,reshade_image,reinterpret_cast<uintptr_t>(device),upgrade.native_offset,&device_binding)) {
    runtime_status.store("Unavailable: ReShade ownership contract",std::memory_order_relaxed);return;
  }
  original=reinterpret_cast<Upgrade>(upgrade.target);
  runtime_status.store("Ready: awaiting device upgrade",std::memory_order_relaxed);
  if(!wuwa::inline_hook::Change(upgrade.target,&original,&UpgradeDevice,true)) {
    original=nullptr;
    runtime_status.store("Unavailable: hook failed",std::memory_order_relaxed);
    return;
  }
  installed=true;
  Read(upgrade.target,installed_bytes.data(),installed_bytes.size());
}

void Destroy(reshade::api::device* device) {
  if(device->get_api()!=reshade::api::device_api::d3d12 || !devices || --devices)return;
  attempted=false;
  if(!installed)return;
  if(Matches(upgrade.target,installed_bytes) && wuwa::inline_hook::Change(upgrade.target,&original,&UpgradeDevice,false)) {
    installed=false;proxy_checked=false;
    runtime_status.store("Inactive",std::memory_order_relaxed);
    return;
  }
  runtime_status.store("Hook removal failed",std::memory_order_relaxed);
  // A live detour must never point into an unloaded DLL.
  HMODULE pinned{};
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&UpgradeDevice),&pinned);
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(hdr),&pinned);
}
}
