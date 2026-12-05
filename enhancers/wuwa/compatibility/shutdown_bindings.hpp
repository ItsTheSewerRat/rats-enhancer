// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/native_instructions.hpp"
#include <algorithm>
#include <cstring>
namespace wuwa::shutdown_binding {
using namespace instructions;
using inspector::lgui::ReadMemory;
using inspector::lgui::Range;
// PE sections and unwind metadata describe loaded code, not a specific build.
struct Image {
  uintptr_t base=0;
  std::vector<Range> executable,data,writable;
  std::vector<RUNTIME_FUNCTION> functions;
  bool Load(ReadMemory read,uintptr_t address) {
    *this={};base=address;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!base || !read(base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE
        || dos.e_lfanew<=0 || dos.e_lfanew>0x100000
        || !read(base+dos.e_lfanew,&nt,sizeof(nt)) || nt.Signature!=IMAGE_NT_SIGNATURE
        || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 || nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC
        || !nt.OptionalHeader.SizeOfImage || nt.OptionalHeader.SizeOfImage>0x40000000
        || !nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections>96)return false;
    for(unsigned n=0;n<nt.FileHeader.NumberOfSections;++n) {
      IMAGE_SECTION_HEADER section{};
      if(!read(base+dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader+n*sizeof(section),&section,sizeof(section))
          || section.VirtualAddress>nt.OptionalHeader.SizeOfImage
          || section.Misc.VirtualSize>nt.OptionalHeader.SizeOfImage-section.VirtualAddress)return false;
      if(!(section.Characteristics&IMAGE_SCN_MEM_READ))continue;
      Range range{base+section.VirtualAddress,section.Misc.VirtualSize};
      if(section.Characteristics&IMAGE_SCN_MEM_EXECUTE)executable.push_back(range);
      else {data.push_back(range);if(section.Characteristics&IMAGE_SCN_MEM_WRITE)writable.push_back(range);}
    }
    const auto& directory=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if(!directory.Size || directory.Size%sizeof(RUNTIME_FUNCTION) || directory.Size>16*1024*1024
        || !Contains(data,base+directory.VirtualAddress,directory.Size))return false;
    functions.resize(directory.Size/sizeof(RUNTIME_FUNCTION));
    if(!read(base+directory.VirtualAddress,functions.data(),directory.Size))return false;
    DWORD last=0;
    for(const auto& f:functions) {
      if(f.BeginAddress<last || f.EndAddress<=f.BeginAddress || !Contains(executable,base+f.BeginAddress,f.EndAddress-f.BeginAddress))return false;
      last=f.EndAddress;
    }
    return !executable.empty();
  }
  uintptr_t Root(ReadMemory read,uintptr_t address)const {
    if(address<base || address-base>UINT32_MAX)return 0;
    auto it=std::upper_bound(functions.begin(),functions.end(),address-base,[](uintptr_t a,const auto& f){return a<f.BeginAddress;});
    if(it==functions.begin())return 0;
    --it;return address-base<it->EndAddress?UnwindRoot(read,base,*it):0;
  }
  bool Decode(ReadMemory read,uintptr_t entry,Body* body)const {
    *body={};body->address=entry;
    auto it=std::lower_bound(functions.begin(),functions.end(),entry-base,[](const auto& f,uintptr_t a){return f.BeginAddress<a;});
    size_t size=64;
    const bool unwind=it!=functions.end() && base+it->BeginAddress==entry;
    if(unwind) {
      if(UnwindRoot(read,base,*it)!=entry)return false;
      size=base+it->EndAddress-entry;
      for(++it;it!=functions.end() && base+it->BeginAddress==entry+size && UnwindRoot(read,base,*it)==entry;++it)size=base+it->EndAddress-entry;
    }
    if(!size || size>16384 || !Contains(executable,entry,size))return false;
    std::array<unsigned char,16400> bytes{};
    if(!read(entry,bytes.data(),size))return false;
    for(size_t offset=0;offset<size;) {
      Instruction i;i.address=entry+offset;hde64_disasm(bytes.data()+offset,&i.code);
      // HDE predates TZCNT/LZCNT. Their operand encoding is BSF/BSR plus F3.
      if((i.code.flags&F_ERROR) && offset+4<=size && bytes[offset]==0xf3 && bytes[offset+1]==0x0f
          && (bytes[offset+2]==0xbc || bytes[offset+2]==0xbd)) {
        hde64_disasm(bytes.data()+offset+1,&i.code);
        ++i.code.len;i.code.p_rep=0xf3;
      }
      auto& d=i.code;d.rex=(d.flags&F_PREFIX_REX)?static_cast<uint8_t>(0x40|(d.rex_w<<3)|(d.rex_r<<2)|(d.rex_x<<1)|d.rex_b):0;
      if((d.flags&F_ERROR) || !d.len || d.len>size-offset)return false;
      if(d.opcode==0xcc) {
        if(std::all_of(bytes.begin()+offset,bytes.begin()+size,[](auto b){return b==0xcc;}))break;
        return false;
      }
      if(!offset && (d.opcode==0xe9 || d.opcode==0xeb))return false;
      body->code.push_back(i);offset+=d.len;body->size=offset;
      if(!unwind && (d.opcode==0xc3 || (d.opcode==0xff && d.modrm_reg==4)))break;
    }
    return !body->code.empty();
  }
  // Decode candidates only. Section copies are temporary startup work.
  std::vector<uintptr_t> References(ReadMemory read,uintptr_t target,bool call)const {
    std::vector<uintptr_t> result;
    for(const auto& range:executable) {
      std::vector<unsigned char> bytes(range.size);
      if(!read(range.address,bytes.data(),bytes.size()))return {};
      for(size_t n=0;n+7<=bytes.size();++n) {
        int32_t displacement=0;size_t length=0;
        if(call && bytes[n]==0xe8){length=5;std::memcpy(&displacement,bytes.data()+n+1,4);}
        if(!call && (bytes[n]&0xf8)==0x48 && bytes[n+1]==0x8d && (bytes[n+2]&0xc7)==5){length=7;std::memcpy(&displacement,bytes.data()+n+3,4);}
        if(length && range.address+n+length+displacement==target)result.push_back(range.address+n);
      }
    }
    return result;
  }
};
struct UpgradeBinding {uintptr_t target=0,init_return=0,deferred_return=0;uint32_t native_offset=0;};
inline bool DiscoverUpgrade(ReadMemory read,const Image& image,UpgradeBinding* out) {
  *out={};
  constexpr char anchor[]="utils::streamline_v2::TryUpgradeTrackedStreamlineDevice() - Failed to upgrade native device {:p}, result: {}";
  uintptr_t text=0;
  for(const auto& range:image.data) {
    std::vector<char> bytes(range.size);
    if(!read(range.address,bytes.data(),bytes.size()))return false;
    auto it=std::search(bytes.begin(),bytes.end(),anchor,anchor+sizeof(anchor)-1);
    if(it==bytes.end())continue;
    if(text || std::search(it+1,bytes.end(),anchor,anchor+sizeof(anchor)-1)!=bytes.end())return false;
    text=range.address+(it-bytes.begin());
  }
  if(!text)return false;
  const auto references=image.References(read,text,false);
  if(references.size()!=1)return false;
  Body upgrade;
  const auto target=image.Root(read,references[0]);
  if(!target || !image.Decode(read,target,&upgrade))return false;
  uintptr_t map=0;uint32_t native_offset=0;bool anchor_seen=false,upgrade_call=false;
  // Register allocation and inlining are compiler choices. Follow the API receiver
  // saved from RCX and the stack slot passed to slUpgradeInterface instead.
  unsigned receiver=16;
  for(const auto& i:upgrade.code) {
    const auto& d=i.code;
    if(d.opcode==0x89 && d.rex_w && d.modrm_mod==3 && (d.modrm_reg+8*d.rex_r)==1) {
      const unsigned reg=d.modrm_rm+8*d.rex_b;
      if(reg==3 || reg==5 || reg==6 || reg==7 || reg>=12){receiver=reg;break;}
    }
    if(d.opcode==0xe8 || d.opcode==0xff)break;
  }
  bool inline_store=false;
  for(size_t n=0;n<upgrade.code.size();++n) {
    const auto& i=upgrade.code[n];
    anchor_seen|=i.address==references[0] && i.Relative()==text;
    if(i.Is(0x8d,0x0d,0x48) && Contains(image.writable,i.Relative(),8)){if(map)return false;map=i.Relative();}
    if(i.Is(0x8b,0x05,0x48) && Contains(image.writable,i.Relative(),8)
        && n+4<upgrade.code.size() && upgrade.code[n+1].Is(0x85,0xc0,0x48)) {
      for(size_t j=n+2;j<std::min(n+7,upgrade.code.size());++j)upgrade_call|=upgrade.code[j].Is(0xff,0xd0);
    }
    if(i.Is(0xff,0xd0) && n && n+3<upgrade.code.size()) {
      const auto& slot=upgrade.code[n-1];
      const auto& d=slot.code;
      const auto& test=upgrade.code[n+1];const auto& branch=upgrade.code[n+2];
      if(upgrade_call && d.opcode==0x8d && d.rex_w && d.modrm_reg==1 && !d.rex_r
          && (d.modrm_mod==1 || d.modrm_mod==2) && (d.modrm_rm==5 || d.modrm_rm==4)
          && test.Is(0x85,0xc0) && branch.code.opcode==0x0f && branch.code.opcode2==0x84) {
        const auto success=branch.Next()+static_cast<int32_t>(branch.code.imm.imm32);
        for(size_t j=n+3;j<upgrade.code.size();++j) {
          const auto& load=upgrade.code[j];const auto& ld=load.code;
          if(load.address!=success || ld.opcode!=0x8b || !ld.rex_w || ld.modrm_mod!=d.modrm_mod
              || ld.modrm_rm!=d.modrm_rm || ld.rex_b!=d.rex_b || load.Field()!=slot.Field())continue;
          const unsigned result=ld.modrm_reg+8*ld.rex_r;
          // The successful output must be compared before the API field is changed.
          bool compared=false;
          for(size_t k=j+1;k<std::min(j+32,upgrade.code.size());++k) {
            const auto& store=upgrade.code[k];const auto& sd=store.code;
            if(sd.opcode==0xe8 || sd.opcode==0xff)break;
            compared|=sd.opcode==0x39 && sd.rex_w && sd.modrm_mod==3 && (sd.modrm_rm+8*sd.rex_b)==result;
            if(sd.opcode==0x89 && sd.rex_w && (sd.modrm_mod==1 || sd.modrm_mod==2)
                && (sd.modrm_rm+8*sd.rex_b)==receiver && (sd.modrm_reg+8*sd.rex_r)==result && compared) {
              if(native_offset && native_offset!=store.Field())return false;
              native_offset=store.Field();inline_store=true;
            }
          }
        }
      }
    }
    if(i.code.opcode!=0xe8)continue;
    Body setter;
    if(image.Decode(read,i.Target(),&setter) && setter.code.size()==2
        && setter.code[0].Is(0x89,0x51,0x48) && setter.code[1].code.opcode==0xc3) {
      if(native_offset || n==0 || !upgrade.code[n-1].Is(0x89,0xf1,0x48))return false;
      native_offset=setter.code[0].Field();
    }
  }
  if(!anchor_seen || !upgrade_call || (!map && !inline_store) || !native_offset || native_offset>256 || native_offset%8)return false;
  const auto callers=image.References(read,target,true);
  if(callers.empty() || callers.size()>2)return false;
  for(auto address:callers) {
    Body caller;
    if(!image.Decode(read,image.Root(read,address),&caller))return false;
    bool shared_map=false,get_native=false,tls=false,runtime_flag=false,found=false;
    for(size_t n=0;n<caller.code.size();++n) {
      const auto& i=caller.code[n];
      shared_map|=i.code.opcode==0x8d && i.code.modrm_mod==0 && i.code.modrm_rm==5 && i.Relative()==map;
      get_native|=n && i.Is(0xff,0x10) && caller.code[n-1].Is(0x8b,0x01,0x48);
      tls|=i.code.p_seg==0x65;
      runtime_flag|=i.Is(0x80,0x3d) && i.code.imm.imm8==1 && Contains(image.writable,i.Relative(),1);
      if(i.address!=address || i.code.opcode!=0xe8 || i.Target()!=target)continue;
      found=true;
      if(n && caller.code[n-1].Is(0x89,0xf1,0x48) && get_native && tls && runtime_flag
          && n+1<caller.code.size() && caller.code[n+1].code.opcode==0x90) {
        if(out->init_return)return false;
        out->init_return=i.Next();
      } else if(n && n+3<caller.code.size() && caller.code[n-1].Is(0x8b,0x0e,0x48)
          && caller.code[n+1].Is(0x83,0xc6,0x48) && caller.code[n+1].code.imm.imm8==sizeof(void*)
          && (caller.code[n+2].Is(0x39,0xfe,0x48)
              || (caller.code[n+2].code.opcode==0x3b && caller.code[n+2].code.rex_w && caller.code[n+2].code.modrm_reg==6
                  && caller.code[n+2].code.modrm_rm==5 && (caller.code[n+2].code.modrm_mod==1 || caller.code[n+2].code.modrm_mod==2)))
          && caller.code[n+3].code.opcode==0x75
          && caller.code[n+3].Next()+static_cast<int8_t>(caller.code[n+3].code.imm.imm8)==caller.code[n-1].address
          ) {
        if(out->deferred_return)return false;
        out->deferred_return=i.Next();
      } else return false;
    }
    if((map && !shared_map) || !found)return false;
  }
  if(!out->deferred_return)return false;
  out->target=target;out->native_offset=native_offset;return true;
}
// Both COM methods must agree on the underlying pointer and atomic counter.
struct ComLayout {uint32_t native=0,refs=0;uintptr_t lock=0;};
inline bool ComMethod(ReadMemory read,const Image& image,uintptr_t method,bool release,bool reshade,ComLayout* out) {
  *out={};Body body;
  if(!image.Decode(read,method,&body))return false;
  const unsigned owner=reshade?7:3; // validated this -> rdi (ReShade) / rbx (Streamline)
  bool this_saved=false,forward=false,atomic=false,lock_call=false,unlock_call=false;
  uintptr_t unlock=0;
  for(size_t n=0;n<body.code.size();++n) {
    const auto& i=body.code[n];const auto& d=i.code;
    this_saved|=i.Is(0x8b,reshade?0xf9:0xd9,0x48);
    if(reshade && i.Is(0x8d,0x0d,0x48) && n+1<body.code.size() && body.code[n+1].code.opcode==0xe8) {
      std::array<unsigned char,16> bytes{};hde64s jump{};uintptr_t imported=0;
      const auto destination=body.code[n+1].Target();
      if(Contains(image.executable,destination,bytes.size()) && read(destination,bytes.data(),bytes.size())) {
        hde64_disasm(bytes.data(),&jump);
        if(jump.opcode==0xff && jump.modrm==0x25 && !(jump.flags&F_ERROR)
            && read(destination+jump.len+static_cast<int32_t>(jump.disp.disp32),&imported,sizeof(imported))
            && (imported==reinterpret_cast<uintptr_t>(&AcquireSRWLockExclusive) || imported==reinterpret_cast<uintptr_t>(&ReleaseSRWLockExclusive))) {
          if(imported==reinterpret_cast<uintptr_t>(&ReleaseSRWLockExclusive)){unlock_call=true;unlock=i.Relative();continue;}
          if(lock_call || !Contains(image.writable,i.Relative(),sizeof(SRWLOCK)) || i.Relative()%alignof(SRWLOCK))return false;
          out->lock=i.Relative();lock_call=true;
        }
      }
    }
    if(d.opcode==0x0f && d.opcode2==0xc1 && d.p_lock && !d.rex_w && d.modrm_rm==owner && (d.modrm_mod==1 || d.modrm_mod==2)) {
      if(atomic || !n || !this_saved || (reshade && !lock_call))return false;
      const auto& value=body.code[n-1].code;
      if(value.opcode!=0xb8+d.modrm_reg || value.imm.imm32!=(release?UINT32_MAX:1u))return false;
      out->refs=i.Field();atomic=true;
    }
    if(n+2<body.code.size() && d.opcode==0x8b && d.rex_w && d.modrm_reg==1
        && ((d.modrm_rm==owner && (d.modrm_mod==1 || d.modrm_mod==2)) || (!reshade && d.modrm_rm==1 && d.modrm_mod==1))
        && body.code[n+1].Is(0x8b,0x01,0x48) && body.code[n+2].Is(0xff,0x50) && body.code[n+2].Field()==(release?16:8)) {
      if(!forward){out->native=i.Field();forward=true;}
    }
  }
  return this_saved && forward && atomic && out->native && out->native<=4096 && out->native%8==0
      && out->refs>=out->native+8 && out->refs<=4096 && out->refs%4==0
      && (!reshade || (lock_call && unlock_call && unlock==out->lock));
}
inline bool ComPair(ReadMemory read,const Image& image,uintptr_t vtable,bool reshade,ComLayout* out) {
  uintptr_t add=0,release=0;ComLayout a,r;
  if(!Contains(image.data,vtable,3*sizeof(uintptr_t)) || !read(vtable+8,&add,8) || !read(vtable+16,&release,8)
      || !ComMethod(read,image,add,false,reshade,&a) || !ComMethod(read,image,release,true,reshade,&r)
      || a.native!=r.native || a.refs!=r.refs || (reshade && a.lock!=r.lock))return false;
  *out=r;return true;
}
struct DeviceBinding {uintptr_t api_vtable=0,com_vtable=0;uint32_t com_delta=0;ComLayout layout;};
inline bool DiscoverDevice(ReadMemory read,const Image& image,uintptr_t api,uint32_t native_offset,DeviceBinding* out) {
  *out={};
  uintptr_t getter=0;
  Body body;
  if(!read(api,&out->api_vtable,8) || !Contains(image.data,out->api_vtable,8) || !read(out->api_vtable,&getter,8)
      || !image.Decode(read,getter,&body) || body.code.size()!=2
      || !body.code[0].Is(0x8b,0x41,0x48) || body.code[0].Field()!=native_offset
      || body.code[1].code.opcode!=0xc3)return false;
  // Locate the COM base by agreeing native-pointer fields, not a fixed subobject offset.
  for(uint32_t delta=0;delta<=256;delta+=sizeof(uintptr_t)) {
    uintptr_t table=0;ComLayout candidate;
    if(api<delta || !read(api-delta,&table,8) || !ComPair(read,image,table,true,&candidate)
        || candidate.native!=delta+native_offset)continue;
    if(out->com_vtable)return false;
    out->com_vtable=table;out->com_delta=delta;out->layout=candidate;
  }
  return out->com_vtable!=0;
}

}
