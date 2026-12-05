// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/native_instructions.hpp"
namespace wuwa::console {
inline uint32_t FindSlot(const instructions::Body& body) {
  const auto* find=body.One(0xff,0x90);const auto* flags=body.One(0xff,0x52);const auto* variable=body.One(0xff,0x62,0x48);
  bool test=false;
  for(const auto& i:body.code)test|=i.Is(0xc1,0xe8) && i.code.imm.imm8==3;
  return find && flags && variable && flags->Field()==24 && variable->Field()==40 && test
      && find->Field()%8==0 && find->Field()<256?find->Field():0;
}
inline bool FindObject(inspector::lgui::ReadMemory read,const instructions::Body& body) {
  bool enter=false,leave=false,string=false,result=false;
  const auto kernel=GetModuleHandleW(L"kernel32.dll");
  for(const auto& i:body.code) {
    if(i.Is(0xff,0x15)) {
      uintptr_t api=0;if(!read(i.Relative(),&api,8))return false;
      enter|=api==reinterpret_cast<uintptr_t>(GetProcAddress(kernel,"EnterCriticalSection"));
      leave|=api==reinterpret_cast<uintptr_t>(GetProcAddress(kernel,"LeaveCriticalSection"));
    }
    string|=i.Is(0x8b,0xf2,0x4c);result|=i.Is(0x8b,0xc6,0x48);
  }
  return enter && leave && string && result && body.Calls().size()>=2;
}
enum class Kind {Integer,Float,String,Boolean};
struct Variable {
  uintptr_t address=0,table=0,setter=0,getter=0,set_flags=0;
  uint32_t flags_offset=0,backing_offset=0;
  Kind kind=Kind::Integer;
  bool inline_string=false;
};
inline bool BindVariable(inspector::lgui::ReadMemory read,const std::vector<inspector::lgui::Range>& executable,
    uintptr_t address,Kind kind,Variable* output) {
  Variable value;value.address=address;value.kind=kind;
  instructions::Body setter,getter,flags;
  if(!address || !read(address,&value.table,8) || !read(value.table+0x80,&value.setter,8)
      || !read(value.table+0x20,&value.set_flags,8) || !flags.Load(read,executable,value.set_flags)
      || !setter.Load(read,executable,value.setter))return false;
  // SetFlags is a single store followed by return; derive its member offset.
  if(flags.code.size()!=2 || !flags.code[0].Is(0x89,0x51) || flags.code[1].code.opcode!=0xc3)return false;
  value.flags_offset=flags.code[0].Field();
  if(value.flags_offset<8 || value.flags_offset>256)return false;
  const auto calls=setter.Calls();
  if(calls.size()<3 || !setter.One(0x8b,0xd0,0x41))return false; // priority supplied in r8d
  for(auto call:calls)if(!instructions::Contains(executable,call,1))return false;
  bool flags_read=false,typed=false;uint32_t written=0;
  for(const auto& i:setter.code) {
    flags_read|=i.code.opcode==0x8b && i.code.rex==0x44 && i.code.modrm_mod==1 && i.Field()==value.flags_offset;
    if(kind==Kind::Integer && (i.Is(0x89,0x47) || i.Is(0x89,0x43))){typed=true;written=i.Field();}
    if(kind==Kind::Boolean && (i.Is(0x88,0x47) || i.Is(0x88,0x43))){typed=true;written=i.Field();}
    if(kind==Kind::Float && (i.Is(0x0f,0x4f,0,0x11,0xf3) || i.Is(0x0f,0x4b,0,0x11,0xf3))) {typed=true;written=i.Field();}
  }
  if(!flags_read)return false;
  if(kind==Kind::String) {
    const auto* source=setter.One(0x8d,0x55,0x48);
    if(!source || source->Field()<=value.flags_offset || source->Field()>=0x100)return false;
    const auto storage=source->Field();
    bool count=false,capacity=false,length=false,reference=false,mirror=false;
    for(const auto& i:setter.code) {
      count|=i.Is(0x89,0x45) && i.Field()==storage+8;
      capacity|=i.Is(0x8b,0x4d) && i.Field()==storage+12;
      length|=i.code.opcode==0x39 && i.code.p_66==0x66 && i.code.modrm==0x14 && i.code.sib==0x5f;
      reference|=i.Is(0x8b,0x4d,0x48) && i.Field()+sizeof(uintptr_t)==storage;
      mirror|=i.Is(0x8d,0x4d,0x48) && i.Field()==storage+16;
    }
    if(!count || !capacity || !length)return false;
    if(reference && !mirror && calls.front()==calls[calls.size()-3]){
      value.backing_offset=storage-sizeof(uintptr_t);
    }else{
      // The owning string setter copies to its adjacent thread mirror. Its typed
      // data accessor must independently return the same inline game-thread FString.
      if(reference || !mirror || calls.size()!=6 || calls.front()==calls[calls.size()-3]
          || !read(value.table+0x68,&value.getter,8) || !getter.Load(read,executable,value.getter)
          || getter.code.size()!=2 || !getter.code[0].Is(0x8d,0x41,0x48)
          || getter.code[0].Field()!=storage || getter.code[1].code.opcode!=0xc3)return false;
      value.inline_string=true;value.backing_offset=storage;
    }
  } else {
    if(!typed || written<value.flags_offset+4 || written>256
        || !read(value.table+(kind!=Kind::Float?0x90:0x98),&value.getter,8)
        || !getter.Load(read,executable,value.getter))return false;
    if(kind==Kind::Boolean) {
      if(getter.code.size()==2 && getter.code[0].Is(0x0f,0x41,0,0xb6) && getter.code[1].code.opcode==0xc3) {
        const auto* source=setter.One(0x8d,0x53,0x48);
        const auto* backing=setter.One(0x8b,0x4b,0x48);
        if(getter.code[0].Field()!=written || !source || source->Field()!=written || !backing
            || backing->Field()<value.flags_offset+4 || backing->Field()+8!=written
            || !setter.One(0x88,0x43) || !setter.One(0x8b,0xcf,0x44)
            || calls.size()!=5 || calls[0]!=calls[2])return false;
        value.backing_offset=backing->Field();
      } else {
        const auto* source=setter.One(0x8d,0x57,0x48);
        const auto* destination=setter.One(0x8d,0x4f,0x48);
        bool thread=false,base=false,indexed=false,result=false;
        for(const auto& i:getter.code) {
          thread|=i.Is(0x3b,0x05);
          base|=i.Is(0x8d,0x59,0x48) && i.Field()==written;
          indexed|=i.Is(0x38,0x0c) && i.code.sib==0x13;
          result|=i.Is(0x0f,0xc1,0,0x95);
        }
        if(!source || source->Field()!=written || !destination || destination->Field()!=written+1
            || calls.size()!=4 || !thread || !base || !indexed || !result)return false;
      }
    } else if(kind==Kind::Integer && getter.code.size()==2 && getter.code[0].Is(0x8b,0x41)
        && getter.code[1].code.opcode==0xc3) {
      // Integer-reference variables mirror the value locally and propagate it
      // through their referenced storage. Corroborate both sides of that call.
      const auto* source=setter.One(0x8d,0x53,0x48);
      const auto* backing=setter.One(0x8b,0x4b,0x48);
      if(getter.code[0].Field()!=written || !setter.One(0x89,0x43)
          || !source || source->Field()!=written || !backing
          || backing->Field()<value.flags_offset+4 || backing->Field()+8!=written
          || !setter.One(0x8b,0xcf,0x44) || calls.size()!=4 || calls[0]!=calls[1])return false;
      value.backing_offset=backing->Field();
    } else if(kind==Kind::Float && getter.code.size()==2 && getter.code[0].Is(0x0f,0x41,0,0x10,0xf3)
        && getter.code[1].code.opcode==0xc3) {
      if(getter.code[0].Field()!=written || !setter.One(0x0f,0xc8,0,0x5a,0xf2))return false;
    } else {
      bool first=false,second=false,thread=false;
      for(const auto& i:getter.code) {
        thread|=i.Is(0x3b,0x05);
        if(kind==Kind::Integer) {
          first|=i.Is(0x8d,0x59,0x48) && i.Field()==written;
          second|=i.Is(0x8b,0x04) && i.code.sib==0x8b;
        } else if(i.Is(0x0f,0x44,0,0x10,0xf3) && i.Field()==written) {
          first|=i.code.sib==0x93;second|=i.code.sib==0x91;
        }
      }
      if(!first || !second || !thread)return false;
    }
  }
  *output=value;return true;
}
inline bool Validate(inspector::lgui::ReadMemory read,const Variable& variable,uint32_t* flags) {
  uintptr_t table=0,setter=0,getter=0,set_flags=0;
  return variable.address && read(variable.address,&table,8) && table==variable.table
      && read(table+0x80,&setter,8) && setter==variable.setter
      && read(table+0x20,&set_flags,8) && set_flags==variable.set_flags
      && (variable.kind==Kind::String
          ? (!variable.inline_string || (read(table+0x68,&getter,8) && getter==variable.getter))
          : (read(table+(variable.kind!=Kind::Float?0x90:0x98),&getter,8) && getter==variable.getter))
      && read(variable.address+variable.flags_offset,flags,4);
}
}
