// SPDX-License-Identifier: MIT
#pragma once
#include "pipeline_cache_bindings.hpp"
#include "permutation_metadata.hpp"
#include "../core/inline_hook.hpp"
#include <include/reshade.hpp>
#include <atomic>
#include <set>

namespace wuwa::pipeline_cache {
using Hash=std::array<uint8_t,20>;
using Descriptor=std::vector<uint8_t>;
using Precompile=uint8_t(*)(uintptr_t,uintptr_t,uint16_t,const void*,uintptr_t,uintptr_t*,uintptr_t);
inline Binding binding;
inline Precompile original=nullptr;
inline std::atomic<unsigned> d3d12_devices=0;
inline std::atomic<const char*> status="Waiting for device";
inline std::atomic<bool> attempted=false,enabled=false;
inline std::atomic<uint32_t> added=0,rejected=0,shader_count=0;
inline std::set<Hash> compiled_shaders;
inline std::atomic_flag busy=ATOMIC_FLAG_INIT;
inline bool mapped=false,installed=false;
inline uintptr_t cache_owner=0;
inline uint16_t shader_platform=0;
inline int output_device=0;
inline std::map<Hash,std::set<Hash>> counterparts;
inline std::set<Descriptor> submitted;

inline bool ReadCvar(uintptr_t slot,int* value) {
  uintptr_t data=0;std::array<int,2> values{};
  if(!memory::Read(slot,&data,8) || !memory::Read(data,values.data(),sizeof(values)) || values[0]!=values[1])return false;
  *value=values[0];return true;
}
inline bool DecodePointer(uintptr_t field,uintptr_t* result) {
  int64_t encoded=0;if(!memory::Read(field,&encoded,8))return false;
  *result=(encoded&1)?field+(encoded>>1):uintptr_t(encoded);return *result>=0x10000 && *result<0x800000000000ull;
}
template<class T> bool FrozenArray(uintptr_t field,std::vector<T>* values) {
  uintptr_t data=0;int32_t count=0;
  if(!memory::Read(field+8,&count,4) || count<0 || count>131072)return false;
  if(count==0){values->clear();return true;}
  if(!DecodePointer(field,&data))return false;
  values->resize(size_t(count));return memory::Read(data,values->data(),values->size()*sizeof(T));
}
// Native source-file keyed TMap, corroborated by GetShader's hash lookup.
// Follow occupied hash chains; never interpret free sparse slots as sections.
inline bool FindSection(uintptr_t map,uint64_t source,uintptr_t* section) {
  *section=0;std::array<uint8_t,80> header{};
  if(!memory::Read(map,header.data(),header.size()))return false;
  uintptr_t entries=0,heap=0;int32_t count=0,free=0,buckets=0;
  memcpy(&entries,header.data(),8);memcpy(&count,header.data()+8,4);memcpy(&free,header.data()+0x34,4);
  memcpy(&heap,header.data()+0x40,8);memcpy(&buckets,header.data()+0x48,4);
  if(count<0 || count>8192 || free<0 || free>count)return false;if(count==free)return true;
  if(buckets<=0 || buckets>16384 || (buckets&(buckets-1)))return false;
  const uint32_t hash=uint32_t(source)+uint32_t(source>>32)*23;
  int32_t index=-1;if(!memory::Read((heap?heap:map+0x38)+(hash&uint32_t(buckets-1))*4,&index,4))return false;
  for(int hops=0;index!=-1 && hops<=count;++hops){
    if(index<0 || index>=count || hops==count)return false;
    std::array<uint8_t,24> entry{};if(!memory::Read(entries+size_t(index)*24,entry.data(),entry.size()))return false;
    uint64_t key=0;memcpy(&key,entry.data(),8);
    if(key==source){memcpy(section,entry.data()+8,8);return *section!=0;}
    memcpy(&index,entry.data()+16,4);
  }
  return true;
}
inline bool HasOutput(const permutation::Defines& d) {return d.contains(L"DIM_OUTPUT_DEVICE") || d.contains(L"FSR_OUTPUTDEVICE");}
inline bool IsTarget(const permutation::Defines& d,int device) {
  if(auto i=d.find(L"DIM_OUTPUT_DEVICE");i!=d.end() && i->second!=device)return false;
  if(auto i=d.find(L"FSR_OUTPUTDEVICE");i!=d.end()){
    // Engine output-device enum: PQ 1000/2000 nits, then scRGB 1000/2000.
    if(i->second!=(device<5?2:3))return false;
    if(auto n=d.find(L"MAX_ODT_NITS_ENUM");n!=d.end() && n->second!=((device==4 || device==6)?1:0))return false;
    if(auto c=d.find(L"CONVERT_TO_OUTPUT_DEVICE");c!=d.end() && c->second!=1)return false;
  }
  return true;
}
inline void FeatureKey(permutation::Defines* d) {
  d->erase(L"DIM_OUTPUT_DEVICE");d->erase(L"FSR_OUTPUTDEVICE");d->erase(L"MAX_ODT_NITS_ENUM");d->erase(L"CONVERT_TO_OUTPUT_DEVICE");
}

// One bounded walk of loaded native registrations and cooked shader maps.
// No asset scan, bytecode dump, RHI shader creation or gameplay observation.
inline bool BuildCounterparts(uint16_t platform,int device) {
  uintptr_t map=0,node=0;
  if(platform>=256 || !memory::Read(binding.global_maps+size_t(platform)*8,&map,8) || !map
      || !memory::Read(binding.type_list,&node,8) || !node)return false;
  permutation::Program program{memory::Read,binding.image_begin,binding.image_end,binding.int_define,binding.bool_define};
  program.executable=binding.executable;permutation::Machine decoder(&program);
  std::set<uintptr_t> visited;
  std::map<Hash,std::set<Hash>> result;
  size_t total_permutations=0;
  while(node){
    if(visited.size()>=8192 || !visited.insert(node).second)return false;
    std::array<uintptr_t,3> link{};
    if(!memory::Read(node,link.data(),sizeof(link)) || link[2]+binding.type_link!=node)return false;
    const auto type=link[2];node=link[0];
    std::vector<uint8_t> fields(binding.type_link);
    if(!memory::Read(type,fields.data(),fields.size()))return false;
    uint32_t kind=0,count=0,frequency=0;uintptr_t environment=0;uint64_t name=0,source=0;
    memcpy(&kind,fields.data()+binding.type_kind,4);if(kind!=0)continue;
    memcpy(&count,fields.data()+binding.type_count,4);memcpy(&frequency,fields.data()+binding.type_frequency,4);
    memcpy(&environment,fields.data()+binding.type_environment,8);memcpy(&name,fields.data()+binding.type_hash,8);memcpy(&source,fields.data()+binding.type_source,8);
    if(!environment || !count || count>16777216 || frequency>7)continue;
    program.instructions.clear();
    permutation::Defines first;
    const bool decoded=decoder.Run(environment,platform,0,&first);
    if(!HasOutput(first))continue;if(!decoded)return false;
    uintptr_t section=0,content=0,resource=0,table=0,getter=0;
    if(!FindSection(map,source,&section))return false;if(!section)continue;
    if(!memory::Read(section+binding.section_content,&content,8) || !content
        || !memory::Read(section+binding.section_resource,&resource,8) || !memory::Read(resource,&table,8)
        || !memory::Read(table+binding.hash_slot,&getter,8))return false;
    std::vector<uint64_t> names,objects;std::vector<uint32_t> permutations;uintptr_t object_array=0;
    if(!FrozenArray(content+binding.content_types,&names) || !FrozenArray(content+binding.content_permutations,&permutations)
        || !FrozenArray(content+binding.content_shaders,&objects) || names.size()!=permutations.size() || names.size()!=objects.size()
        || !DecodePointer(content+binding.content_shaders,&object_array))return false;
    struct Row {Hash hash;permutation::Defines features;bool target;};
    std::vector<Row> rows;std::map<uint32_t,Hash> hashes;
    std::map<permutation::Defines,std::set<Hash>> targets;
    for(size_t n=0;n<names.size();++n)if(names[n]==name){
      if(permutations[n]>=count || ++total_permutations>65536)return false;
      const int64_t pointer=int64_t(objects[n]);const uintptr_t shader=(pointer&1)?object_array+n*8+(pointer>>1):uintptr_t(pointer);
      uint32_t index=0;if(!memory::Read(shader+binding.shader_index,&index,4) || index>=131072)return false;
      if(!hashes.contains(index)){
        Hash hash{};if(!decoder.ShaderHash(getter,resource,index,&hash))return false;hashes.emplace(index,hash);
      }
      permutation::Defines definitions;
      if(!decoder.Run(environment,platform,permutations[n],&definitions) || !HasOutput(definitions))return false;
      const bool target=IsTarget(definitions,device);FeatureKey(&definitions);
      rows.push_back({hashes.at(index),std::move(definitions),target});
      if(target)targets[rows.back().features].insert(rows.back().hash);
    }
    for(const auto& row:rows){
      const auto found=targets.find(row.features);if(found==targets.end())continue;
      auto& choices=result[row.hash];choices.insert(found->second.begin(),found->second.end());
      if(choices.size()>32 || result.size()>8192)return false;
    }
  }
  if(result.empty())return false;
  counterparts=std::move(result);return true;
}

inline bool Expand(const Descriptor& source,int device,std::vector<Descriptor>* variants) {
  variants->clear();uint32_t kind=0;memcpy(&kind,source.data(),4);if(kind>1)return true;
  std::vector<Descriptor> working;bool matched=false;
  for(auto offset:binding.stages){
    if((kind==0)!=(offset==binding.stages.front()))continue;
    Hash hash{};memcpy(hash.data(),source.data()+offset,hash.size());
    const auto found=counterparts.find(hash);if(found==counterparts.end())continue;
    // Most startup descriptors have no HDR counterpart. Copy only on a match.
    if(!matched){working.push_back(source);matched=true;}
    const auto previous=std::move(working);working.clear();
    for(const auto& target:found->second)for(const auto& row:previous){
      if(working.size()>=128)return false;
      auto copy=row;memcpy(copy.data()+offset,target.data(),target.size());working.push_back(std::move(copy));
    }
  }
  if(!matched)return true;
  uint32_t targets=0;if(kind==1){memcpy(&targets,source.data()+binding.rt_count,4);if(targets>8)return false;}
  // Preserve intermediate target layouts as well as the native HDR output
  // format. No textures are changed; these are additional precompile entries.
  const auto format=device<5?binding.hdr10_format:binding.scrgb_format;
  const size_t count=working.size();
  if(kind==1 && targets==1)for(size_t n=0;n<count;++n)if(working[n][binding.rt_formats]!=format){
    auto copy=working[n];copy[binding.rt_formats]=format;working.push_back(std::move(copy));
  }
  for(auto& row:working)if(row!=source){memset(row.data()+binding.hash_cache,0,4);variants->push_back(std::move(row));}
  return true;
}

inline bool WritableCounter(uintptr_t address) {
  MEMORY_BASIC_INFORMATION info{};
  return !(address&7) && VirtualQuery(reinterpret_cast<const void*>(address),&info,sizeof(info))
      && info.State==MEM_COMMIT && !(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)) && (info.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE))
      && address>=reinterpret_cast<uintptr_t>(info.BaseAddress) && address-reinterpret_cast<uintptr_t>(info.BaseAddress)<=info.RegionSize
      && info.RegionSize-(address-reinterpret_cast<uintptr_t>(info.BaseAddress))>=8;
}
inline uint8_t Compile(uintptr_t self,uintptr_t commands,uint16_t platform,const void* descriptor,uintptr_t preload,uintptr_t* graph,uintptr_t cancellation) {
  // No per-frame or draw hooks. The native OnLoad compiler always passes through.
  uint8_t mode=1;uintptr_t startup=0;
  if(!enabled.load(std::memory_order_relaxed) || !d3d12_devices.load(std::memory_order_relaxed) || !memory::Read(self+binding.mode,&mode,1) || mode!=0
      || !memory::Read(binding.startup,&startup,8) || startup!=self)
    return original(self,commands,platform,descriptor,preload,graph,cancellation);
  if(busy.test_and_set(std::memory_order_acquire)){
    enabled=false;status="Unavailable: concurrent startup compilation";
    return original(self,commands,platform,descriptor,preload,graph,cancellation);
  }
  struct Leave {~Leave(){busy.clear(std::memory_order_release);}} leave;
  try {
    int hdr=0,device=0;
    if(!ReadCvar(binding.hdr,&hdr) || !ReadCvar(binding.output_device,&device) || hdr!=1 || device<3 || device>6){
      enabled=false;status=hdr==1?"Inactive: HDR output mode unavailable":"Inactive: native HDR is off";
    }else if(!mapped){
      status="Preparing HDR counterparts";
      if(!WritableCounter(self+binding.completed) || !BuildCounterparts(platform,device)){enabled=false;status="Unavailable: cooked shader metadata";}
      else {mapped=true;cache_owner=self;shader_platform=platform;output_device=device;status="Ready for HDR precompile";}
    }
    if(enabled.load(std::memory_order_relaxed) && (cache_owner!=self || shader_platform!=platform || output_device!=device)){
      enabled=false;status="Inactive: startup cache changed";
    }
    if(enabled.load(std::memory_order_relaxed)){
      Descriptor source(binding.descriptor_size);std::vector<Descriptor> variants;
      if(!memory::Read(reinterpret_cast<uintptr_t>(descriptor),source.data(),source.size()) || !Expand(source,device,&variants)){
        enabled=false;status="Unavailable: pipeline descriptor";
      }else for(const auto& candidate:variants){
        if(submitted.size()>=4096){enabled=false;status="Unavailable: expansion limit";break;}
        if(!submitted.insert(candidate).second)continue;
        if(!reinterpret_cast<bool(*)(const void*)>(binding.validate)(candidate.data())){++rejected;continue;}
        // Keep the real cache and its native state caches/locks. Only the POD
        // descriptor is copied; ownership of the queued job remains untouched.
        uintptr_t extra_graph=0;
        const auto result=original(self,commands,platform,candidate.data(),preload,&extra_graph,cancellation);
        if(result==0){
          // Native success accounts for one queued descriptor. This additional
          // synchronous call is not a queued job: balance only its increment.
          // Atomic subtraction preserves concurrent native accounting. Elapsed
          // compile time stays included in the engine's batch timing.
          InterlockedDecrement64(reinterpret_cast<volatile LONG64*>(self+binding.completed));
          ++added;status="Applied";
          for(auto field:binding.stages){Hash hash{};memcpy(hash.data(),candidate.data()+field,hash.size());
            if(counterparts.contains(hash))compiled_shaders.insert(hash);
          }
          shader_count.store(uint32_t(compiled_shaders.size()),std::memory_order_relaxed);
        }else if(result==4)break;else ++rejected;
        if(extra_graph || result==2 || result==3){enabled=false;status="Unavailable: asynchronous startup compile";break;}
      }
    }
  }catch(...){enabled=false;status="Unavailable: HDR precompile preparation";}
  return original(self,commands,platform,descriptor,preload,graph,cancellation);
}
// The cache belongs to the engine, not the temporary devices used during
// adapter probing. Keep the binding across those device lifetimes.
inline void Destroy(reshade::api::device* device) {
  if(device->get_api()==reshade::api::device_api::d3d12)d3d12_devices.fetch_sub(1,std::memory_order_relaxed);
}
inline void Shutdown() {
  enabled=false;
  if(installed && inline_hook::Change(binding.precompile,&original,&Compile,false))installed=false;
}
inline bool Begin(reshade::api::device* device) {
  if(device->get_api()!=reshade::api::device_api::d3d12)return false;
  d3d12_devices.fetch_add(1,std::memory_order_relaxed);
  if(attempted.exchange(true))return false;
  status="Unavailable: cache metadata";
  return true;
}
inline void Init(const hdr::Metadata& image) {
  try {
    if(!Resolve(image,&binding)){status=binding.failure;return;}
    enabled=true;
    if(!(installed=inline_hook::Change(binding.precompile,&original,&Compile,true))){
      enabled=false;status="Unavailable: cache hook";return;
    }
    status="No precompile call this launch";
  }catch(...){enabled=false;status="Unavailable: cache initialization";}
}
}
