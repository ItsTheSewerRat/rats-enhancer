// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <hde64.h>
#include "lgui_inspector.hpp"
namespace wuwa::instructions {
using namespace inspector;
inline bool Contains(const std::vector<lgui::Range>& ranges,uintptr_t address,size_t size) {
  for(const auto& range:ranges)if(address>=range.address && address-range.address<=range.size && size<=range.size-(address-range.address))return true;
  return false;
}
struct Instruction {
  hde64s code{};uintptr_t address=0;
  uintptr_t Next()const{return address+code.len;}
  uintptr_t Relative()const{return Next()+static_cast<int32_t>(code.disp.disp32);}
  uintptr_t Target()const{return Next()+static_cast<int32_t>(code.imm.imm32);}
  uint32_t Field()const{return code.modrm_mod==1?code.disp.disp8:code.disp.disp32;}
  bool Is(unsigned opcode,unsigned modrm,unsigned rex=0,unsigned second=0,unsigned prefix=0)const {
    return code.opcode==opcode && code.modrm==modrm && code.rex==rex && code.opcode2==second
        && code.p_rep==prefix && !code.p_66 && !code.p_67 && !code.p_lock && !code.p_seg;
  }
};
// Resolve chained unwind fragments from PE metadata, not captured byte offsets.
inline uintptr_t UnwindRoot(lgui::ReadMemory read,uintptr_t image,RUNTIME_FUNCTION entry) {
  for(unsigned depth=0;depth<16;++depth) {
    std::array<uint8_t,4> header{};
    if(!read(image+entry.UnwindData,header.data(),4) || (header[0]&7)!=1)return 0;
    if(!(header[0]&32))return image+entry.BeginAddress;
    if(!read(image+entry.UnwindData+4+((header[2]+1)&~1u)*2,&entry,sizeof(entry)))return 0;
  }
  return 0;
}
struct Body {
  uintptr_t address=0;size_t size=0;std::vector<Instruction> code;
  const Instruction* One(unsigned opcode,unsigned modrm,unsigned rex=0,unsigned second=0,unsigned prefix=0)const {
    const Instruction* result=nullptr;
    for(const auto& instruction:code)if(instruction.Is(opcode,modrm,rex,second,prefix)) {if(result)return nullptr;result=&instruction;}
    return result;
  }
  std::vector<uintptr_t> Calls()const {
    std::vector<uintptr_t> result;
    for(const auto& instruction:code)if(instruction.code.opcode==0xe8)result.push_back(instruction.Target());
    return result;
  }
  // A leaf has no unwind entry; its return/tail jump defines its bounded extent.
  bool Load(lgui::ReadMemory read,const std::vector<lgui::Range>& ranges,uintptr_t entry) {
    address=entry;size=0;code.clear();DWORD64 image=0;
    auto* unwind=RtlLookupFunctionEntry(entry,&image,nullptr);RUNTIME_FUNCTION current{};
    if(unwind) {
      if(!read(reinterpret_cast<uintptr_t>(unwind),&current,sizeof(current)) || image+current.BeginAddress!=entry
          || UnwindRoot(read,image,current)!=entry)return false;
      for(unsigned fragment=0;fragment<16;++fragment) {
        if(current.EndAddress<=current.BeginAddress || image+current.EndAddress<entry || image+current.EndAddress-entry>4096)return false;
        size=image+current.EndAddress-entry;
        DWORD64 next_image=0;auto* next=RtlLookupFunctionEntry(entry+size,&next_image,nullptr);RUNTIME_FUNCTION following{};
        if(!next || next_image!=image || !read(reinterpret_cast<uintptr_t>(next),&following,sizeof(following))
            || following.BeginAddress!=current.EndAddress || UnwindRoot(read,image,following)!=entry)break;
        if(fragment==15)return false;
        current=following;
      }
    } else size=64;
    std::array<uint8_t,4112> bytes{};
    if(!Contains(ranges,entry,size) || !read(entry,bytes.data(),size))return false;
    for(size_t offset=0;offset<size;) {
      Instruction instruction;instruction.address=entry+offset;hde64_disasm(bytes.data()+offset,&instruction.code);auto& d=instruction.code;
      d.rex=(d.flags&F_PREFIX_REX)?static_cast<uint8_t>(0x40|(d.rex_w<<3)|(d.rex_r<<2)|(d.rex_x<<1)|d.rex_b):0;
      if((d.flags&F_ERROR) || !d.len || d.len>size-offset || d.opcode==0xcc)return false;
      if(offset==0 && (d.opcode==0xe9 || d.opcode==0xeb || (d.opcode==0xff && d.modrm_reg==4)))return false;
      code.push_back(instruction);offset+=d.len;
      if(!unwind && (d.opcode==0xc3 || d.opcode==0xe9 || (d.opcode==0xff && d.modrm_reg==4))){size=offset;return true;}
    }
    return unwind && !code.empty();
  }
};
inline bool ObjectArray(const Body& body,uintptr_t array) {
  bool count=false,chunks=false;
  for(const auto& i:body.code) {
    if(i.Is(0x3b,0x05) && i.Relative()==array+offsetof(lgui::ObjectArray,count))count=true;
    if(i.Is(0x8b,0x05,0x48) && i.Relative()==array)chunks=true;
  }
  return array && count && chunks;
}
inline uintptr_t ThunkTarget(const Body& body,bool virtual_call=false) {
  bool frame=false,advance=false,property=false;uintptr_t target=0;
  for(const auto& i:body.code) {
    frame|=i.Is(0x8b,0xda,0x48); // rbx = FFrame*
    advance|=i.code.opcode==0x89 && i.code.rex_w && i.code.modrm_mod==1 && i.code.modrm_rm==3 && i.Field()==0x20;
    property|=i.Is(0x8b,0x83,0x4c) && i.Field()==0x80;
    if(i.code.opcode==0xe8)target=i.Target();
  }
  if(!frame || !advance || !property)return 0;
  if(virtual_call) {const auto* call=body.One(0xff,0x90);return call?call->Field():0;}
  return target;
}
}
