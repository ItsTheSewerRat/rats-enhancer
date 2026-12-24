// SPDX-License-Identifier: MIT
// Native console changes run under callback_mutex on the acknowledged game thread.
#include "console_settings.hpp"
uintptr_t graphics_fight=0;
int32_t graphics_fight_serial=0;

std::atomic<bool> disable_toon_outlines{false};
bool outline_hook_attempted=false,outline_hook_failed=false,outline_hook_installed=false;
std::future<wuwa::outline::Binding> outline_discovery;
std::future<wuwa::outline_strength::Binding> outline_strength_discovery;
bool outline_strength_attempted=false,outline_waiting_for_player=false;
std::string outline_strength_error;
// Windows x64 integer/pointer argument slots, corroborated by the caller and
// callee captures. Forward every slot unchanged, including the five stack slots.
using OutlineVisibility=bool (*)(uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t);
OutlineVisibility outline_original=nullptr;
uint32_t outline_material_slot=0;
bool OutlineVisibilityFilter(uintptr_t proxy,uintptr_t primitive,uintptr_t view,uintptr_t material,
    uintptr_t a5,uintptr_t a6,uintptr_t a7,uintptr_t a8,uintptr_t a9) {
  const bool visible=outline_original(proxy,primitive,view,material,a5,a6,a7,a8,a9);
  if(!visible || (!disable_toon_outlines.load(std::memory_order_relaxed) && wuwa::outline_strength::requested.load(std::memory_order_relaxed)!=0.f))return visible;
  // The original just used this material's same virtual predicate. Its lifetime
  // is owned by the renderer for this invocation; no UObject lookup or scan.
  const auto table=*reinterpret_cast<const uintptr_t*>(material);
  return !reinterpret_cast<bool (*)(uintptr_t)>(*reinterpret_cast<const uintptr_t*>(table+outline_material_slot))(material);
}

namespace browser = wuwa::console::browser;
browser::Catalog cvar_browser;
bool RuntimeNeeded() {
  if(ui_enabled || expand_windowed || presentation_request || presentation_failed ||
     (cvar_browser.visible_until && GetTickCount64()<cvar_browser.visible_until) ||
     disable_toon_outlines.load() || wuwa::outline_strength::requested.load()!=1.f ||
     CameraConfigNeeded() || CameraMotionNeeded() || FadeWorkNeeded())return true;
  return std::any_of(console_graphics_settings.begin(),console_graphics_settings.end(),[](const auto& v){
    return v.owned || (!v.removed && (v.enabled || ((v.refresh || v.poll) && !v.failed)));
  });
}

wuwa::console::Binding graphics_console;
bool graphics_console_checked=false;
std::vector<lgui::Range> graphics_executable,graphics_readable;
std::unordered_map<uintptr_t,wuwa::console::Variable> graphics_interfaces;

uintptr_t LookupGraphicsVariable(const wchar_t* name) {
  uintptr_t table=0;
  if(!graphics_console.manager || !graphics_console.find || !Read(graphics_console.manager,&table,8) ||
      table!=graphics_console.table)return 0;
  return reinterpret_cast<uintptr_t(*)(uintptr_t,const wchar_t*,bool)>(graphics_console.find)(graphics_console.manager,name,true);
}
bool BindGraphicsVariable(uintptr_t address,wuwa::console::Variable* binding) {
  for(const auto kind:{wuwa::console::Kind::Integer,wuwa::console::Kind::Float,wuwa::console::Kind::Boolean,wuwa::console::Kind::String})
    if(wuwa::console::BindVariable(Read,graphics_executable,address,kind,binding))return true;
  return false;
}
uintptr_t FindGraphicsVariable(ConsoleGraphicsSetting* control) {
  const auto address=LookupGraphicsVariable(control->native_name.c_str());
  if(!address){control->status="Not registered";return 0;}
  if(const auto found=graphics_interfaces.find(address);found!=graphics_interfaces.end()){
    control->kind=found->second.kind;
    return address;
  }
  wuwa::console::Variable binding;
  if(BindGraphicsVariable(address,&binding)) {
    control->kind=binding.kind;
    graphics_interfaces.emplace(address,binding);
    return address;
  }
  control->status="Unsupported native interface or value type";
  return 0;
}
const wuwa::console::Variable* GraphicsInterface(uintptr_t address,wuwa::console::Kind kind,uint32_t* flags) {
  const auto found=graphics_interfaces.find(address);
  if(found==graphics_interfaces.end() || found->second.kind!=kind)return nullptr;
  return wuwa::console::Validate(Read,found->second,flags)?&found->second:nullptr;
}
template<class T> T GetConsoleNumber(const console::Variable& binding) {
  return reinterpret_cast<T(*)(uintptr_t)>(binding.getter)(binding.address);
}
template<class T> bool ReadGraphicsValue(uintptr_t address,T* value,uint32_t* flags,wuwa::console::Kind kind=std::is_same_v<T,int>?wuwa::console::Kind::Integer:wuwa::console::Kind::Float) {
  const auto* binding=GraphicsInterface(address,kind,flags);
  if(!binding || (*flags&0x1c))return false;
  *value=GetConsoleNumber<T>(*binding);return true;
}

// A new gameplay HUD is a lifecycle event, not a polling interval.
void RefreshGraphicsForWorld(uintptr_t fight,int32_t serial) {
  if(!fight || (fight==graphics_fight && serial==graphics_fight_serial))return;
  graphics_fight=fight;graphics_fight_serial=serial;
  for(auto& control:console_graphics_settings)control.refresh=true;
}

template<class T> bool WriteGraphicsValue(uintptr_t variable,T value,uint32_t priority,wuwa::console::Kind kind=std::is_same_v<T,int>?wuwa::console::Kind::Integer:wuwa::console::Kind::Float) {
  uint32_t flags=0;
  const auto* binding=GraphicsInterface(variable,kind,&flags);
  if(!binding || (flags&0x1c))return false;
  wchar_t text[48]{};
  if constexpr(std::is_same_v<T,int>)swprintf_s(text,L"%d",value);
  else swprintf_s(text,L"%.9g",static_cast<double>(value));
  const uint32_t write_priority=std::max(flags&0xff000000,priority);
  reinterpret_cast<void(*)(uintptr_t,const wchar_t*,uint32_t)>(binding->setter)(variable,text,write_priority);
  const auto get=[&](uintptr_t object) -> T {
    if(kind==wuwa::console::Kind::Boolean)return static_cast<T>(reinterpret_cast<bool(*)(uintptr_t)>(binding->getter)(object));
    return reinterpret_cast<T(*)(uintptr_t)>(binding->getter)(object);
  };
  if(get(variable)!=value || !Read(variable+binding->flags_offset,&flags,sizeof(flags)) || (flags&0xff000000)!=write_priority)return false;
  if(write_priority!=priority)reinterpret_cast<void(*)(uintptr_t,uint32_t)>(binding->set_flags)(variable,(flags&0x00ffffff)|priority);
  return get(variable)==value && Read(variable+binding->flags_offset,&flags,sizeof(flags)) && (flags&0xff000000)==priority;
}

bool ReadConsoleString(uintptr_t address,std::string* output) {
  struct {uintptr_t data;int32_t count,capacity;} string{};
  if(!Read(address,&string,sizeof(string))
      || string.count<0 || string.capacity<string.count || string.count>kMaxCVarText+1)return false;
  output->clear();
  if(!string.count)return true;
  std::wstring wide(string.count,L'\0');
  if(!Read(string.data,wide.data(),wide.size()*sizeof(wchar_t)) || wide.find(L'\0')!=wide.size()-1)return false;
  if(wide.size()==1)return true;
  const int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),string.count-1,nullptr,0,nullptr,nullptr);
  if(size<=0 || size>kMaxCVarText)return false;
  output->resize(size);
  return WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),string.count-1,output->data(),size,nullptr,nullptr)==size;
}

bool ReadConsoleText(const wuwa::console::Variable& binding,std::string* output) {
  if(binding.inline_string)return ReadConsoleString(binding.address+binding.backing_offset,output);
  uintptr_t backing=0;
  return Read(binding.address+binding.backing_offset,&backing,sizeof(backing)) && ReadConsoleString(backing,output);
}

template<class Values,class Reader,class Writer>
void UpdateConsoleOverride(ConsoleGraphicsSetting& control,Values& values,Reader read,Writer write,uint32_t& flags) {
  using T=decltype(values.value);
  T current{};
  if(!read(current)){control.failed=true;control.status="Read-only or invalid native interface";return;}
  values.current=current;
  const bool observation_only=control.poll && !control.refresh
      && ((!control.enabled && !control.owned) || (control.owned && values.value==values.applied));
  control.poll=false;
  if(observation_only && control.original_valid)return;
  // A priority-only change is not a request to take ownership again. On
  // release the live value and priority still have to match our last write.
  if(control.enabled && control.owned && current==values.applied && current==values.value) {
    control.refresh=false;
    return;
  }
  if(!control.original_valid) {
    values.baseline=current;
    if(!control.value_valid){values.value=current;control.value_valid=true;}
    if constexpr(std::is_same_v<T,double>)if(control.migration_scale!=1) {
      values.value=current*control.migration_scale;
      if(control.migration_cap>0)values.value=std::min(control.value,control.migration_cap);
      control.migration_scale=1;
    }
  }
  if constexpr(std::is_same_v<T,double>){
    if(control.enabled && (!std::isfinite(values.value) || (control.kind==wuwa::console::Kind::Float && std::abs(values.value)>FLT_MAX)
        || (control.kind!=wuwa::console::Kind::Float && (control.value<INT_MIN || control.value>INT_MAX))
        || (control.kind==wuwa::console::Kind::Boolean && control.value!=0 && control.value!=1))) {
      control.failed=true;control.status="Value outside native type range";return;
    }
    if(control.enabled)values.value=control.kind==wuwa::console::Kind::Float?static_cast<double>(static_cast<float>(values.value)):std::trunc(values.value);
  }
  control.status="Ready";
  if(control.owned && (current!=values.applied || (flags&0xff000000)!=control.priority))control.owned=false;
  if(!control.enabled && !control.owned){values.original=current;control.original_priority=flags&0xff000000;control.original_valid=true;control.refresh=false;return;}
  if(!control.owned){values.original=current;control.original_priority=flags&0xff000000;control.original_valid=true;}
  const T& desired=control.enabled?values.value:values.original;
  const uint32_t priority=control.enabled?std::max(control.original_priority,0x08000000u):control.original_priority;
  if(control.owned && current==desired && (flags&0xff000000)==priority){control.owned=control.enabled;control.refresh=false;return;}
  if(!write(desired,priority)) {
    control.failed=true;control.status="Native setter rejected value";
    // Restore the captured state if native readback rejects the change.
    control.owned=true;values.applied=desired;control.priority=priority;
    if(write(values.original,control.original_priority)){control.owned=false;values.current=values.original;}
    return;
  }
  values.current=desired;values.applied=desired;control.priority=priority;control.owned=control.enabled;control.refresh=false;control.failed=false;
}

#include "../menu/alteria_presets.inl"
#include "console_browser.inl"

void ConsoleGraphicsTick() {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::CVars);
  const auto now=GetTickCount64();
  if(cvar_browser.visible_until) {
    if(now<cvar_browser.visible_until)cvar_browser.Tick(browser_source,graphics_console.manager,now);
    else {
      cvar_browser.visible_until=0;
      cvar_browser.building.reset();
      cvar_browser.hover.clear();
      cvar_browser.detail={};
      cvar_browser.SetVisible({});
    }
  }
  // The game can restore CVars after the HUD refresh, or reuse the same HUD.
  // Spread verification across game ticks. Edits and restores never wait for it.
  static uint64_t next_pass=0;
  static size_t cursor=0;
  if(cursor || now>=next_pass) {
    if(!cursor)next_pass=now+1000;
    unsigned budget=8;
    while(cursor<console_graphics_settings.size() && budget) {
      auto& control=console_graphics_settings[cursor++];
      if(!control.enabled || !control.owned || control.removed || control.failed || control.refresh)continue;
      control.refresh=true;
      --budget;
    }
    if(cursor>=console_graphics_settings.size())cursor=0;
  }
  for(auto& control:console_graphics_settings) {
    if(control.removed && !control.owned)continue;
    if(control.failed || (!control.poll && !control.refresh && !control.enabled && !control.owned && control.original_valid)
        || (!control.poll && control.enabled && control.owned && !control.refresh && (control.text || control.value==control.applied)))continue;
    if(!control.variable) {
      if(!graphics_console.manager){control.failed=graphics_console_checked;if(control.failed)control.status="Console interface unavailable";continue;}
      control.variable=FindGraphicsVariable(&control);
      control.description.clear();
      if(!control.variable){control.failed=true;continue;}
      // FConsoleVariableBase stores its registered help FString after the vtable.
      if(!ReadConsoleString(control.variable+sizeof(uintptr_t),&control.description))control.description.clear();
    }
    uint32_t flags=0;
    if(control.kind==wuwa::console::Kind::String) {
      if(control.combined || control.linked_to!=SIZE_MAX || control.widget!=GraphicsWidget::Input){
        control.failed=true;control.status="Strings require a text input";continue;
      }
      if(!control.text) {
        control.text=std::make_unique<CVarText>();
        control.text->value=std::move(control.literal);
        if(control.value_valid && control.text->value.empty())control.value_valid=false;
      }
      const auto* binding=GraphicsInterface(control.variable,control.kind,&flags);
      if(!binding || (flags&0x1c)){control.failed=true;control.status="Read-only or invalid native interface";continue;}
      const auto write=[&](const std::string& value,uint32_t priority) {
        if(value.size()>kMaxCVarText)return false;
        const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.c_str(),-1,nullptr,0);
        if(length<=0)return false;
        std::wstring wide(length,L'\0');
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.c_str(),-1,wide.data(),length))return false;
        if(!wuwa::console::Validate(Read,*binding,&flags) || (flags&0x1c))return false;
        const auto effective=std::max(priority,flags&0xff000000);
        reinterpret_cast<void(*)(uintptr_t,const wchar_t*,uint32_t)>(binding->setter)(binding->address,wide.c_str(),effective);
        std::string actual;
        if(!wuwa::console::Validate(Read,*binding,&flags) || (flags&0xff000000)!=effective || !ReadConsoleText(*binding,&actual) || actual!=value)return false;
        if(effective!=priority)reinterpret_cast<void(*)(uintptr_t,uint32_t)>(binding->set_flags)(binding->address,(flags&0xffffff)|priority);
        return wuwa::console::Validate(Read,*binding,&flags) && (flags&0xff000000)==priority;
      };
      UpdateConsoleOverride(control,*control.text,[&](std::string& current){return ReadConsoleText(*binding,&current);},write,flags);
      continue;
    }
    if(control.text){control.failed=true;control.status="This CVar requires a numeric value";continue;}
    const auto read=[&](double& current) {
      if(control.kind==wuwa::console::Kind::Float){float v=0;if(!ReadGraphicsValue(control.variable,&v,&flags))return false;current=v;}
      else if(control.kind==wuwa::console::Kind::Boolean){bool v=false;if(!ReadGraphicsValue(control.variable,&v,&flags,control.kind))return false;current=v?1:0;}
      else {int v=0;if(!ReadGraphicsValue(control.variable,&v,&flags,control.kind))return false;current=v;}
      return std::isfinite(current);
    };
    const auto write=[&](double v,uint32_t p) {
      return control.kind==wuwa::console::Kind::Float?WriteGraphicsValue(control.variable,static_cast<float>(v),p)
          :WriteGraphicsValue(control.variable,static_cast<int>(v),p,control.kind);
    };
    UpdateConsoleOverride(control,control,read,write,flags);
  }
}

void GraphicsTick() {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Graphics);
  ConsoleGraphicsTick();
  // A saved override can run before the first character materials exist.
  // Allow one more discovery on player arrival, never poll the material list.
  if(wuwa::outline_strength::requested.load()!=1.f && graphics_console_checked && ui_snapshot.complete
      && (!outline_strength_attempted || (outline_waiting_for_player && !ui_snapshot.local_players.empty()))
      && !outline_strength_discovery.valid()) {
    outline_strength_attempted=true;
    outline_waiting_for_player=ui_snapshot.local_players.empty();
    outline_strength_error.clear();
    try {outline_strength_discovery=std::async(std::launch::async,[code=graphics_executable,array=ui_snapshot.object_array,pool=ui_snapshot.name_pool] {
      return wuwa::outline_strength::Resolve(Read,code,lgui::Inspector(Read).OutlineMaterials(array,pool));
    });}catch(...){outline_strength_error="Material discovery failed";}
  }
  if(outline_strength_discovery.valid() && outline_strength_discovery.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
    try {
      auto binding=outline_strength_discovery.get();
      if(!binding.status.empty())outline_strength_error=binding.status;
      else {
        outline_waiting_for_player=false;
        if(!wuwa::outline_strength::Install(std::move(binding)))outline_strength_error="Material hook unavailable";
      }
    } catch(...){outline_strength_error="Material binding failed";}
  }
  if((disable_toon_outlines.load() || wuwa::outline_strength::requested.load()==0.f) && !outline_hook_attempted && graphics_console_checked) {
    outline_hook_attempted=true;
    try {outline_discovery=std::async(std::launch::async,[code=graphics_executable,data=graphics_readable] {
      return wuwa::outline::Resolve(Read,code,data);
    });}catch(...){outline_hook_failed=true;}
  }
  if(outline_discovery.valid() && outline_discovery.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
    wuwa::outline::Binding binding;
    try {binding=outline_discovery.get();}catch(...){outline_hook_failed=true;}
    std::array<uint8_t,16> current{};
    if(binding.entry && Read(binding.entry,current.data(),current.size()) && current==binding.prefix) {
      outline_material_slot=binding.material_slot;
      outline_hook_installed=wuwa::inline_hook::Change(binding.entry,&outline_original,OutlineVisibilityFilter,true);
    }
    outline_hook_failed=!outline_hook_installed;
  }
}
