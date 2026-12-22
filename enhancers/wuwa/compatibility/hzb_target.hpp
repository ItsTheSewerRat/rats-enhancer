// SPDX-License-Identifier: MIT
#pragma once
#include "../core/cpu_timing.hpp"
#include <d3d12.h>
#include <include/reshade.hpp>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace wuwa::hzb_compat {
namespace a=reshade::api;
struct __declspec(uuid("CE3E098B-5FB0-4D1D-8A2C-90C00DAA3CE3")) Device {
  std::mutex mutex;
  std::unordered_set<uint64_t> pipelines;
  // Share membership across command lists. Each bucket holds an exact handle
  // or a collision marker. Only colliding buckets need the full set on bind.
  static constexpr uint64_t collision=UINT64_MAX;
  std::array<std::atomic<uint64_t>,64> buckets{};
  static size_t Bucket(uint64_t handle) {
    auto key=handle>>4;
    key^=key>>17;
    return (key*0x9e3779b97f4a7c15ull)>>58;
  }
  void Publish(uint64_t handle) { // Called under mutex on membership changes only.
    const auto index=Bucket(handle);
    uint64_t value=0;
    for(auto candidate:pipelines)if(Bucket(candidate)==index) {
      if(value){value=collision;break;}
      value=candidate;
    }
    buckets[index].store(value);
  }
  std::unordered_map<uint64_t,a::resource_view> targets;
};
struct __declspec(uuid("C1CDF147-B02F-4939-8E1D-6855BE5E235D")) Command {
  Device* device=nullptr; // Device private data outlives its command lists.
  bool hzb=false,render_pass=false;
  a::resource_view target{},depth{};
};
inline bool IsTestShader(const a::shader_desc& shader) {
  if(!shader.code || shader.code_size<32 || shader.code_size>1024*1024)return false;
  const auto* bytes=static_cast<const uint8_t*>(shader.code);
  if(std::memcmp(bytes,"DXBC",4)!=0)return false;
  uint32_t size=0,chunks=0;std::memcpy(&size,bytes+24,4);std::memcpy(&chunks,bytes+28,4);
  if(size!=shader.code_size || chunks>(size-32)/4)return false;
  // DXIL carries the native entry-point name. No executable or shader hash gate.
  constexpr char name[]="HZBTestPS";
  for(uint32_t i=0;i<chunks;++i){
    uint32_t offset=0,length=0;std::memcpy(&offset,bytes+32+i*4,4);
    if(offset<32+chunks*4 || offset>size-8)return false;
    std::memcpy(&length,bytes+offset+4,4);if(length>size-offset-8)return false;
    if(std::memcmp(bytes+offset,"DXIL",4)==0){
      return std::search(bytes+offset+8,bytes+offset+8+length,name,name+sizeof(name)-1)!=bytes+offset+8+length;
    }
  }
  return false;
}
inline void InitDevice(a::device* device) {
  if(device->get_api()==a::device_api::d3d12 && GetModuleHandleW(L"renodx-wutheringwaves.addon64"))device->create_private_data<Device>();
}
inline void DestroyDevice(a::device* device) {
  if(auto* data=device->get_private_data<Device>()){
    for(const auto& [resource,view]:data->targets)if(view.handle)device->destroy_resource_view(view);
    device->destroy_private_data<Device>();
  }
}
inline void InitCommand(a::command_list* command) {
  if(auto* device=command->get_device()->get_private_data<Device>())command->create_private_data<Command>()->device=device;
}
inline void DestroyCommand(a::command_list* command) {command->destroy_private_data<Command>();}
inline void Reset(a::command_list* command) {
  if(auto* data=command->get_private_data<Command>()){data->hzb=false;data->render_pass=false;data->target={};data->depth={};}
}
inline void InitPipeline(a::device* device,a::pipeline_layout,uint32_t count,const a::pipeline_subobject* sub,a::pipeline pipeline) {
  auto* data=device->get_private_data<Device>();if(!data)return;
  const a::shader_desc* shader=nullptr;
  bool target=false,single_sample=false;
  for(uint32_t i=0;i<count;++i){
    if(!sub[i].data || !sub[i].count)continue;
    if(sub[i].type==a::pipeline_subobject_type::pixel_shader)shader=static_cast<const a::shader_desc*>(sub[i].data);
    if(sub[i].type==a::pipeline_subobject_type::render_target_formats)target=sub[i].count==1 && *static_cast<const a::format*>(sub[i].data)==a::format::b8g8r8a8_unorm;
    if(sub[i].type==a::pipeline_subobject_type::sample_count)single_sample=*static_cast<const uint32_t*>(sub[i].data)==1;
  }
  // Check cheap descriptor fields before searching the DXIL payload.
  if(pipeline.handle && target && single_sample && shader && IsTestShader(*shader)) {
    std::lock_guard lock(data->mutex);
    if(data->pipelines.insert(pipeline.handle).second)data->Publish(pipeline.handle);
  }
}
inline void DestroyPipeline(a::device* device,a::pipeline pipeline) {
  if(auto* data=device->get_private_data<Device>()){std::lock_guard lock(data->mutex);if(data->pipelines.erase(pipeline.handle))data->Publish(pipeline.handle);}
}
inline void BindPipeline(a::command_list* command,a::pipeline_stage stages,a::pipeline pipeline) {
  if(!(uint32_t(stages)&uint32_t(a::pipeline_stage::pixel_shader)))return;
  auto* state=command->get_private_data<Command>();if(!state)return;
  cpu_timing::Scope timing(cpu_timing::Feature::HZB);
  auto* data=state->device;
  const auto cached=data->buckets[Device::Bucket(pipeline.handle)].load();
  if(cached==Device::collision) {
    std::lock_guard lock(data->mutex);
    state->hzb=data->pipelines.contains(pipeline.handle);
  } else state->hzb=cached && cached==pipeline.handle;
}
inline void Targets(a::command_list* command,uint32_t count,const a::resource_view* targets,a::resource_view depth) {
  if(auto* state=command->get_private_data<Command>()){state->target=count==1?targets[0]:a::resource_view{};state->depth=depth;}
}
inline void BeginPass(a::command_list* command,uint32_t,const a::render_pass_render_target_desc*,const a::render_pass_depth_stencil_desc*) {
  if(auto* state=command->get_private_data<Command>())state->render_pass=true;
}
inline void EndPass(a::command_list* command) {if(auto* state=command->get_private_data<Command>())state->render_pass=false;}
inline void DestroyResource(a::device* device,a::resource resource) {
  if(auto* data=device->get_private_data<Device>()){
    std::lock_guard lock(data->mutex);
    if(auto found=data->targets.find(resource.handle);found!=data->targets.end()){
      if(found->second.handle)device->destroy_resource_view(found->second);data->targets.erase(found);
    }
  }
}
inline bool DrawIndexed(a::command_list* command,uint32_t indices,uint32_t instances,uint32_t first,int32_t base,uint32_t instance) {
  const auto* state=command->get_private_data<Command>();
  if(!state || !state->hzb || state->render_pass || !state->target.handle || state->depth.handle)return false;
  cpu_timing::Scope timing(cpu_timing::Feature::HZB);
  auto* device=command->get_device();auto* data=device->get_private_data<Device>();
  // RenoDX's D3D12 fast clone overwrites the descriptor in place. ReShade still
  // identifies the original resource, which is also the game's CPU readback source.
  const auto resource=device->get_resource_from_view(state->target);if(!resource.handle)return false;
  a::resource_view corrected{};
  {
    std::lock_guard lock(data->mutex);
    auto found=data->targets.find(resource.handle);
    if(found==data->targets.end()){
      const auto desc=device->get_resource_desc(resource);
      const auto view=device->get_resource_view_desc(state->target);
      if(desc.type!=a::resource_type::texture_2d || desc.texture.depth_or_layers!=1 || desc.texture.levels!=1 || desc.texture.samples!=1
          || !desc.texture.width || !desc.texture.height || desc.texture.width>1024 || desc.texture.height>1024
          || (desc.texture.format!=a::format::b8g8r8a8_typeless && desc.texture.format!=a::format::b8g8r8a8_unorm)
          || !(uint32_t(desc.usage)&uint32_t(a::resource_usage::copy_source)) || view.format!=a::format::b8g8r8a8_unorm
          || view.type!=a::resource_view_type::texture_2d)return false;
      // The device API creates our view directly, outside addon create-view callbacks.
      // Cache failures too; retry only after this resource is destroyed/recreated.
      device->create_resource_view(resource,a::resource_usage::render_target,view,&corrected);
      found=data->targets.emplace(resource.handle,corrected).first;
    }
    corrected=found->second;
  }
  if(!corrected.handle)return false;
  auto* native=reinterpret_cast<ID3D12GraphicsCommandList*>(command->get_native());
  const D3D12_CPU_DESCRIPTOR_HANDLE target={static_cast<SIZE_T>(corrected.handle)},restore={static_cast<SIZE_T>(state->target.handle)};
  native->OMSetRenderTargets(1,&target,FALSE,nullptr);
  timing.Finish();
  native->DrawIndexedInstanced(indices,instances,first,base,instance);
  native->OMSetRenderTargets(1,&restore,FALSE,nullptr);
  return true;
}
inline void Use(bool attach) {
#define HZB_EVENT(event,handler) if(attach)reshade::register_event<reshade::addon_event::event>(handler);else reshade::unregister_event<reshade::addon_event::event>(handler)
  HZB_EVENT(init_device,InitDevice);HZB_EVENT(destroy_device,DestroyDevice);
  HZB_EVENT(init_command_list,InitCommand);HZB_EVENT(destroy_command_list,DestroyCommand);HZB_EVENT(reset_command_list,Reset);
  HZB_EVENT(init_pipeline,InitPipeline);HZB_EVENT(destroy_pipeline,DestroyPipeline);HZB_EVENT(bind_pipeline,BindPipeline);
  HZB_EVENT(bind_render_targets_and_depth_stencil,Targets);HZB_EVENT(begin_render_pass,BeginPass);HZB_EVENT(end_render_pass,EndPass);
  HZB_EVENT(destroy_resource,DestroyResource);HZB_EVENT(draw_indexed,DrawIndexed);
#undef HZB_EVENT
}
}
