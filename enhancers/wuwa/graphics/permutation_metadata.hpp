// SPDX-License-Identifier: MIT
// Bounded read-only decoder for native permutation definitions and cooked hashes.
// It interprets integer metadata; it cannot execute code or write game memory.
#pragma once
#include <hde64.h>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>

namespace wuwa::permutation {
using Read=bool(*)(uintptr_t,void*,size_t);
using Defines=std::map<std::wstring,int32_t>;
struct Program {
  Read read=nullptr;
  uintptr_t begin=0,end=0,integer_setter=0,boolean_setter=0;
  std::unordered_map<uintptr_t,hde64s> instructions;
  std::vector<std::pair<uintptr_t,uintptr_t>> executable;
  bool Decode(uintptr_t pc,hde64s* out) {
    if(auto found=instructions.find(pc);found!=instructions.end()){*out=found->second;return true;}
    if(!executable.empty() && std::none_of(executable.begin(),executable.end(),[pc](const auto& r){return pc>=r.first && pc<r.second && r.second-pc>=16;}))return false;
    std::array<uint8_t,16> bytes{};
    if(pc<begin || pc>end || end-pc<bytes.size() || instructions.size()>=16384 || !read(pc,bytes.data(),bytes.size()))return false;
    hde64_disasm(bytes.data(),out);
    if(!out->len || out->flags&F_ERROR || out->p_67 || out->p_lock || out->p_seg)return false;
    out->rex=(out->flags&F_PREFIX_REX)?uint8_t(0x40|(out->rex_w<<3)|(out->rex_r<<2)|(out->rex_x<<1)|out->rex_b):0;
    instructions.emplace(pc,*out);return true;
  }
};
class Machine {
  static constexpr uint64_t scratch=0x100000000000ull;
  std::array<uint8_t,16384> memory{};
  std::array<uint64_t,16> registers{};
  std::array<std::array<uint8_t,16>,16> vectors{};
  Program* program;
  uint64_t pc=0;
  bool zero=false,sign=false,carry=false,overflow=false,parity=false,valid=true,native_data=false;
  static uint64_t Mask(unsigned size){return size==8?UINT64_MAX:(uint64_t(1)<<(size*8))-1;}
  static int64_t Signed(uint64_t value,unsigned size){return int64_t(value<<(64-size*8))>>(64-size*8);}
  bool ReadMemory(uint64_t address,void* value,size_t size) {
    if(address>=scratch && address-scratch<=memory.size() && size<=memory.size()-(address-scratch)){
      memcpy(value,memory.data()+address-scratch,size);return true;
    }
    return (native_data || (address>=program->begin && address<=program->end && size<=program->end-address)) && program->read(address,value,size);
  }
  bool WriteMemory(uint64_t address,const void* value,size_t size) {
    if(address<scratch || address-scratch>memory.size() || size>memory.size()-(address-scratch))return false;
    memcpy(memory.data()+address-scratch,value,size);return true;
  }
  uint64_t Load(uint64_t address,unsigned size){uint64_t value=0;if(!ReadMemory(address,&value,size))valid=false;return value;}
  void Store(uint64_t address,uint64_t value,unsigned size){if(!WriteMemory(address,&value,size))valid=false;}
  uint64_t Register(unsigned index,unsigned size,bool rex)const {
    if(size==1 && !rex && index>=4 && index<8)return (registers[index-4]>>8)&255;
    return registers[index]&Mask(size);
  }
  void Register(unsigned index,unsigned size,bool rex,uint64_t value) {
    value &= Mask(size);
    if(size==1 && !rex && index>=4 && index<8)registers[index-4]=(registers[index-4]&~uint64_t(0xff00))|(value<<8);
    else if(size>=4)registers[index]=value;
    else registers[index]=(registers[index]&~Mask(size))|value;
  }
  uint64_t Address(const hde64s& d)const {
    uint64_t value=0;
    if(d.modrm_rm==4){
      if(d.sib_index!=4 || d.rex_x)value=registers[d.sib_index+d.rex_x*8]<<d.sib_scale;
      if(d.modrm_mod!=0 || d.sib_base!=5)value+=registers[d.sib_base+d.rex_b*8];
    }else if(d.modrm_mod==0 && d.modrm_rm==5)value=pc;
    else value=registers[d.modrm_rm+d.rex_b*8];
    if(d.flags&F_DISP8)value+=int8_t(d.disp.disp8);
    else if(d.flags&F_DISP32)value+=int32_t(d.disp.disp32);
    return value;
  }
  uint64_t RM(const hde64s& d,unsigned size){return d.modrm_mod==3?Register(d.modrm_rm+d.rex_b*8,size,d.rex):Load(Address(d),size);}
  void RM(const hde64s& d,unsigned size,uint64_t value){if(d.modrm_mod==3)Register(d.modrm_rm+d.rex_b*8,size,d.rex,value);else Store(Address(d),value,size);}
  void Flags(uint64_t value,unsigned size){value&=Mask(size);zero=value==0;sign=(value>>(size*8-1))!=0;parity=(std::popcount(uint8_t(value))&1)==0;}
  uint64_t Arithmetic(unsigned operation,uint64_t a,uint64_t b,unsigned size) {
    uint64_t value=0,bit=uint64_t(1)<<(size*8-1);a&=Mask(size);b&=Mask(size);
    if(operation==0){value=a+b;carry=size==8?value<a:value>Mask(size);overflow=((~(a^b)&(a^value))&bit)!=0;}
    else if(operation==5 || operation==7){value=a-b;carry=a<b;overflow=(((a^b)&(a^value))&bit)!=0;}
    else {carry=overflow=false;if(operation==1)value=a|b;else if(operation==4)value=a&b;else if(operation==6)value=a^b;else valid=false;}
    Flags(value,size);return value&Mask(size);
  }
  bool Condition(unsigned condition)const {
    switch(condition){case 0:return overflow;case 1:return !overflow;case 2:return carry;case 3:return !carry;
      case 4:return zero;case 5:return !zero;case 6:return carry||zero;case 7:return !carry&&!zero;
      case 8:return sign;case 9:return !sign;case 10:return parity;case 11:return !parity;
      case 12:return sign!=overflow;case 13:return sign==overflow;case 14:return zero||sign!=overflow;default:return !zero&&sign==overflow;}
  }
  void Push(uint64_t value){registers[4]-=8;Store(registers[4],value,8);}
  uint64_t Pop(){uint64_t value=Load(registers[4],8);registers[4]+=8;return value;}
  bool Execute(Defines* definitions) {
    for(unsigned steps=0;valid && pc && steps<10000;++steps) {
      failure=pc;
      if(pc==program->integer_setter || pc==program->boolean_setter){
        if(!definitions)return false;
        if(registers[1]!=scratch+14848 && registers[1]!=scratch+14848+0x290)return false;
        std::wstring name;
        for(unsigned n=0;n<96;++n){const auto c=uint16_t(Load(registers[2]+n*2,2));if(!valid)return false;if(!c)break;if(c<32 || c>126)return false;name+=wchar_t(c);}
        if(name.empty() || name.size()==96 || definitions->size()>=64)return false;
        const int32_t value=pc==program->integer_setter?int32_t(registers[8]):int32_t(registers[8]&255);
        if(!definitions->emplace(std::move(name),value).second)return false;
        registers[0]=0;pc=Pop();continue;
      }
      hde64s d{};if(!program->Decode(pc,&d))return false;pc+=d.len;
      const unsigned op=d.opcode,size=d.rex_w?8:(d.p_66?2:4),reg=d.modrm_reg+d.rex_r*8;
      if(op>=0x50 && op<=0x57){Push(registers[(op&7)+d.rex_b*8]);continue;}
      if(op>=0x58 && op<=0x5f){registers[(op&7)+d.rex_b*8]=Pop();continue;}
      if(op>=0xb0 && op<=0xbf){const unsigned n=op<0xb8?1:size;Register((op&7)+d.rex_b*8,n,d.rex,n==8?d.imm.imm64:n==4?d.imm.imm32:n==2?d.imm.imm16:d.imm.imm8);continue;}
      if(op==0xc3){pc=Pop();continue;}
      if(op==0x90)continue;
      if(op==0x99){Register(2,size,d.rex,Signed(Register(0,size,d.rex),size)<0?UINT64_MAX:0);continue;}
      if(op==0xe8){Push(pc);pc+=int32_t(d.imm.imm32);continue;}
      if(op==0xe9 || op==0xeb){pc+=op==0xeb?int8_t(d.imm.imm8):int32_t(d.imm.imm32);continue;}
      if(op>=0x70 && op<=0x7f){if(Condition(op&15))pc+=int8_t(d.imm.imm8);continue;}
      if(op==0x8d){if(d.modrm_mod==3)return false;Register(reg,size,d.rex,Address(d));continue;}
      if(op==0x88 || op==0x89){const unsigned n=op==0x88?1:size;RM(d,n,Register(reg,n,d.rex));continue;}
      if(op==0x8a || op==0x8b){const unsigned n=op==0x8a?1:size;Register(reg,n,d.rex,RM(d,n));continue;}
      if(op==0xc6 || op==0xc7){if(d.modrm_reg)return false;const unsigned n=op==0xc6?1:size;RM(d,n,n==1?d.imm.imm8:n==2?d.imm.imm16:uint64_t(int64_t(int32_t(d.imm.imm32))));continue;}
      if(op==0x63){Register(reg,size,d.rex,uint64_t(int64_t(int32_t(RM(d,4)))));continue;}
      if(op==0x84 || op==0x85){const unsigned n=op==0x84?1:size;Arithmetic(4,RM(d,n),Register(reg,n,d.rex),n);continue;}
      if(op<=0x3d && (op&7)<=5){
        const unsigned operation=op>>3,n=(op&1)?size:1;uint64_t a=0,b=0;
        if((op&7)<4){a=(op&2)?Register(reg,n,d.rex):RM(d,n);b=(op&2)?RM(d,n):Register(reg,n,d.rex);}
        else {a=Register(0,n,d.rex);b=n==1?d.imm.imm8:n==2?d.imm.imm16:uint64_t(int64_t(int32_t(d.imm.imm32)));}
        const auto value=Arithmetic(operation,a,b,n);
        if(operation!=7){if((op&7)>=4)Register(0,n,d.rex,value);else if(op&2)Register(reg,n,d.rex,value);else RM(d,n,value);}continue;
      }
      if(op==0x80 || op==0x81 || op==0x83){
        const unsigned n=op==0x80?1:size;uint64_t b=op==0x83?uint64_t(int64_t(int8_t(d.imm.imm8))):n==1?d.imm.imm8:n==2?d.imm.imm16:uint64_t(int64_t(int32_t(d.imm.imm32)));
        const auto value=Arithmetic(d.modrm_reg,RM(d,n),b,n);if(d.modrm_reg!=7)RM(d,n,value);continue;
      }
      if(op==0xc1 || op==0xd1 || op==0xd3){
        const unsigned shift=(op==0xc1?d.imm.imm8:op==0xd1?1:registers[1])&(size==8?63:31);if(!shift)continue;
        if(shift>=size*8)return false;
        const auto before=RM(d,size);uint64_t value=0;
        if(d.modrm_reg==0){value=(before<<shift)|(before>>(size*8-shift));carry=(value&1)!=0;overflow=((value>>(size*8-1))&1)!=carry;RM(d,size,value);continue;}
        else if(d.modrm_reg==1){value=(before>>shift)|(before<<(size*8-shift));carry=((value>>(size*8-1))&1)!=0;overflow=(((value>>(size*8-1))^(value>>(size*8-2)))&1)!=0;RM(d,size,value);continue;}
        else if(d.modrm_reg==4){value=before<<shift;carry=((before>>(size*8-shift))&1)!=0;overflow=((value>>(size*8-1))&1)!=carry;}
        else if(d.modrm_reg==5){value=before>>shift;carry=((before>>(shift-1))&1)!=0;overflow=(before>>(size*8-1))!=0;}
        else if(d.modrm_reg==7){value=uint64_t(Signed(before,size)>>shift);carry=((before>>(shift-1))&1)!=0;overflow=false;}
        else return false;
        RM(d,size,value);Flags(value,size);continue;
      }
      if(op==0x69 || op==0x6b){Register(reg,size,d.rex,RM(d,size)*(op==0x6b?uint64_t(int64_t(int8_t(d.imm.imm8))):uint64_t(int64_t(int32_t(d.imm.imm32)))));continue;}
      if(op==0xf6 || op==0xf7){
        const unsigned n=op==0xf6?1:size;const auto value=RM(d,n);
        if(d.modrm_reg==0){Arithmetic(4,value,n==1?d.imm.imm8:d.imm.imm32,n);continue;}
        if(d.modrm_reg==5 && n==4){const int64_t product=int64_t(int32_t(registers[0]))*int32_t(value);registers[0]=uint32_t(product);registers[2]=uint32_t(uint64_t(product)>>32);continue;}
        if(d.modrm_reg==7 && n==4){
          const int64_t dividend=int64_t((uint64_t(uint32_t(registers[2]))<<32)|uint32_t(registers[0]));const int64_t divisor=int32_t(value);
          if(!divisor || (dividend==INT64_MIN && divisor==-1))return false;const int64_t quotient=dividend/divisor;
          if(quotient<INT32_MIN || quotient>INT32_MAX)return false;registers[0]=uint32_t(quotient);registers[2]=uint32_t(dividend%divisor);continue;
        }
        return false;
      }
      if(op==0xff && d.modrm_reg<=1){const bool saved=carry;RM(d,size,Arithmetic(d.modrm_reg?5:0,RM(d,size),1,size));carry=saved;continue;}
      if(op==0xff && (d.modrm_reg==2 || d.modrm_reg==4)){const auto target=RM(d,8);if(d.modrm_reg==2)Push(pc);pc=target;continue;}
      if(op==0x0f){
        const unsigned second=d.opcode2;
        if(second==0x10 || second==0x28 || second==0x6f){
          if((second==0x10 && d.p_rep) || (second==0x6f && d.p_rep!=0xf3 && !d.p_66))return false;
          if(d.modrm_mod==3)vectors[reg]=vectors[d.modrm_rm+d.rex_b*8];else if(!ReadMemory(Address(d),vectors[reg].data(),16))return false;continue;
        }
        if(second==0x11 || second==0x29 || second==0x7f){
          if((second==0x11 && d.p_rep) || (second==0x7f && d.p_rep!=0xf3 && !d.p_66))return false;
          if(d.modrm_mod==3)vectors[d.modrm_rm+d.rex_b*8]=vectors[reg];else if(!WriteMemory(Address(d),vectors[reg].data(),16))return false;continue;
        }
        if(second==0x57 || second==0xef){
          std::array<uint8_t,16> value{};if(d.modrm_mod==3)value=vectors[d.modrm_rm+d.rex_b*8];else if(!ReadMemory(Address(d),value.data(),16))return false;
          for(size_t n=0;n<16;++n)vectors[reg][n]^=value[n];continue;
        }
        if(second>=0x80 && second<=0x8f){if(Condition(second&15))pc+=int32_t(d.imm.imm32);continue;}
        if(second>=0x90 && second<=0x9f){RM(d,1,Condition(second&15)?1:0);continue;}
        if(second>=0x40 && second<=0x4f){const auto value=RM(d,size);if(Condition(second&15))Register(reg,size,d.rex,value);continue;}
        if(second==0xb6 || second==0xb7){Register(reg,size,d.rex,RM(d,second==0xb6?1:2));continue;}
        if(second==0xbe || second==0xbf){Register(reg,size,d.rex,uint64_t(Signed(RM(d,second==0xbe?1:2),second==0xbe?1:2)));continue;}
        if(second==0xaf){Register(reg,size,d.rex,Register(reg,size,d.rex)*RM(d,size));continue;}
        if(second==0xa3){carry=((RM(d,size)>>(Register(reg,size,d.rex)%(size*8)))&1)!=0;continue;}
        if(second==0x1f)continue;
      }
      return false;
    }
    if(!valid || pc)return false;
    failure=0;return true;
  }
  void Reset(uintptr_t callback) {
    memory.fill(0);registers.fill(0);for(auto& vector:vectors)vector.fill(0);valid=true;failure=0;
    zero=sign=carry=overflow=parity=false;pc=callback;registers[4]=scratch+12288-8;
  }
public:
  uintptr_t failure=0;
  explicit Machine(Program* input):program(input){}
  bool Run(uintptr_t callback,uint16_t platform,uint32_t permutation,Defines* definitions) {
    Reset(callback);native_data=false;definitions->clear();registers[1]=scratch+14336;registers[2]=scratch+14848;
    Store(registers[1],platform,2);Store(registers[1]+4,permutation,4);
    return Execute(definitions) && !definitions->empty();
  }
  bool ShaderHash(uintptr_t getter,uintptr_t resource,uint32_t index,std::array<uint8_t,20>* hash) {
    Reset(getter);native_data=true;registers[1]=resource;registers[2]=scratch+14336;registers[8]=index;
    hash->fill(0);
    if(!Execute(nullptr) || registers[0]!=scratch+14336)return false;
    memcpy(hash->data(),memory.data()+14336,hash->size());
    for(auto byte:*hash)if(byte)return true;
    return false;
  }
};
}
