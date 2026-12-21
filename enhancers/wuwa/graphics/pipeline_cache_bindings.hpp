// SPDX-License-Identifier: MIT
// Startup-cache ABI resolved from named engine metadata and native consumers.
#pragma once
#include "hdr_bindings.hpp"
#include <set>
namespace wuwa::pipeline_cache {
struct Binding {
  const char* failure="Unavailable: cache metadata";
  uintptr_t precompile=0,type_constructor=0,type_list=0,global_maps=0;
  uintptr_t int_define=0,bool_define=0,get_shader=0,get_content_shader=0;
  uintptr_t hdr=0,output_device=0,validate=0,batch=0,startup=0;
  uintptr_t image_begin=0,image_end=0;
  std::vector<std::pair<uintptr_t,uintptr_t>> executable;
  uint32_t mode=0,completed=0,descriptor_size=0,rt_formats=0,rt_count=0,hash_cache=0;
  uint8_t hdr10_format=0,scrgb_format=0;
  std::vector<uint32_t> stages;

  uint32_t type_kind=0,type_name=0,type_hash=0,type_source=0,type_frequency=0,type_count=0,type_environment=0,type_link=0;
  uint32_t section_content=0,content_types=0,content_permutations=0,content_shaders=0;
  uint32_t section_resource=0,shader_index=0,hash_slot=0;
};
inline std::vector<uintptr_t> NamedRoots(const hdr::Metadata& m,const wchar_t* name) {
  const size_t length=(wcslen(name)+1)*2;std::set<uintptr_t> texts,roots;
  for(const auto& s:m.sections)if(!s.executable)for(size_t n=0;n+length<=s.bytes.size();n+=2)
    if(!memcmp(s.bytes.data()+n,name,length))texts.insert(s.address+n);
  for(const auto& s:m.sections)if(s.executable)for(size_t n=0;n+7<=s.bytes.size();++n){
    const auto* p=s.bytes.data()+n;if((p[0]!=0x48 && p[0]!=0x4c) || p[1]!=0x8d || (p[2]&0xc7)!=5)continue;
    int32_t displacement=0;memcpy(&displacement,p+3,4);
    if(texts.contains(s.address+n+7+displacement))if(auto root=m.Root(s.address+n))roots.insert(root);
  }
  return {roots.begin(),roots.end()};
}
inline bool Resolve(Binding* output) {
  *output={};hdr::Metadata m;if(!m.Load())return false;Binding b;
  b.precompile=m.Named(L"FShaderPipelineCache::Precompile PSO Hash:%u");
  hdr::Body precompile;if(!b.precompile || !precompile.Load(b.precompile) || !precompile.Text(L"DX11PrecompileShader") || !precompile.Text(L"D3D11"))return false;
  // The native startup routine accepts complete descriptors. Do not bind a
  // shader creation function or the asynchronous OnLoad queue by resemblance.
  bool mode=false,graphics=false,compute=false;
  for(const auto& i:precompile.code){
    mode|=i.d.opcode==0x80 && i.d.modrm==0x7e && i.d.rex_b && i.d.disp.disp8==0x11 && i.d.imm.imm8==1;
    graphics|=i.d.opcode==0x83 && i.d.modrm==0xf8 && i.d.imm.imm8==1;
    compute|=i.d.opcode==0x8d && i.d.modrm==0x46 && i.d.rex_r && i.d.disp.disp8==4;
  }
  if(!mode || !graphics || !compute)return false;
  output->failure="Unavailable: shader registry";
  hdr::Body constructor;
  const auto definitions=NamedRoots(m,L"DIM_OUTPUT_DEVICE");
  // Environment callbacks are passed to native shader-type registration. Use
  // that metadata edge to find the common registry, without a shader name list.
  for(auto environment:definitions)for(auto root:m.References(environment,0x8d)){
    hdr::Body registration;if(!registration.Load(root) || registration.end-registration.begin>512)continue;
    for(auto call:registration.Calls()){
      hdr::Body body;if(!body.Load(call))continue;
      bool kind=false,name=false;
      for(const auto& i:body.code){kind|=i.d.opcode==0x89 && i.d.modrm==0x51 && !i.d.rex_w;name|=i.d.opcode==0x89 && i.d.modrm==0x49 && i.d.rex_w && i.d.rex_r;}
      if(kind && name){if(!hdr::Unique(call,&b.type_constructor))return false;constructor=std::move(body);}
    }
  }
  if(!b.type_constructor)return false;
  for(size_t n=0;n<constructor.code.size();++n){const auto& i=constructor.code[n];const auto& d=i.d;
    if(d.opcode==0x89 && d.modrm==0x51 && !d.rex_w)b.type_kind=d.disp.disp8;
    if(d.opcode==0x89 && d.modrm==0x49 && d.rex_w && d.rex_r)b.type_name=d.disp.disp8;
    if(d.opcode==0x8d && d.modrm==0x9e && d.rex_b && d.rex_w)b.type_link=d.disp.disp32;
    if(d.opcode==0x89 && d.modrm==0x1d && d.rex_w && !hdr::Unique(i.Relative(),&b.type_list))return false;
    if(n+1==constructor.code.size())continue;
    const auto& next=constructor.code[n+1].d;
    if(d.opcode==0x8b && d.modrm==0x44 && d.sib==0x24 && next.opcode==0x89 && next.modrm==0x46 && next.rex_b){
      if(d.disp.disp8==0x70 && !d.rex_w)b.type_frequency=next.disp.disp8;
      if(d.disp.disp8==0x78 && !d.rex_w)b.type_count=next.disp.disp8;
    }
    if(d.opcode==0x8b && d.rex_w && d.modrm==0x84 && d.sib==0x24 && d.disp.disp32==0x98
        && next.opcode==0x89 && next.rex_b && next.rex_w && next.modrm==0x46)b.type_environment=next.disp.disp8;
    if(d.opcode==0x8d && d.rex_b && d.rex_w && d.modrm==0x4e &&
        (constructor.code[n+1].d.opcode==0xe8 || (n+2<constructor.code.size() && constructor.code[n+2].d.opcode==0xe8))){
      if(!b.type_hash)b.type_hash=d.disp.disp8;else if(!b.type_source)b.type_source=d.disp.disp8;
    }
  }
  // Name/hash/environment fields must remain distinct and inside the same
  // registration object; the list is intrusive and carries its owner pointer.
  if(!b.type_kind || !b.type_name || !b.type_hash || !b.type_source || !b.type_frequency || !b.type_count || !b.type_environment || !b.type_link || !b.type_list
      || b.type_hash>=b.type_source || b.type_source>=b.type_frequency || b.type_count>=b.type_environment || b.type_environment>=b.type_link)return false;

  // Use the named compile definition to bind its native setter, not any shader
  // class or bytecode. Both direct and shared environment helpers use this ABI.
  for(const auto* name:{L"DIM_OUTPUT_DEVICE",L"FSR_OUTPUTDEVICE",L"USE_GRAIN_INTENSITY"}){
    const auto roots=NamedRoots(m,name);uintptr_t setter=0;
    for(auto root:roots){hdr::Body body;if(!body.Load(root))continue;
      for(size_t n=0;n<body.code.size();++n){hdr::Body one;one.code={body.code[n]};if(!one.Text(name))continue;
        for(size_t j=n+1;j<body.code.size() && j<n+10;++j){const auto& call=body.code[j];
          if(call.d.opcode==0xe8 || (call.d.opcode==0xe9 && (call.Target()<body.begin || call.Target()>=body.end))){
            hdr::Body target;
            if(target.Load(call.Target()) && target.Text(name==std::wstring_view(L"USE_GRAIN_INTENSITY")?L"%u":L"%d")
                && !hdr::Unique(call.Target(),&setter))return false;
            break;
          }
        }
      }
    }
    if(!setter)return false;
    if(!hdr::Unique(setter,name==std::wstring_view(L"USE_GRAIN_INTENSITY")?&b.bool_define:&b.int_define))return false;
  }
  if(b.int_define==b.bool_define)return false;
  hdr::Body integer,boolean;if(!integer.Load(b.int_define) || !boolean.Load(b.bool_define))return false;
  bool map=false,format=false;
  for(const auto& i:integer.code)map|=i.d.opcode==0x8d && i.d.modrm==0xa1 && i.d.rex_r && i.d.disp.disp32==0x290;
  for(const auto& i:boolean.code)format|=i.d.opcode==0x8d && i.d.modrm==0x15;
  if(!map || !format)return false;

  output->failure="Unavailable: shader map lookup";
  hdr::Body compile;if(!compile.Load(m.Named(L"CreateGlobalShaderMap")))return false;
  // Corroborate the leaf GetGlobalShaderMap array accessor against the named
  // compile/load routine's writes to that same platform-indexed array.
  for(const auto& s:m.sections)if(s.executable)for(size_t n=0;n+15<s.bytes.size();++n){
    const auto* p=s.bytes.data()+n;
    if(memcmp(p,"\x0f\xb7\xc1\x48\x8d\x0d",6) || memcmp(p+10,"\x48\x8b\x04\xc1\xc3",5))continue;
    int32_t displacement=0;memcpy(&displacement,p+6,4);const auto array=s.address+n+10+displacement;
    unsigned writes=0;
    for(const auto& i:compile.code)if(i.d.opcode==0x89 && i.d.rex_w && i.d.modrm_mod==2 && i.d.modrm_rm==4 && i.d.sib_scale==3 && m.base+i.d.disp.disp32==array)++writes;
    if(writes>=2 && !hdr::Unique(array,&b.global_maps))return false;
  }
  if(!b.global_maps)return false;
  hdr::Body slate;if(!slate.Load(m.Named(L"SlateComposite")))return false;
  for(auto call:slate.Calls()){
    hdr::Body body;if(!body.Load(call) || body.end-body.begin>512)continue;
    bool source=false,name=false;uintptr_t lookup=0;uint32_t content=0;
    for(size_t n=0;n<body.code.size();++n){const auto& i=body.code[n];
      source|=i.d.opcode==0x8b && i.d.rex_w && i.d.rex_b && i.d.modrm==0x78 && i.d.disp.disp8==b.type_source;
      name|=i.d.opcode==0x8d && i.d.rex_w && i.d.modrm==0x55 && i.d.disp.disp8==b.type_hash;
      if(n+1<body.code.size() && i.d.opcode==0x8b && i.d.rex_w && i.d.modrm==0x4b && body.code[n+1].d.opcode==0xe8){content=i.d.disp.disp8;lookup=body.code[n+1].Target();}
    }
    if(!source || !name || !lookup || !content)continue;
    if(!hdr::Unique(call,&b.get_shader) || !hdr::Unique(lookup,&b.get_content_shader))return false;b.section_content=content;
  }
  if(!b.get_shader)return false;
  hdr::Body content;if(!content.Load(b.get_content_shader))return false;
  for(const auto& i:content.code){
    if(i.d.opcode==0x8b && i.d.rex_w && i.d.rex_b && i.d.rex_r && i.d.modrm==0x4a)b.content_types=i.d.disp.disp8;
    if(i.d.opcode==0x8b && i.d.rex_w && i.d.rex_b && !i.d.rex_r && i.d.modrm==0x52){if(!b.content_permutations)b.content_permutations=i.d.disp.disp8;else b.content_shaders=i.d.disp.disp8;}
  }
  if(!b.content_types || b.content_permutations!=b.content_types+16 || b.content_shaders!=b.content_permutations+16)return false;
  uintptr_t get_rhi=0;
  for(size_t n=0;n+2<slate.code.size();++n){
    const auto& index=slate.code[n].d;const auto& resource=slate.code[n+1].d;const auto& call=slate.code[n+2];
    if(index.opcode!=0x8b || index.rex_w || index.modrm_mod!=2 || index.modrm_reg!=2 || index.rex_r
        || resource.opcode!=0x8b || !resource.rex_w || resource.rex_r || resource.modrm_mod!=1 || resource.modrm_reg!=1 || call.d.opcode!=0xe8)continue;
    hdr::Body getter;if(!getter.Load(call.Target()) || getter.end-getter.begin>256)continue;
    bool indexed=false;
    for(const auto& i:getter.code)indexed|=i.d.opcode==0x8d && i.d.rex_w && i.d.rex_r && i.d.modrm==0x34 && i.d.sib==0xed;
    if(!indexed)continue;
    if((b.shader_index && b.shader_index!=index.disp.disp32) || (b.section_resource && b.section_resource!=resource.disp.disp8)
        || !hdr::Unique(call.Target(),&get_rhi))return false;
    b.shader_index=index.disp.disp32;b.section_resource=resource.disp.disp8;
  }
  if(!get_rhi || !b.shader_index || b.shader_index>4096 || !b.section_resource)return false;
  const auto resource_init=m.Named(L"FShaderMapResource_InlineCode::InitRHI got platform %s but it is not compatible with %s");
  if(!resource_init)return false;
  uintptr_t resource_table=0;
  for(const auto& s:m.sections)if(!s.executable)for(size_t n=160;n+8<=s.bytes.size();n+=8){
    uintptr_t pointer=0;memcpy(&pointer,s.bytes.data()+n,8);if(pointer!=resource_init)continue;
    for(size_t distance=8;distance<=160;distance+=8){
      uintptr_t destructor=0;memcpy(&destructor,s.bytes.data()+n-distance,8);
      hdr::Body body;if(!body.Load(destructor))continue;
      const auto table=s.address+n-distance;bool identity=false;
      for(auto owner:m.References(table,0x8d)){
        hdr::Body construction;if(!construction.Load(owner))continue;
        for(size_t k=0;k+1<construction.code.size();++k){const auto& i=construction.code[k];const auto& store=construction.code[k+1].d;
          identity|=i.d.opcode==0x8d && i.d.modrm_mod==0 && i.d.modrm_rm==5 && i.Relative()==table
              && store.opcode==0x89 && store.rex_w && store.modrm_mod==0 && store.modrm_rm!=5;
        }
      }
      if(!identity)continue;
      uint32_t hash_slot=0;
      for(size_t slot=8;slot<distance;slot+=8){
        uintptr_t method=0;memcpy(&method,s.bytes.data()+n-distance+slot,8);
        hdr::Body hash;if(!hash.Load(method) || hash.end-hash.begin>256)continue;
        bool vector=false,tail=false,result=false,bounds=false;
        for(const auto& i:hash.code){
          vector|=i.d.opcode==0x0f && i.d.opcode2==0x11 && i.d.modrm==2;
          tail|=i.d.opcode==0x89 && i.d.modrm==0x4a && i.d.disp.disp8==16;
          result|=i.d.opcode==0x8b && i.d.modrm==0xc2 && i.d.rex_w;
          bounds|=i.d.opcode==0x3b && i.d.rex_r;
        }
        if(vector && tail && result && bounds){if(hash_slot)return false;hash_slot=uint32_t(slot);}
      }
      if(hash_slot){if(!hdr::Unique(table,&resource_table) || (b.hash_slot && b.hash_slot!=hash_slot))return false;b.hash_slot=hash_slot;break;}
    }
  }
  if(!resource_table || !b.hash_slot)return false;
  for(auto root:NamedRoots(m,L"r.HDR.EnableHDROutput")){
    hdr::Body body;if(!body.Load(root) || body.end-body.begin>160)continue;
    if(auto slot=hdr::TypedStore(body);slot && !hdr::Unique(slot,&b.hdr))return false;
  }
  if(!b.hdr)return false;
  for(auto root:NamedRoots(m,L"r.HDR.Display.OutputDevice")){
    hdr::Body body;if(!body.Load(root) || body.end-body.begin>160)continue;
    if(auto slot=hdr::TypedStore(body);slot && !hdr::Unique(slot,&b.output_device))return false;
  }
  if(!b.output_device)return false;

  output->failure="Unavailable: startup cache owner";
  // Both launcher progress functions must read the same cache. A direct
  // getter and a compiler-generated forwarding jump have the same meaning.
  constexpr std::array<std::string_view,2> names={"GetTotalPrecompileShaders","GetRemainPrecompileShaders"};
  std::array<std::set<uintptr_t>,2> texts;
  for(const auto& s:m.sections)if(!s.executable)for(size_t n=0;n<s.bytes.size();++n){
    if(s.bytes[n]!='G')continue;
    for(size_t k=0;k<names.size();++k)if(n+names[k].size()<s.bytes.size() &&
        !memcmp(s.bytes.data()+n,names[k].data(),names[k].size()+1))texts[k].insert(s.address+n);
  }
  std::array<uintptr_t,2> owners{};
  for(const auto& s:m.sections)if(!s.executable)for(size_t n=0;n+16<=s.bytes.size();n+=8){
    uintptr_t pair[2]{};memcpy(pair,s.bytes.data()+n,16);
    const int k=texts[0].contains(pair[0])?0:texts[1].contains(pair[0])?1:-1;
    if(k<0)continue;

    hdr::Body wrapper;if(!wrapper.Load(pair[1]) || wrapper.end-wrapper.begin>128 || !wrapper.Has(0x8b,0x42) || !wrapper.Has(0x89,0x03))continue;
    const auto calls=wrapper.Calls();if(calls.size()!=1)continue;

    auto getter=calls.front();
    for(unsigned depth=0;depth<3;++depth){
      std::array<uint8_t,96> bytes{};
      if(std::none_of(m.sections.begin(),m.sections.end(),[&](const auto& code){
        return code.executable && getter>=code.address && code.bytes.size()>=bytes.size() && getter-code.address<=code.bytes.size()-bytes.size();
      }) || !memory::Read(getter,bytes.data(),bytes.size()))break;
      uintptr_t slot=0;int reg=-1;bool checked=false,guard=false;
      bool jump=false;
      for(size_t at=0;at+16<=bytes.size();){
        hdr::Ins i;i.pc=getter+at;auto& d=i.d;hde64_disasm(bytes.data()+at,&d);if(!d.len || d.flags&F_ERROR)break;
        if(!at && d.opcode==0xe9){getter=i.Target();jump=true;break;}
        at+=d.len;
        if(d.opcode==0xc3 || d.opcode==0xe8 || d.opcode==0xe9)break;
        if(d.opcode==0x8b && d.rex_w && d.modrm_mod==0 && d.modrm_rm==5){
          slot=i.Relative();reg=d.modrm_reg+8*d.rex_r;checked=guard=false;
          continue;
        }
        if(!slot)continue;
        if(d.opcode==0x85 && d.rex_w && d.modrm_mod==3 && d.modrm_reg+8*d.rex_r==reg && d.modrm_rm+8*d.rex_b==reg){
          checked=true;
        }
        if(checked && (d.opcode==0x74 || (d.opcode==0x0f && d.opcode2==0x84)))guard=true;
        if(!guard || d.modrm_rm+8*d.rex_b!=reg || (d.modrm_mod!=1 && d.modrm_mod!=2))continue;
        const auto field=d.modrm_mod==1?uint32_t(d.disp.disp8):d.disp.disp32;
        if(field>=4096 || field<8)continue;

        // Some builds check a state field before loading the count or
        // use a wider counter. The field is never read by the addon.
        // Match the guarded cache owner shared by both reflected getters.
        if(d.opcode!=0x8b && d.opcode!=0x38 && d.opcode!=0x80 && d.opcode!=0x83 &&
            d.opcode!=0x39 && d.opcode!=0x3b && d.opcode!=0xf6 &&
            !(d.opcode==0x0f && (d.opcode2==0xb6 || d.opcode2==0xb7)))continue;
        if((slot&7) || !hdr::Unique(slot,&owners[k]))return false;
        break;
      }
      if(!jump)break;
    }
  }

  if(!owners[0] || owners[0]!=owners[1])return false;
  b.startup=owners[0];
  output->failure="Unavailable: pipeline descriptor";
  b.image_begin=m.base;
  for(const auto& s:m.sections){b.image_end=std::max(b.image_end,s.address+s.bytes.size());if(s.executable)b.executable.emplace_back(s.address,s.address+s.bytes.size());}
  // Graphics/compute share a fixed POD descriptor. Derive its copy boundary
  // from the native batch's first ownership field, never copy the queued job.
  for(const auto& section:m.sections)if(section.executable)for(size_t n=0;n+5<=section.bytes.size();++n){
    if(section.bytes[n]!=0xe8)continue;int32_t delta=0;memcpy(&delta,section.bytes.data()+n+1,4);
    if(section.address+n+5+delta!=b.precompile)continue;
    hdr::Body batch;if(!batch.Load(m.Root(section.address+n)))continue;
    bool label=false;
    for(const auto& i:batch.code)if(i.d.opcode==0x8d && i.d.modrm_mod==0 && i.d.modrm_rm==5){
      char text[24]{};label|=memory::Read(i.Relative(),text,sizeof(text)) && !memcmp(text,"PrecompilePipelineBatch",24);
    }
    if(!label)continue;if(!hdr::Unique(batch.begin,&b.batch))return false;
    for(size_t k=0;k+3<batch.code.size();++k){const auto& i=batch.code[k];const auto& next=batch.code[k+1];
      if(i.d.opcode==0x8b && i.d.rex_w && i.d.modrm==0x8d && next.d.opcode==0x89 && next.d.modrm==0x74 && next.d.sib==0x24 && next.d.disp.disp8==0x28)
        b.descriptor_size=i.d.disp.disp32;
    }
  }
  if(!b.batch || b.descriptor_size<256 || b.descriptor_size>1024 || (b.descriptor_size&7))return false;
  for(size_t n=0;n<precompile.code.size();++n){const auto& i=precompile.code[n];const auto& d=i.d;
    if(d.opcode==0x80 && d.modrm==0x7e && d.rex_b && d.imm.imm8==1)b.mode=d.disp.disp8;
    if(d.p_lock && d.opcode==0xff && d.modrm==0x86 && d.rex_b && d.rex_w){
      if(b.completed && b.completed!=d.disp.disp32)return false;b.completed=d.disp.disp32;
    }
    if(d.opcode==0x8d && d.rex_w && d.rex_r && d.modrm==0x46){
      const uint32_t field=d.disp.disp8;
      if(field>=4 && field<0xa4 && (field-4)%20==0 && std::find(b.stages.begin(),b.stages.end(),field)==b.stages.end())b.stages.push_back(field);
    }
    if(d.opcode==0x8d && d.rex_w && d.rex_r && d.modrm==0x86 && d.disp.disp32<0xa4 && (d.disp.disp32-4)%20==0
        && std::find(b.stages.begin(),b.stages.end(),d.disp.disp32)==b.stages.end())b.stages.push_back(d.disp.disp32);
    if(n+1<precompile.code.size() && d.opcode==0x8b && d.rex_w && d.modrm==0xce && precompile.code[n+1].d.opcode==0xe8){
      const auto target=precompile.code[n+1].Target();
      if(m.Root(target)!=target)continue;
      std::array<uint8_t,64> bytes{};if(!memory::Read(target,bytes.data(),bytes.size()))continue;
      bool type=false,hash=false;
      for(size_t at=0;at+16<=bytes.size();){hde64s a{};hde64_disasm(bytes.data()+at,&a);if(!a.len || a.flags&F_ERROR)break;at+=a.len;
        type|=a.opcode==0x8b && a.modrm==1;hash|=a.opcode==0x8b && a.rex_w && a.modrm==0x49 && a.disp.disp8==4;
      }
      if(type && hash && !hdr::Unique(target,&b.validate))return false;
    }
    // Eight consecutive render-target formats followed by matching flags and
    // target count. This is the PSO input, not the local RHI initializer.
    if(d.opcode==0x0f && d.opcode2==0xb6 && d.modrm==0x81 && d.disp.disp32<b.descriptor_size){
      unsigned formats=0;uint32_t last=0;size_t at=n;
      for(;at<precompile.code.size() && at<n+33;++at){const auto& a=precompile.code[at].d;
        if(a.opcode==0x0f && a.opcode2==0xb6 && a.modrm==0x81){if(a.disp.disp32!=d.disp.disp32+formats)break;++formats;}
        if(a.opcode==0x8b && a.modrm==0x81 && !a.rex_w)last=a.disp.disp32;
      }
      if(formats==8 && last>d.disp.disp32){b.rt_formats=d.disp.disp32;b.rt_count=last;break;}
    }
  }
  for(auto call:precompile.Calls()){
    hdr::Body body;if(!body.Load(call))continue;uint32_t field=0;unsigned atomic=0;
    for(const auto& i:body.code)if(i.d.p_lock && i.d.opcode==0x0f && i.d.opcode2==0xb1 && !i.d.rex_w && i.d.modrm_mod==2){
      if(field && field!=i.d.disp.disp32){field=0;break;}field=i.d.disp.disp32;++atomic;
    }
    if(atomic==3 && field>b.rt_count+4 && field+4<=b.descriptor_size){
      if(b.hash_cache && b.hash_cache!=field)return false;b.hash_cache=field;
    }
  }
  if(!b.hash_cache)return false;
  // Counter tail occurs after the render-target decoder.
  for(const auto& i:precompile.code)if(i.d.p_lock && i.d.opcode==0xff && i.d.modrm==0x86 && i.d.rex_b && i.d.rex_w){
    if(b.completed && b.completed!=i.d.disp.disp32)return false;b.completed=i.d.disp.disp32;
  }
  std::sort(b.stages.begin(),b.stages.end());
  if(!b.mode || !b.completed || b.completed>4096 || (b.completed&7) || !b.validate || b.stages.size()!=8
      || b.stages.front()!=4 || b.stages.back()+20>=b.rt_formats || b.rt_count+4>b.descriptor_size)return false;
  output->failure="Unavailable: shader map layout";
  // Confirm the lookup ABI before reading native TMap and frozen-array storage.
  hdr::Body lookup;if(!lookup.Load(b.get_shader))return false;
  bool stride=false,next=false,buckets=false,hash_size=false;
  for(const auto& i:lookup.code){
    stride|=i.d.opcode==0x8d && i.d.modrm==4 && i.d.sib==0x49;
    next|=i.d.opcode==0x8b && i.d.modrm==0x41 && i.d.disp.disp8==16;
    buckets|=i.d.opcode==0x8d && i.d.rex_r && i.d.modrm==0x59 && i.d.disp.disp8==0x38;
    hash_size|=i.d.opcode==0x63 && i.d.modrm==0x43 && i.d.disp.disp8==0x48;
  }
  if(!stride || !next || !buckets || !hash_size)return false;
  output->failure="Unavailable: HDR pixel formats";
  uintptr_t enum_base=0;
  for(const auto* name:{"PF_A2B10G10R10","PF_FloatRGBA"}){
    uintptr_t text=0;const size_t length=strlen(name)+1;
    for(const auto& s:m.sections)if(!s.executable)for(size_t n=0;n+length<=s.bytes.size();++n)
      if((!n || s.bytes[n-1]==0) && !memcmp(s.bytes.data()+n,name,length) && !hdr::Unique(s.address+n,&text))return false;
    uintptr_t entry=0;uint64_t value=0;
    for(const auto& s:m.sections)if(!s.executable)for(size_t n=0;n+16<=s.bytes.size();n+=8){
      uintptr_t pointer=0;memcpy(&pointer,s.bytes.data()+n,8);if(pointer!=text)continue;
      uint64_t v=0;memcpy(&v,s.bytes.data()+n+8,8);if(v>0 && v<255){if(!hdr::Unique(s.address+n,&entry))return false;value=v;}
    }
    if(!entry || !hdr::Unique(entry-value*16,&enum_base))return false;
    (name==std::string_view("PF_A2B10G10R10")?b.hdr10_format:b.scrgb_format)=uint8_t(value);
  }
  uintptr_t unknown=0;uint64_t zero=1;char name[11]{};
  if(!memory::Read(enum_base,&unknown,8) || !memory::Read(enum_base+8,&zero,8) || zero
      || !memory::Read(unknown,name,sizeof(name)) || memcmp(name,"PF_Unknown",11))return false;
  *output=std::move(b);return true;
}
}
