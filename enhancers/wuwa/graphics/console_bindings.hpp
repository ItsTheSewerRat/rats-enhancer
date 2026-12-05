// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <hde64.h>
#include "../engine/lgui_inspector.hpp"
#include "console_interfaces.hpp"

namespace wuwa::console {
using namespace wuwa::inspector;
struct Binding {uintptr_t manager=0,table=0,find=0;};
inline bool Contains(const std::vector<lgui::Range>& ranges,uintptr_t address,size_t size) {
  for(const auto& range:ranges)if(address>=range.address && address-range.address<=range.size
      && size<=range.size-(address-range.address))return true;
  return false;
}
// Only follow native code reachable from the named Kismet getters. No full-image
// scans, game calls, guessed globals, or legacy-RVA fallback. Each root must
// independently identify the same uniquely validated console manager interface.
inline Binding ResolveRoot(lgui::ReadMemory read,const std::vector<lgui::Range>& data,
    const std::vector<lgui::Range>& executable,uintptr_t root) {
  struct Node {uintptr_t address;unsigned depth;};
  std::vector<Node> pending{{root,0}};
  std::set<uintptr_t> visited;
  Binding result;
  for(size_t index=0;index<pending.size() && index<64;++index) {
    const auto node=pending[index];
    if(!Contains(executable,node.address,16) || !visited.insert(node.address).second)continue;
    DWORD64 image=0;
    const auto entry=RtlLookupFunctionEntry(node.address,&image,nullptr);
    RUNTIME_FUNCTION function{};
    if(entry && (!read(reinterpret_cast<uintptr_t>(entry),&function,sizeof(function))
        || image+function.BeginAddress!=node.address || function.EndAddress<=function.BeginAddress
        || function.EndAddress-function.BeginAddress>4096))continue;
    // Leaf singleton accessors need no unwind record. Bound their instruction
    // walk tightly and stop at the first return or tail jump.
    const size_t size=entry?function.EndAddress-function.BeginAddress:128;
    std::array<uint8_t,4112> bytes{};
    if(!Contains(executable,node.address,size) || !read(node.address,bytes.data(),size))continue;
    for(size_t offset=0;offset<size;) {
      hde64s instruction{};
      hde64_disasm(bytes.data()+offset,&instruction);
      if((instruction.flags&F_ERROR) || !instruction.len || instruction.len>size-offset)break;
      const auto next=node.address+offset+instruction.len;
      if(node.depth<3 && pending.size()<64 && (instruction.opcode==0xe8 || instruction.opcode==0xe9)
          && (instruction.flags&F_IMM32)) {
        const auto target=next+static_cast<int32_t>(instruction.imm.imm32);
        if(std::none_of(pending.begin(),pending.end(),[&](const Node& item){return item.address==target;}))
          pending.push_back({target,node.depth+1});
      }
      // mov r64,[rip+disp32]: a global object pointer loaded by this call tree.
      if(instruction.opcode==0x8b && instruction.rex_w && !instruction.p_67
          && instruction.modrm_mod==0 && instruction.modrm_rm==5 && (instruction.flags&F_DISP32)) {
        const auto storage=next+static_cast<int32_t>(instruction.disp.disp32);
        uintptr_t manager=0,table=0;
        if(Contains(data,storage,8) && read(storage,&manager,8) && manager && read(manager,&table,8) && Contains(data,table,8)) {
          uintptr_t find=0;
          for(size_t slot=0;slot<32;++slot) {
            uintptr_t target=0,find_object=0;instructions::Body wrapper,lookup;
            if(!Contains(data,table+slot*8,8) || !read(table+slot*8,&target,8))break;
            if(!wrapper.Load(read,executable,target))continue;
            const auto lookup_slot=FindSlot(wrapper);
            if(!lookup_slot || !Contains(data,table+lookup_slot,8) || !read(table+lookup_slot,&find_object,8)
                || !lookup.Load(read,executable,find_object) || !FindObject(read,lookup))continue;
            if(find && find!=target)return {};
            find=target;
          }
          if(find) {
            if(result.manager && (result.manager!=manager || result.table!=table || result.find!=find))return {};
            result={manager,table,find};
          }
        }
      }
      offset+=instruction.len;
      if(!entry && (instruction.opcode==0xc3 || instruction.opcode==0xc2 || instruction.opcode==0xe9
          || (instruction.opcode==0xff && instruction.modrm_reg==4)))break;
    }
  }
  return result;
}
inline Binding Resolve(lgui::ReadMemory read,const std::vector<lgui::Range>& data,
    const std::vector<lgui::Range>& executable,const lgui::Snapshot& snapshot) {
  std::array<uintptr_t,2> roots{};
  for(const auto& method:snapshot.setters) {
    if(method.owner_name!="KismetSystemLibrary" || method.package_name!="/Script/Engine"
        || (method.flags&0x2400)!=0x2400)continue;
    const int index=method.name=="GetConsoleVariableFloatValue"?0:method.name=="GetConsoleVariableIntValue"?1:-1;
    if(index<0)continue;
    const auto name=method.parameters.find("VariableName"),value=method.parameters.find("ReturnValue");
    if(roots[index] || method.parameters.size()!=2 || name==method.parameters.end() || value==method.parameters.end()
        || name->second.type!="StrProperty" || name->second.offset!=0 || name->second.size!=16
        || value->second.type!=(index?"IntProperty":"FloatProperty") || value->second.offset!=16 || value->second.size!=4)return {};
    roots[index]=method.native_thunk;
  }
  if(!roots[0] || !roots[1])return {};
  const auto first=ResolveRoot(read,data,executable,roots[0]);
  if(!first.manager)return {};
  const auto second=ResolveRoot(read,data,executable,roots[1]);
  if(first.manager!=second.manager || first.table!=second.table || first.find!=second.find)return {};
  return first;
}

}
