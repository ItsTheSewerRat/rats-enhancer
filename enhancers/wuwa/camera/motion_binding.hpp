// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <MinHook.h>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <array>
#include <string>
#include "../core/inline_hook.hpp"
#include "wuwa_generated/camera_bridge.hpp"

namespace wuwa::camera_motion {
struct CombatUiEntry {uintptr_t root=0;int32_t action=0,padding=0;std::array<uintptr_t,2> hover{};bool operator==(const CombatUiEntry&)const=default;};
static_assert(sizeof(CombatUiEntry)==32);
struct Binding {
  using CombatUi = int(*)(CombatUiEntry*,int);
  CombatUi combat_ui=nullptr,combat_menu=nullptr;bool combat_ui_checked=false;
  using UiRoots = void(*)(uintptr_t*,uintptr_t*);
  UiRoots ui_roots=nullptr;bool ui_roots_checked=false;
  using Invoke = void*(*)(void*,void*,void**,void**);
  void* domain=nullptr;void* configure=nullptr;void* game_image=nullptr;
  std::array<void*,6> methods{};
  using Control=int(*)(int);
  Control fade_control=nullptr;
  int(*presentation)(int,const char*,HWND,int*)=nullptr;
  bool fade_checked=false,resolution_checked=false;
  unsigned allocation_attempts=0;bool waiting_allocation=false;
  std::array<void*,6> originals{},targets{};
  Invoke invoke=nullptr;
  void*(*attach)(void*)=nullptr;
  void(*detach)(void*)=nullptr;
  bool ready=false,enabled=false,waiting_runtime=true;
  std::string status="Mono exports unavailable";
  std::array<std::array<unsigned char,5>,6> vanilla{},patched{};
};
// Exported Mono APIs own metadata layout and JIT resolution. No private offsets.
inline Binding Bind(Binding result,int selection,HWND (*window)()) {
  result.waiting_allocation=false;
  const auto module=GetModuleHandleW(L"coreclr.dll");if(!module)return result;
#define MONO(name,signature) const auto name=reinterpret_cast<signature>(GetProcAddress(module,#name));if(!name)return result
  MONO(mono_get_root_domain,void*(*)());
  MONO(mono_thread_attach,void*(*)(void*));
  MONO(mono_thread_detach,void(*)(void*));
  MONO(mono_assembly_foreach,void(*)(void(*)(void*,void*),void*));
  MONO(mono_assembly_get_image,void*(*)(void*));
  MONO(mono_image_get_name,const char*(*)(void*));
  MONO(mono_class_from_name,void*(*)(void*,const char*,const char*));
  MONO(mono_class_get_type,void*(*)(void*));
  MONO(mono_type_get_object,void*(*)(void*,void*));
  MONO(mono_class_get_method_from_name,void*(*)(void*,const char*,int));
  MONO(mono_method_get_class,void*(*)(void*));
  MONO(mono_method_signature,void*(*)(void*));
  MONO(mono_signature_get_param_count,uint32_t(*)(void*));
  MONO(mono_signature_is_instance,int(*)(void*));
  MONO(mono_signature_get_return_type,void*(*)(void*));
  MONO(mono_signature_get_params,void*(*)(void*,void**));
  MONO(mono_type_get_type,int(*)(void*));
  MONO(mono_compile_method,void*(*)(void*));
  MONO(mono_jit_info_table_find,void*(*)(void*,void*));
  MONO(mono_jit_info_get_method,void*(*)(void*));
  MONO(mono_jit_info_get_code_start,void*(*)(void*));
  MONO(mono_jit_info_get_code_size,int(*)(void*));
  MONO(mono_image_open_from_data_full,void*(*)(char*,uint32_t,int,int*,int));
  MONO(mono_assembly_load_from_full,void*(*)(void*,const char*,int*,int));
  MONO(mono_image_close,void(*)(void*));
  MONO(mono_runtime_invoke,Binding::Invoke);
  MONO(mono_object_unbox,void*(*)(void*));
#undef MONO
  result.status="Mono domain unavailable";
  auto* domain=mono_get_root_domain();if(!domain)return result;
  if(result.domain && result.domain!=domain){result.status="Camera runtime domain changed";result.waiting_runtime=false;return result;}
  result.domain=domain;
  auto* thread=mono_thread_attach(result.domain);if(!thread)return result;
  struct Attachment {void* thread;void(*detach)(void*);~Attachment(){detach(thread);}} attached{thread,mono_thread_detach};
  if(!result.game_image){
  struct Search {decltype(mono_assembly_get_image) image;decltype(mono_image_get_name) name;void* found=nullptr;unsigned count=0;};
  Search search{mono_assembly_get_image,mono_image_get_name};
  mono_assembly_foreach([](void* assembly,void* data) {
    auto& state=*static_cast<Search*>(data);auto* image=state.image(assembly);
    const auto* name=image?state.name(image):nullptr;
    if(name && std::strcmp(name,"Aki.Game")==0){state.found=image;++state.count;}
  },&search);
  result.status="Aki.Game assembly unavailable";
  if(search.count!=1)return result;
  result.game_image=search.found;
  }
  result.waiting_runtime=false;
  result.status="Camera bridge assembly unavailable";
  int status=0;
  auto* image=mono_image_open_from_data_full(reinterpret_cast<char*>(const_cast<unsigned char*>(bridge_image)),sizeof(bridge_image),1,&status,0);
  if(!image || status)return result;
  auto* assembly=mono_assembly_load_from_full(image,"WuWaEnhancer.CameraBridge",&status,0);
  mono_image_close(image);if(!assembly || status)return result;
  result.status="Camera bridge methods unavailable";
  auto* bridge=mono_class_from_name(mono_assembly_get_image(assembly),"WuWaEnhancer","CameraBridge");if(!bridge)return result;
  // A managed guard must be able to forward calls before its target becomes live.
  const auto install_guard=[&](void* method,void* build,void* publish,void** args,int* index) {
    auto* target=mono_compile_method(method);
    auto* info=target?mono_jit_info_table_find(domain,target):nullptr;
    if(!info || mono_jit_info_get_method(info)!=method || mono_jit_info_get_code_start(info)!=target ||
       mono_jit_info_get_code_size(info)<32)return false;
    void* exception=nullptr;
    auto* boxed=mono_runtime_invoke(build,nullptr,args,&exception);
    if(exception || !boxed)return false;
    void* wrapper=nullptr;
    std::memcpy(&wrapper,mono_object_unbox(boxed),sizeof(wrapper));
    MEMORY_BASIC_INFORMATION region{};
    if(!wrapper || !VirtualQuery(wrapper,&region,sizeof(region)) || region.State!=MEM_COMMIT ||
       !(region.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE)))return false;
    const std::lock_guard lock(inline_hook::mutex);
    const auto first=*static_cast<const unsigned char*>(target);
    if(first==0xe9 || first==0xeb || first==0xff)return false;
    const bool initialize=!inline_hook::hooks && !inline_hook::startup_slot;
    if(initialize && MH_Initialize()!=MH_OK)return false;
    void* original=nullptr;
    if(MH_CreateHook(target,wrapper,&original)==MH_OK) {
      void* forward[]={index,&original};
      mono_runtime_invoke(publish,nullptr,index?forward:forward+1,&exception);
      if(!exception && MH_EnableHook(target)==MH_OK) {
        ++inline_hook::hooks;
        return true;
      }
      MH_RemoveHook(target);
    }
    if(initialize)MH_Uninitialize();
    return false;
  };
  if(selection && !result.resolution_checked) {
    result.resolution_checked=true;
    // Bind before the manager restores its cached resolution ID at startup.
    const auto bind_resolution=[&] {
      auto* manager=mono_class_from_name(result.game_image,"","GameSettingsManager");
      auto* startup=mono_class_from_name(mono_assembly_get_image(assembly),"WuWaEnhancer","StartupResolution");
      if(!manager || !startup)return false;
      auto* method=mono_class_get_method_from_name(manager,"ApplyValue",3);
      auto* build=mono_class_get_method_from_name(startup,"Build",3);
      auto* publish=mono_class_get_method_from_name(startup,"SetOriginal",1);
      if(!method || !build || !publish || mono_method_get_class(method)!=manager)return false;
      auto* signature=mono_method_signature(method);
      if(!signature || !mono_signature_is_instance(signature) || mono_signature_get_param_count(signature)!=3 ||
         mono_type_get_type(mono_signature_get_return_type(signature))!=2)return false;
      void* args[]={mono_type_get_object(domain,mono_class_get_type(manager)),&selection,&window};
      return install_guard(method,build,publish,args,nullptr);
    };
    if(!bind_resolution())reshade::log::message(reshade::log::level::warning,"WuWa startup resolution unavailable. Using normal window restore.");
  }
  if(!result.ui_roots_checked) {
    result.ui_roots_checked=true;
    auto* layer=mono_class_from_name(result.game_image,"CSharpScript.Game.Ui","UiLayer");
    auto* roots=mono_class_from_name(mono_assembly_get_image(assembly),"WuWaEnhancer","UiRoots");
    auto* build=roots?mono_class_get_method_from_name(roots,"Build",1):nullptr;
    if(layer && build) {
      void* exception=nullptr;void* args[]={mono_type_get_object(domain,mono_class_get_type(layer))};
      auto* boxed=mono_runtime_invoke(build,nullptr,args,&exception);
      if(boxed && !exception)std::memcpy(&result.ui_roots,mono_object_unbox(boxed),sizeof(result.ui_roots));
    }
  }
  if(!result.combat_ui_checked) {
    result.combat_ui_checked=true;
    auto* manager=mono_class_from_name(result.game_image,"CSharpScript.Game.Ui","UiManager");
    auto* reader=mono_class_from_name(mono_assembly_get_image(assembly),"WuWaEnhancer","CombatUi");
    auto* build=reader?mono_class_get_method_from_name(reader,"Build",1):nullptr;
    if(manager && build) {
      void* exception=nullptr;void* args[]={mono_type_get_object(domain,mono_class_get_type(manager))};
      auto* boxed=mono_runtime_invoke(build,nullptr,args,&exception);
      if(boxed && !exception)std::memcpy(&result.combat_ui,mono_object_unbox(boxed),sizeof(result.combat_ui));
      auto* menu=mono_class_get_method_from_name(reader,"BuildMenu",1);
      if(menu && result.combat_ui) {
        exception=nullptr;boxed=mono_runtime_invoke(menu,nullptr,args,&exception);
        if(boxed && !exception)std::memcpy(&result.combat_menu,mono_object_unbox(boxed),sizeof(result.combat_menu));
      }
    }
  }
  if(!result.fade_checked) {
    result.fade_checked=true;
    auto* menu=mono_class_from_name(result.game_image,"","MenuModel");
    auto* settings=mono_class_from_name(mono_assembly_get_image(assembly),"WuWaEnhancer","Presentation");
    auto* setup=settings?mono_class_get_method_from_name(settings,"BuildWithDisplayState",1):nullptr;
    if(menu && setup) {
      void* exception=nullptr;void* args[]={mono_type_get_object(domain,mono_class_get_type(menu))};
      auto* boxed=mono_runtime_invoke(setup,nullptr,args,&exception);
      if(boxed && !exception)std::memcpy(&result.presentation,mono_object_unbox(boxed),sizeof(result.presentation));
    }
    auto* model=mono_class_from_name(result.game_image,"CSharpScript.Game.Camera","CameraModel");
    auto* fade=mono_class_from_name(mono_assembly_get_image(assembly),"WuWaEnhancer","GameplayFade");
    auto* build=fade?mono_class_get_method_from_name(fade,"Build",1):nullptr;
    if(model && build) {
      void* exception=nullptr;void* args[]={mono_type_get_object(domain,mono_class_get_type(model))};
      auto* boxed=mono_runtime_invoke(build,nullptr,args,&exception);
      if(boxed && !exception)std::memcpy(&result.fade_control,mono_object_unbox(boxed),sizeof(result.fade_control));
      auto* photo=mono_class_get_method_from_name(fade,"BuildPhoto",2);
      auto* publish=mono_class_get_method_from_name(fade,"SetPhotoOriginal",2);
      if(result.fade_control && photo && publish)for(int i=0;i<2;++i) {
        auto* owner=mono_class_from_name(result.game_image,i?"":"CSharpScript.Game.Camera.FightCameraController.SpecialGameplay",
            i?"TsPhotographer":"PhotoCameraCharacterComponent");
        auto* method=owner?mono_class_get_method_from_name(owner,i?"GetCharacterDither":"ComputePlayerDither",i?3:5):nullptr;
        if(!method || mono_method_get_class(method)!=owner)continue;
        void* photo_args[]={mono_type_get_object(domain,mono_class_get_type(owner)),&i};
        if(!install_guard(method,photo,publish,photo_args,&i))
          reshade::log::message(reshade::log::level::warning,i?"Photo character fade unavailable.":"Photo camera fade unavailable.");
      }
    }
  }
  result.status="Camera method metadata mismatch";
  auto* camera=mono_class_from_name(result.game_image,"","FightCameraLogicComponent");if(!camera)return result;
  auto* input=mono_class_from_name(result.game_image,"","CameraInputController");if(!input)return result;
  auto* sequence=mono_class_from_name(result.game_image,"CSharpScript.Game.Camera","SequenceCameraPlayerComponent");
  auto* modifier=mono_class_from_name(result.game_image,"","CameraModifyController");if(!sequence || !modifier)return result;
  const std::array<void*,6> classes={camera,input,camera,sequence,modifier,camera};
  const std::array<int,6> counts={1,1,1,17,12,0},returns={1,1,1,2,8,1};
  const std::array<const char*,6> names={"UpdateActorTransform","UpdateZoomInput","OnAfterTick","PlayCameraSequence","ApplyCameraModify","ApplyConfig"};
  // Reserve each JIT neighborhood before compiling the next method or bridge.
  struct Reservations {
    std::array<void*,6> slots{};bool initialized=false;
    ~Reservations(){
      const std::lock_guard lock(inline_hook::mutex);
      for(auto* slot:slots)if(slot)FreeBuffer(slot);
      if(initialized && !inline_hook::hooks && !inline_hook::startup_slot)MH_Uninitialize();
    }
  } reservations;
  {
    ++result.allocation_attempts;
    const std::lock_guard lock(inline_hook::mutex);
    if(!inline_hook::hooks && !inline_hook::startup_slot) {
      const auto initialized=MH_Initialize();
      if(initialized!=MH_OK){result.status=MH_StatusToString(initialized);return result;}
      reservations.initialized=true;
    }
  }
  for(size_t i=0;i<classes.size();++i) {
    auto* method=result.methods[i]?result.methods[i]:mono_class_get_method_from_name(classes[i],names[i],counts[i]);
    if(!method || mono_method_get_class(method)!=classes[i])return result;
    auto* signature=mono_method_signature(method);void* iterator=nullptr;
    if(!signature || mono_signature_get_param_count(signature)!=static_cast<uint32_t>(counts[i]) || !mono_signature_is_instance(signature)
        || mono_type_get_type(mono_signature_get_return_type(signature))!=returns[i]
        || (i<3 && mono_type_get_type(mono_signature_get_params(signature,&iterator))!=12))return result;
    result.status="Camera JIT identity mismatch";
    auto* entry=result.targets[i]?result.targets[i]:mono_compile_method(method);auto* info=entry?mono_jit_info_table_find(result.domain,entry):nullptr;
    if(!info || mono_jit_info_get_method(info)!=method || mono_jit_info_get_code_start(info)!=entry
        || mono_jit_info_get_code_size(info)<32)return result;
    result.targets[i]=entry;result.methods[i]=method;
    const std::lock_guard lock(inline_hook::mutex);
    reservations.slots[i]=AllocateBuffer(entry);
    if(!reservations.slots[i]){
      result.waiting_allocation=result.allocation_attempts<32;
      result.status=std::string(result.waiting_allocation?"Waiting for camera hook memory: ":"Camera hook allocation failed: ")+names[i];return result;
    }
  }
  auto* build=mono_class_get_method_from_name(bridge,"Build",1);
  auto* set_original=mono_class_get_method_from_name(bridge,"SetOriginal",2);
  result.configure=mono_class_get_method_from_name(bridge,"Configure",15);
  auto* get_entry=mono_class_get_method_from_name(bridge,"GetEntry",1);
  if(!build || !set_original || !get_entry || !result.configure)return result;
  result.status="Camera wrapper creation failed";
  void* arguments[]={mono_type_get_object(result.domain,mono_class_get_type(camera))};void* exception=nullptr;
  if(!arguments[0])return result;
  auto* boxed=mono_runtime_invoke(build,nullptr,arguments,&exception);if(exception || !boxed) {
    const auto text=reinterpret_cast<void*(*)(void*,void**)>(GetProcAddress(module,"mono_object_to_string"));
    const auto utf8=reinterpret_cast<char*(*)(void*)>(GetProcAddress(module,"mono_string_to_utf8"));
    const auto release=reinterpret_cast<void(*)(void*)>(GetProcAddress(module,"mono_free"));
    if(exception && text && utf8 && release) {void* secondary=nullptr;auto* message=text(exception,&secondary);
      if(message && !secondary)if(auto* value=utf8(message)){result.status.assign(value);release(value);}}
    return result;
  }
  std::array<void*,6> wrappers{};
  for(int i=0;i<6;++i) {
    void* args[]={&i};exception=nullptr;
    auto* value=mono_runtime_invoke(get_entry,nullptr,args,&exception);
    if(exception || !value)return result;
    std::memcpy(&wrappers[i],mono_object_unbox(value),sizeof(void*));
    MEMORY_BASIC_INFORMATION region{};
    if(!wrappers[i] || !VirtualQuery(wrappers[i],&region,sizeof(region)) || region.State!=MEM_COMMIT
        || !(region.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE)))return result;
    SIZE_T read=0;
    if(!ReadProcessMemory(GetCurrentProcess(),result.targets[i],result.vanilla[i].data(),5,&read) || read!=5
        || result.vanilla[i][0]==0xe9 || result.vanilla[i][0]==0xeb || result.vanilla[i][0]==0xff)return result;
  }
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&Bind),&pinned))return result;
  const std::lock_guard lock(inline_hook::mutex);
  // Publish every managed forwarding delegate before atomically enabling the hook set.
  size_t created=0;
  for(int i=0;i<6;++i) {
    const auto status=MH_CreateHook(result.targets[i],wrappers[i],&result.originals[i]);
    if(status!=MH_OK){result.status=std::string(names[i])+": "+MH_StatusToString(status);break;}
    ++created;
    void* args[]={&i,&result.originals[i]};exception=nullptr;
    mono_runtime_invoke(set_original,nullptr,args,&exception);
    if(exception){result.status="Camera forwarding setup failed";break;}
  }
  if(created!=6 || exception) {
    for(size_t i=0;i<created;++i)MH_RemoveHook(result.targets[i]);
    return result;
  }
  // Bind disabled; Configure publishes options before enabling all callbacks.
  inline_hook::hooks+=6;
  result.invoke=mono_runtime_invoke;result.attach=mono_thread_attach;result.detach=mono_thread_detach;
  result.ready=true;result.status="Ready";
  return result;
}
inline bool Configure(Binding* binding,bool motion,bool prevent,bool fov,float near_angle,float far_angle,
    float normal_fov,bool disable_skill,bool limits,float min_zoom,float max_zoom,uint32_t game_thread,bool orbit,float near_orbit,float far_orbit,LONG* takeover,bool keep_hooks) {
  if(!binding->ready)return false;
  auto* thread=binding->attach(binding->domain);if(!thread){binding->status="Camera settings thread attach failed";return false;}
  void* args[]={&motion,&prevent,&fov,&near_angle,&far_angle,&normal_fov,&disable_skill,&limits,&min_zoom,&max_zoom,&game_thread,&orbit,&near_orbit,&far_orbit,&takeover};void* exception=nullptr;
  binding->invoke(binding->configure,nullptr,args,&exception);binding->detach(thread);
  if(exception){binding->status="Camera settings invocation failed";return false;}
  const bool enabled=keep_hooks || orbit || motion || prevent || fov || disable_skill || limits;
  if(binding->enabled!=enabled) {
    const std::lock_guard lock(inline_hook::mutex);
    for(size_t i=0;i<6;++i) {
      std::array<unsigned char,5> bytes{};SIZE_T read=0;
      if(!ReadProcessMemory(GetCurrentProcess(),binding->targets[i],bytes.data(),bytes.size(),&read) || read!=bytes.size()
          || bytes!=(binding->enabled?binding->patched[i]:binding->vanilla[i])){binding->status="Camera hook ownership changed";return false;}
    }
    for(size_t i=0;i<6;++i) {
      if((enabled?MH_QueueEnableHook(binding->targets[i]):MH_QueueDisableHook(binding->targets[i]))!=MH_OK) {
        for(size_t j=0;j<i;++j) {if(binding->enabled)MH_QueueEnableHook(binding->targets[j]);else MH_QueueDisableHook(binding->targets[j]);}
        binding->status="Camera hook queue failed";return false;
      }
    }
    if(MH_ApplyQueued()!=MH_OK) {
      for(size_t i=0;i<6;++i) {if(binding->enabled)MH_QueueEnableHook(binding->targets[i]);else MH_QueueDisableHook(binding->targets[i]);}
      MH_ApplyQueued();binding->status="Camera hook activation failed";return false;
    }
    binding->enabled=enabled;
    if(enabled)for(size_t i=0;i<6;++i){SIZE_T read=0;ReadProcessMemory(GetCurrentProcess(),binding->targets[i],binding->patched[i].data(),5,&read);}
  }
  return true;
}
}
