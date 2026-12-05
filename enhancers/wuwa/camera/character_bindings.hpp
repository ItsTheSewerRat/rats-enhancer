// SPDX-License-Identifier: MIT
#pragma once
#include <hde64.h>
#include "../graphics/console_bindings.hpp"

namespace wuwa::camera {
using namespace wuwa::inspector;
// Supported native ABI fields, not executable addresses. The instructions below
// must corroborate the frame layout before the hook can interpret its arguments.
inline constexpr size_t kFrameNode=0x10,kFrameLocals=0x28,kFrameNativeNode=0x88;
inline constexpr uint32_t kFunctionFlags=0xb8;
struct Instruction {hde64s code{};uintptr_t next=0;};
inline bool Op(const Instruction& value,uint8_t opcode,uint8_t modrm,uint8_t rex=0) {
  return value.code.opcode==opcode && value.code.modrm==modrm && value.code.rex==rex
      && !value.code.p_67 && !value.code.p_66 && !value.code.p_lock && !value.code.p_rep && !value.code.p_seg;
}
inline uintptr_t Relative(const Instruction& value) {
  return value.next+static_cast<int32_t>(value.code.disp.disp32);
}
// Decode a small prefix, not an entire function. Ignore relocation displacements
// and unrelated instructions; reject redirected entries and undecodable code.
template<size_t N> bool Decode(lgui::ReadMemory read,const std::vector<lgui::Range>& executable,
    uintptr_t address,std::vector<Instruction>* output) {
  std::array<uint8_t,N+16> bytes{};
  if(!console::Contains(executable,address,N) || !read(address,bytes.data(),N))return false;
  output->clear();output->reserve(N/3);
  bool stack=false;
  for(size_t offset=0;offset<N;) {
    Instruction instruction;
    hde64_disasm(bytes.data()+offset,&instruction.code);
    auto& code=instruction.code;
    // HDE populates the individual REX bits, but leaves its raw rex byte zero.
    code.rex=(code.flags&F_PREFIX_REX)?static_cast<uint8_t>(0x40|(code.rex_w<<3)|(code.rex_r<<2)|(code.rex_x<<1)|code.rex_b):0;
    if((code.flags&F_ERROR) || !code.len)return false;
    if(code.len>N-offset)break;
    instruction.next=address+offset+code.len;
    if(!stack) {
      if((code.opcode==0x81 || code.opcode==0x83) && code.rex==0x48 && code.modrm==0xec)stack=true; // sub rsp
      else if(code.opcode==0xe9 || code.opcode==0xeb || code.opcode==0xff || code.opcode==0xe8
          || code.opcode==0xc3 || code.opcode==0xcc)return false;
    }
    output->push_back(instruction);offset+=code.len;
  }
  return stack;
}

inline uintptr_t DispatchThread(lgui::ReadMemory read,const std::vector<lgui::Range>& executable,
    const std::vector<lgui::Range>& data,uintptr_t address) {
  std::vector<Instruction> instructions;
  if(!Decode<144>(read,executable,address,&instructions))return 0;
  uintptr_t storage=0,thread_success=0,frame_selection=0;bool frame=false,selection=false;
  for(size_t i=0;i<instructions.size();++i) {
    const auto& current=instructions[i];
    if(Op(current,0x8b,0xe2,0x4c))frame=true; // r12 = FFrame* (rdx)
    if(i+4<instructions.size() && Op(current,0xff,0x15)
        && Op(instructions[i+1],0x3b,0x05) && Op(instructions[i+2],0x0f,0xc0)
        && instructions[i+2].code.opcode2==0x94 && Op(instructions[i+3],0x84,0xc0)
        && instructions[i+4].code.opcode==0x75) {
      // The indirect import may be redirected by the loader. Do not call or
      // follow it. This yields a thread-ID candidate; the natural manager tick
      // must corroborate it against GetCurrentThreadId before any feature writes.
      uintptr_t target=0;DWORD thread=0;
      if(storage || !console::Contains(data,Relative(current),8) || !read(Relative(current),&target,8)
          || !target || Relative(instructions[i+1])%alignof(DWORD) || !console::Contains(data,Relative(instructions[i+1]),4)
          || !read(Relative(instructions[i+1]),&thread,4) || !thread)return 0;
      storage=Relative(instructions[i+1]);
      thread_success=instructions[i+4].next+static_cast<int8_t>(instructions[i+4].code.imm.imm8);
    }
    if(i+4<instructions.size() && Op(current,0x8b,0xac,0x4d) && current.code.sib==0x24
        && current.code.disp.disp32==kFrameNativeNode
        && Op(instructions[i+1],0x85,0xed,0x4d) // test native node
        && instructions[i+2].code.opcode==0x75
        && Op(instructions[i+3],0x8b,0x6c,0x4d) && instructions[i+3].code.sib==0x24
        && instructions[i+3].code.disp.disp8==kFrameNode
        && Op(instructions[i+4],0x8b,0x75,0x4d) && instructions[i+4].code.disp.disp8==offsetof(lgui::Object,outer)) {
      if(selection || instructions[i+2].next+static_cast<int8_t>(instructions[i+2].code.imm.imm8)
          !=instructions[i+3].next)return 0;
      selection=true;frame_selection=current.next-current.code.len;
    }
  }
  return frame && selection && thread_success==frame_selection?storage:0;
}

inline bool Event(lgui::ReadMemory read,const std::vector<lgui::Range>& executable,
    uintptr_t address,uintptr_t object_array) {
  std::vector<Instruction> instructions;
  if(!object_array || !Decode<768>(read,executable,address,&instructions))return false;
  bool arguments=false,index=false,count=false,chunks=false,node=false,locals=false,invoke=false;
  unsigned flag_checks=0;
  for(size_t i=0;i<instructions.size();++i) {
    const auto& current=instructions[i];
    if(i+2<instructions.size() && Op(current,0x8b,0xf8,0x4d)
        && Op(instructions[i+1],0x8b,0xf2,0x48) && Op(instructions[i+2],0x8b,0xe1,0x4c))arguments=true;
    // r15 = parameters; rsi = UFunction; r12 = UObject.
    if(Op(current,0x8b,0x41) && current.code.disp.disp8==offsetof(lgui::Object,index))index=true;
    if(Op(current,0x3b,0x05) && Relative(current)==object_array+offsetof(lgui::ObjectArray,count))count=true;
    if(Op(current,0x8b,0x05,0x48) && Relative(current)==object_array+offsetof(lgui::ObjectArray,chunks))chunks=true;
    if(Op(current,0xf7,0x86) && current.code.disp.disp32==kFunctionFlags) {
      if(current.code.imm.imm32==0x400)flag_checks|=1; // FUNC_Native
      if(current.code.imm.imm32==0x8000)flag_checks|=2; // FUNC_UbergraphFunction
      if(current.code.imm.imm32==0x400000)flag_checks|=4; // FUNC_HasOutParms
    }
    // The invocation passes &frame at rbp+16; corroborate the fields the hook reads.
    if(Op(current,0x89,0x75,0x48) && current.code.disp.disp8==16+kFrameNode)node=true;
    if(Op(current,0x89,0x7d,0x48) && current.code.disp.disp8==16+kFrameLocals)locals=true;
    if(i+3<instructions.size() && Op(current,0x8d,0x45,0x4c) && current.code.disp.disp8==16
        && Op(instructions[i+1],0x8b,0xd4,0x49) && Op(instructions[i+2],0x8b,0xce,0x48)
        && instructions[i+3].code.opcode==0xe8) {
      if(invoke || !console::Contains(executable,instructions[i+3].next
          +static_cast<int32_t>(instructions[i+3].code.imm.imm32),1))return false;
      invoke=true;
    }
  }
  return arguments && index && count && chunks && node && locals && invoke && flag_checks==7;
}

inline bool Method(const lgui::Setter& method) {
  if(method.name!="SetDitherEffect" || method.owner_name!="CharRenderingComponent_C"
      || method.package_name!="/Game/Aki/TypeScript/Game/Render/Character/Manager/CharRenderingComponent")return false;
  const auto rate=method.parameters.find("ditherRate"),channel=method.parameters.find("ditherType");
  // Parameters must be inputs, with no return/reference/out value to overwrite.
  constexpr uint64_t parameter=0x80,output=0x100|0x400|0x8000000;
  return method.parameters.size()==2 && rate!=method.parameters.end() && channel!=method.parameters.end()
      && rate->second.type=="FloatProperty" && rate->second.offset==0 && rate->second.size==4
      && channel->second.type=="ByteProperty" && channel->second.offset==4 && channel->second.size==1
      && (rate->second.flags&(parameter|output))==parameter && (channel->second.flags&(parameter|output))==parameter;
}
}
