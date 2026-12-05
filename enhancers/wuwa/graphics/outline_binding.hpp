// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/native_instructions.hpp"
namespace wuwa::outline {
using namespace inspector;
struct Binding {uintptr_t entry=0;uint32_t material_slot=0;std::array<uint8_t,16> prefix{};};
// Validate the captured material-selection ABI and derive the outline predicate
// from the branch which consumes the named outline-distance CVar.
inline Binding Validate(lgui::ReadMemory read,uintptr_t entry,size_t size,uintptr_t storage) {
  if(size<32 || size>4096)return {};
  std::vector<uint8_t> bytes(size+16);
  if(!read(entry,bytes.data(),size))return {};
  std::vector<instructions::Instruction> code;
  for(size_t offset=0;offset<size;) {
    instructions::Instruction i;i.address=entry+offset;hde64_disasm(bytes.data()+offset,&i.code);
    auto& d=i.code;
    d.rex=(d.flags&F_PREFIX_REX)?static_cast<uint8_t>(0x40|(d.rex_w<<3)|(d.rex_r<<2)|(d.rex_x<<1)|d.rex_b):0;
    if((d.flags&F_ERROR) || !d.len || d.len>size-offset)return {};
    code.push_back(i);offset+=d.len;
    if(d.opcode==0xc3)break; // Unwind extent can include a trailing switch table.
  }
  bool material=false,primitive=false,proxy=false,radius_skip=false;
  uint32_t slot=0;unsigned matches=0;
  for(size_t n=0;n<code.size();++n) {
    const auto& i=code[n];
    material|=i.Is(0x8b,0xd9,0x49); // rbx = material (r9)
    primitive|=i.Is(0x8b,0xf2,0x48); // rsi = primitive (rdx)
    proxy|=i.Is(0x8b,0xe1,0x4c); // r12 = proxy (rcx)
    if(n+1<code.size() && i.Is(0x0f,0xf7,0,0x2f) && code[n+1].code.opcode==0x0f
        && code[n+1].code.opcode2==0x82)radius_skip=true;
    if(!i.Is(0x0f,0x05,0,0x59,0xf3) || i.Relative()!=storage || n<10 || n+2>=code.size())continue;
    // mov rax,[rbx]; subss distance,radius; mov rcx,rbx;
    // call material->IsToonOutline(); test al,al; je skip;
    // load scale; divide by view scale; feature-level branch; multiply CVar.
    const auto& call=code[n-7];
    if(!code[n-10].Is(0x8b,0x03,0x48) || !code[n-9].Is(0x0f,0xf7,0,0x5c,0xf3)
        || !code[n-8].Is(0x8b,0xcb,0x48) || !call.Is(0xff,0x90)
        || !code[n-6].Is(0x84,0xc0) || code[n-5].code.opcode!=0x74
        || !code[n-4].Is(0x0f,0x05,0,0x10,0xf3) || !code[n-3].Is(0x0f,0x85,0,0x5e,0xf3)
        || code[n-1].code.opcode!=0x7c || !code[n+1].Is(0x0f,0xf0,0,0x2f)
        || code[n+2].code.opcode!=0x72)return {};
    slot=call.Field();++matches;
  }
  if(!material || !primitive || !proxy || !radius_skip || matches!=1 || !slot || slot%8 || slot>4096)return {};
  Binding result{entry,slot};std::copy_n(bytes.begin(),result.prefix.size(),result.prefix.begin());return result;
}
inline Binding Resolve(lgui::ReadMemory read,const std::vector<lgui::Range>& code,const std::vector<lgui::Range>& data) {
  constexpr wchar_t name[]=L"r.Kuro.ToonOutlineDrawDistancePc";
  std::set<uintptr_t> names,stores;
  for(const auto& range:data) {
    if(range.size>128*1024*1024)continue;
    std::vector<uint8_t> bytes(range.size);if(!read(range.address,bytes.data(),bytes.size()))continue;
    const auto* first=reinterpret_cast<const uint8_t*>(name);
    for(auto at=bytes.begin();at!=bytes.end();) {
      at=std::search(at,bytes.end(),first,first+sizeof(name));if(at==bytes.end())break;
      names.insert(range.address+(at-bytes.begin()));++at;
    }
  }
  if(names.empty())return {};
  // Two bounded image passes, once on a worker: registration then consumers.
  Binding result;std::set<uintptr_t> examined;
  for(unsigned pass=0;pass<2;++pass)for(const auto& range:code) {
    std::array<uint8_t,65536+16> bytes{};
    for(size_t offset=0;offset<range.size;offset+=65536) {
      const auto amount=std::min(bytes.size(),range.size-offset);
      // Unreadable unrelated image regions must not discard a validated consumer.
      if(!read(range.address+offset,bytes.data(),amount))continue;
      for(size_t n=0;n+8<=amount && n<65536;++n) {
        uintptr_t target=0;int32_t displacement=0;
        if(!pass) {
          if((bytes[n]!=0x48 && bytes[n]!=0x4c) || bytes[n+1]!=0x8d || (bytes[n+2]&0xc7)!=5)continue;
          std::memcpy(&displacement,bytes.data()+n+3,4);target=range.address+offset+n+7+displacement;
          if(!names.contains(target))continue;
        } else {
          if(bytes[n]!=0xf3 || bytes[n+1]!=0x0f || bytes[n+2]!=0x59 || bytes[n+3]!=5)continue;
          std::memcpy(&displacement,bytes.data()+n+4,4);target=range.address+offset+n+8+displacement;
          if(!stores.contains(target))continue;
        }
        DWORD64 image=0;auto* entry=RtlLookupFunctionEntry(range.address+offset+n,&image,nullptr);RUNTIME_FUNCTION unwind{};
        if(!entry || !read(reinterpret_cast<uintptr_t>(entry),&unwind,sizeof(unwind)))continue;
        const auto root=instructions::UnwindRoot(read,image,unwind);
        if(!root || !examined.insert(root).second)continue;
        if(!pass) {
          instructions::Body registration;
          if(!registration.Load(read,code,root) || registration.size>512)continue;
          const auto* value=registration.One(0x8d,0x05,0x4c);
          if(value && registration.One(0xff,0x50) && instructions::Contains(data,value->Relative(),4))stores.insert(value->Relative());
        } else {
          const auto candidate=Validate(read,root,image+unwind.EndAddress-root,target);
          if(!candidate.entry)continue;
          if(result.entry && result.entry!=candidate.entry)return {};
          result=candidate;
        }
      }
    }
  }
  return result;
}
}
