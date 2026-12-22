#pragma once
// SPDX-License-Identifier: MIT
#include "../core/checked_memory.hpp"
#include <hde64.h>
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>
namespace wuwa::hdr {

struct Ins { uintptr_t pc=0;hde64s d{};uintptr_t Relative()const{return pc+d.len+static_cast<int32_t>(d.disp.disp32);}uintptr_t Target()const{return pc+d.len+static_cast<int32_t>(d.imm.imm32);} };
struct Body {
 uintptr_t begin=0,end=0;std::vector<Ins> code;
 bool Load(uintptr_t target){
  begin=target;end=target;code.clear();DWORD64 image=0;auto* f=RtlLookupFunctionEntry(target,&image,nullptr);RUNTIME_FUNCTION entry{};
  if(!f || image!=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) || !memory::Read(reinterpret_cast<uintptr_t>(f),&entry,sizeof(entry)) || image+entry.BeginAddress!=target)return false;
  for(unsigned fragments=0;fragments<32;++fragments){
   end=image+entry.EndAddress;if(end<=begin || end-begin>65536)return false;
   DWORD64 next_image=0;auto* next=RtlLookupFunctionEntry(end,&next_image,nullptr);RUNTIME_FUNCTION following{};
   if(!next || next_image!=image || !memory::Read(reinterpret_cast<uintptr_t>(next),&following,sizeof(following)) || following.BeginAddress!=entry.EndAddress)break;
   auto root=following;bool chained=false;
   for(unsigned depth=0;depth<16;++depth){std::array<unsigned char,4> h{};if(!memory::Read(image+root.UnwindData,h.data(),4))return false;if(!(h[0]&32)){chained=image+root.BeginAddress==begin;break;}if(!memory::Read(image+root.UnwindData+4+((h[2]+1)&~1u)*2,&root,sizeof(root)))return false;}
   if(!chained)break;entry=following;if(fragments==31)return false;
  }
  std::vector<unsigned char> bytes(end-begin+16);if(!memory::Read(begin,bytes.data(),end-begin))return false;
  for(size_t n=0;n<end-begin;){Ins i;i.pc=begin+n;hde64_disasm(bytes.data()+n,&i.d);if(!i.d.len || i.d.flags&F_ERROR || n+i.d.len>end-begin)return false;if(!n && (i.d.opcode==0xe9 || i.d.opcode==0xeb || (i.d.opcode==0xff && i.d.modrm_reg==4)))return false;code.push_back(i);n+=i.d.len;}
  return !code.empty();
 }
 std::vector<uintptr_t> Calls()const{std::vector<uintptr_t> out;for(const auto& i:code)if(i.d.opcode==0xe8)out.push_back(i.Target());return out;}
 bool Has(unsigned op,unsigned modrm)const{for(const auto& i:code)if(i.d.opcode==op && i.d.modrm==modrm)return true;return false;}
 bool Text(const wchar_t* expected)const{
  const size_t count=wcslen(expected)+1;std::vector<wchar_t> text(count);
  for(const auto& i:code)if(i.d.opcode==0x8d && i.d.modrm_mod==0 && i.d.modrm_rm==5 && memory::Read(i.Relative(),text.data(),count*2) && !memcmp(text.data(),expected,count*2))return true;
  return false;
 }
};
inline bool Unique(uintptr_t value,uintptr_t* output){if(!value || (*output && *output!=value))return false;*output=value;return true;}
inline uintptr_t TypedStore(const Body& body){uintptr_t result=0;bool getter=false;for(const auto& i:body.code)getter|=i.d.opcode==0xff && i.d.modrm==0x52 && i.d.disp.disp8==0x58;for(const auto& i:body.code){if(i.d.opcode==0xff && i.d.modrm==0x52 && i.d.disp.disp8==0x58)getter=true;if(getter && i.d.opcode==0x89 && i.d.rex_w && i.d.modrm==5)result=i.Relative();}return result;}

// Snapshot immutable code and metadata once per binding attempt. Runtime hooks
// keep only the validated addresses and field offsets, not this scan storage.
struct Metadata {
 struct Section {uintptr_t address=0;bool executable=false;std::vector<unsigned char> bytes;};
 uintptr_t base=0;
 uint32_t image_size=0;
 std::vector<Section> sections;
 bool Executable(uintptr_t target,size_t length)const{
  return length && std::any_of(sections.begin(),sections.end(),[&](const auto& code){
   return code.executable && target>=code.address && code.bytes.size()>=length &&
          target-code.address<=code.bytes.size()-length;
  });
 }
 bool Load(){
  base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
  if(!memory::Read(base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 || dos.e_lfanew>1048576 || !memory::Read(base+dos.e_lfanew,&nt,sizeof(nt)) || nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 || nt.FileHeader.NumberOfSections>96)return false;
  image_size=nt.OptionalHeader.SizeOfImage;
  size_t total=0;
  for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i){IMAGE_SECTION_HEADER h{};if(!memory::Read(base+dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader+i*sizeof(h),&h,sizeof(h)))return false;
   if(!(h.Characteristics&IMAGE_SCN_MEM_READ) || (h.Characteristics&(IMAGE_SCN_MEM_DISCARDABLE|IMAGE_SCN_MEM_WRITE)) || !h.Misc.VirtualSize)continue;
   if(h.VirtualAddress>nt.OptionalHeader.SizeOfImage || h.Misc.VirtualSize>nt.OptionalHeader.SizeOfImage-h.VirtualAddress || h.Misc.VirtualSize>128*1024*1024 || total+h.Misc.VirtualSize>512*1024*1024)return false;
   Section section;section.address=base+h.VirtualAddress;section.executable=(h.Characteristics&IMAGE_SCN_MEM_EXECUTE)!=0;section.bytes.resize(h.Misc.VirtualSize);
   if(!memory::Read(section.address,section.bytes.data(),section.bytes.size()))return false;total+=section.bytes.size();sections.push_back(std::move(section));
  }
  return !sections.empty();
 }
 uintptr_t Root(uintptr_t address)const{
  DWORD64 image=0;auto* found=RtlLookupFunctionEntry(address,&image,nullptr);RUNTIME_FUNCTION entry{};
  if(!found || image!=base || !memory::Read(reinterpret_cast<uintptr_t>(found),&entry,sizeof(entry)))return 0;
  for(unsigned depth=0;depth<16;++depth){std::array<unsigned char,4> header{};if(!memory::Read(base+entry.UnwindData,header.data(),4) || (header[0]&7)!=1)return 0;if(!(header[0]&32))return base+entry.BeginAddress;if(!memory::Read(base+entry.UnwindData+4+((header[2]+1)&~1u)*2,&entry,sizeof(entry)))return 0;}
  return 0;
 }
 std::vector<uintptr_t> References(uintptr_t address,unsigned opcode)const{
  std::vector<uintptr_t> roots;
  for(const auto& section:sections)if(section.executable){const auto& bytes=section.bytes;for(size_t i=0;i+7<=bytes.size();++i){
   if((bytes[i]!=0x48 && bytes[i]!=0x4c) || bytes[i+1]!=opcode || (bytes[i+2]&0xc7)!=5)continue;int32_t relative=0;memcpy(&relative,bytes.data()+i+3,4);
   if(section.address+i+7+relative!=address)continue;const auto root=Root(section.address+i);if(!root)return {};roots.push_back(root);
  }}
  std::sort(roots.begin(),roots.end());roots.erase(std::unique(roots.begin(),roots.end()),roots.end());return roots;
 }
 uintptr_t Named(const wchar_t* name,std::vector<uintptr_t>* matches=nullptr)const{
  const size_t count=(wcslen(name)+1)*2;uintptr_t text=0;
  for(const auto& section:sections)if(!section.executable){const auto& bytes=section.bytes;for(size_t i=0;i+count<=bytes.size();i+=2)if((!i || (!bytes[i-1] && !bytes[i-2])) && !memcmp(bytes.data()+i,name,count)){if(text)return 0;text=section.address+i;}}
  if(!text)return 0;auto roots=References(text,0x8d);if(matches)*matches=roots;return roots.size()==1?roots.front():0;
 }
 std::vector<uintptr_t> LguiConsumers()const{Body registration;if(!registration.Load(Named(L"r.Kuro.RenderLGUI")))return {};const auto value=TypedStore(registration);return value?References(value,0x8b):std::vector<uintptr_t>{};}
};

inline uint32_t Field(const Metadata& metadata,const wchar_t* name,unsigned type){
 Body b;if(!b.Load(metadata.Named(name)))return 0;uint32_t result=0;bool scalar=false;
 for(const auto& i:b.code){if(i.d.opcode==0xc7 && i.d.modrm==0x44 && i.d.sib==0x24 && i.d.disp.disp8==0x30){if(result)return 0;result=i.d.imm.imm32;}if(i.d.opcode==0xc6 && i.d.modrm==0x44 && i.d.sib==0x24 && i.d.disp.disp8==0x34 && i.d.imm.imm8==type)scalar=true;}
 return scalar && result<0x10000?result:0;
}
struct Bindings {
 const char* failure="Unavailable: native bindings";
 uintptr_t late=0,early=0,early_pass=0,after=0,after_pass=0,slate=0,batches=0,pass=0,external=0,uniform=0,hdr_value=0,composite_value=0;
 uint32_t hdr=0,viewport_ui=0,uniform_data=0,params_color=0,params_load=0,stencil=0,rect=0,rdg_extent=0,after_viewport=0,after_extent=0,after_rect=0,width=0,height=0,format=0,pool_texture=0;
};
// The pass owns a copy of the fifth argument. Its destination follows
// the render graph's base pass, whose size changes between engine builds.
// Confirm both the constructor ABI and the actual copy from the stack.
inline uint32_t PassCapture(const Body& body, bool overlay) {
 bool flags=false,params=false,owner=false,stack=false,copy=false;
 uint32_t destination=0;
 for(const auto& i:body.code) {
  const auto& d=i.d;
  flags|=d.opcode==0x0f && d.opcode2==0xb7 && d.modrm==0xd9 && d.rex_b;
  params|=d.opcode==0x89 && d.rex_w && d.rex_r && d.modrm==0x44 && d.sib==0x24 && d.disp.disp8==0x20;
  owner|=d.opcode==0x8b && d.rex_w && !d.rex_r && !d.rex_b && d.modrm==0xf1;
  stack|=d.opcode==0x8b && d.rex_w && d.modrm==0x44 && d.sib==0x24 && d.disp.disp8>=0x28;
  if(stack && d.opcode==0x0f && d.opcode2==0x10 && !d.p_rep && d.modrm==0)copy=true;
  const bool store=overlay ? d.opcode==0x8d && d.rex_w && d.modrm==0x96
                           : copy && d.opcode==0x0f && d.opcode2==0x11 && !d.p_rep && d.modrm==0x86;
  if(owner && store && !d.rex_b && !d.rex_r && !destination)destination=d.disp.disp32;
 }
 if(!flags || !params || !owner || !stack || !copy || destination<128 || destination>512 || (destination&7))return 0;
 return destination;
}
inline bool Resolve(Bindings* result){
 *result={};
 Metadata metadata;if(!metadata.Load())return false;
 result->failure="Unavailable: HDR view fields";
 Bindings b;
 b.hdr=Field(metadata,L"bEnableHDRMode",3);
 if(!b.hdr || Field(metadata,L"LGUIHDRNits",4)!=b.hdr+4)return false;
 result->failure="Unavailable: LGUI pass setup";
 const auto consumers=metadata.LguiConsumers();
 Body late;
 for(auto target:consumers){
  Body c;if(!c.Load(target) || !c.Text(L"r.NGX.DLSS.Enable") || !c.Text(L"r.FidelityFX.FSR3.Enabled"))continue;
  if(!Unique(target,&b.late))return false;
  late=std::move(c);
 }
 if(!b.late)return false;
 uintptr_t builder=0,fill=0;Body uniform;
 uint32_t overlay_capture=0;
 for(auto target:late.Calls()){
  Body c;if(!c.Load(target))continue;bool allocation=false,tail=false;
  for(const auto& i:c.code){allocation|=i.d.opcode==0xb9 && i.d.imm.imm32>b.hdr+4 && i.d.imm.imm32<b.hdr+0x100;tail|=i.d.opcode==0xe9 && (i.Target()<c.begin || i.Target()>=c.end);}
  if(allocation && tail){if(!Unique(target,&builder))return false;uniform=std::move(c);}
  if(const auto offset=PassCapture(c,true)){
   if(!Unique(target,&b.pass))return false;
   overlay_capture=offset;
  }
 }
 if(!builder || !b.pass)return false;
 for(const auto& i:uniform.code)if(i.d.opcode==0xe9 && (i.Target()<uniform.begin || i.Target()>=uniform.end))if(!Unique(i.Target(),&b.uniform))return false;
 for(auto target:uniform.Calls()){Body c;if(c.Load(target) && c.Text(L"r.HDR.EnableHDROutput"))if(!Unique(target,&fill))return false;}
 Body f,u;if(!fill || !b.uniform || !f.Load(fill) || !u.Load(b.uniform))return false;
 b.hdr_value=TypedStore(f);if(!b.hdr_value)return false;
 result->failure="Unavailable: texture registration";
 // In the HDR view builder, the same render graph method registers
 // fallback textures and local pooled references. Its internal implementation
 // varies. Verify the three arguments at their call sites and the returned
 // texture stores, independently of the shape of the method body.
 unsigned fallback_refs=0,local_refs=0,flagged_refs=0,texture_stores=0;
 uintptr_t candidate=0;
 for(size_t n=3;n<f.code.size();++n){
  const auto& call=f.code[n];if(call.d.opcode!=0xe8)continue;
  uint8_t local_offset=0;
  bool graph=false,defaults=false,local=false,zero=false,flag=false;
  for(size_t j=n;j>0 && n-j<4;--j){
   const auto& a=f.code[j-1].d;
   if(a.opcode==0xe8)break;
   graph|=a.opcode==0x8b && a.rex_w && !a.rex_r && a.rex_b && a.modrm==0xcf;
   defaults|=a.opcode==0x8d && a.rex_w && !a.rex_r && !a.rex_b && a.modrm==0x15;
   if(a.opcode==0x8d && a.rex_w && !a.rex_r && !a.rex_b && a.modrm==0x55){
    local=true;
    local_offset=a.disp.disp8;
   }
   zero|=a.opcode==0x33 && a.rex_r && a.rex_b && a.modrm==0xc0;
   flag|=a.opcode==0xb0 && a.rex_b && a.imm.imm8==1;
  }
  if(!graph || (!defaults && !local) || (!zero && !flag))continue;
  if(!Unique(call.Target(),&candidate))return false;
  fallback_refs+=defaults && zero;
  local_refs+=local && zero;
  flagged_refs+=local && flag;
  if(local && n+2<f.code.size()){
   const auto& reload=f.code[n+1].d;
   const auto& store=f.code[n+2].d;
   if(reload.opcode==0x8b && reload.rex_w && !reload.rex_b && reload.modrm==0x4d && reload.disp.disp8==local_offset &&
      store.opcode==0x89 && store.rex_w && !store.rex_r && store.modrm==0x86 &&
      store.disp.disp32 && store.disp.disp32<b.hdr && !(store.disp.disp32&7))++texture_stores;
  }
 }
 // Forward to the same entry as the native calls. This is a callee, not
 // a detour site. Leaf functions and jump stubs can lack unwind records.
 if(fallback_refs<2 || local_refs<2 || !flagged_refs || texture_stores<2 || !metadata.Executable(candidate,1))return false;

 b.external=candidate;
 result->failure="Unavailable: LGUI pass layout";
 uint32_t data=0,base=0;
 for(const auto& i:u.code){if(i.d.opcode==0x89 && i.d.modrm==0x6b && i.d.rex_w)data=i.d.disp.disp8;if(i.d.opcode==0x83 && i.d.modrm==0xc3 && i.d.rex_w)base=i.d.imm.imm8;}
 if(!base || data<=base || data-base>64)return false;b.uniform_data=data-base;
 uint32_t params=0,color=0,load=0;
 for(const auto& i:late.code){
  if(i.d.opcode==0x8d && i.d.rex_r && i.d.rex_b && i.d.modrm==0x47)params=i.d.disp.disp8;
  if(i.d.opcode==0x0f && i.d.opcode2==0x11 && i.d.rex_b && i.d.modrm==0x47 && !i.d.p_rep)color=i.d.disp.disp8;
  if(i.d.opcode==0x0f && i.d.opcode2==0x11 && i.d.rex_b && i.d.modrm==0x4f && i.d.p_rep==0xf2)load=i.d.disp.disp8;
  if(i.d.opcode==0x0f && i.d.opcode2==0x10 && !i.d.p_rep && i.d.modrm==0x86)b.rect=i.d.disp.disp32;
  if(i.d.opcode==0x38 && i.d.rex_r && i.d.modrm==0xa6)b.stencil=i.d.disp.disp32;
 }
 if(!params || color<=params || load<=color || load-color!=16 || !b.stencil)return false;b.params_color=color-params;b.params_load=load-params;
 // The earlier screen-space pass receives direct color/depth arguments like
 // the late pass. Other consumers take reference arguments: never treat those
 // as this ABI. Corroborate its parameter layout and shared native constructor.
 Body late_pass;if(!late_pass.Load(b.pass))return false;const auto base_calls=late_pass.Calls();
 for(auto target:consumers){
  if(target==b.late)continue;Body c;if(!c.Load(target) || c.code.size()<3)continue;
  const auto& a=c.code[0].d;const auto& d=c.code[1].d;const auto& e=c.code[2].d;
  if(a.opcode!=0x89 || a.modrm!=0x4c || a.sib!=0x24 || !a.rex_r || !a.rex_w || a.disp.disp8!=0x20 ||
     d.opcode!=0x89 || d.modrm!=0x44 || d.sib!=0x24 || !d.rex_r || !d.rex_w || d.disp.disp8!=0x18 ||
     e.opcode!=0x89 || e.modrm!=0x4c || e.sib!=0x24 || e.rex_r || !e.rex_w || e.disp.disp8!=8)continue;
  const auto calls=c.Calls();if(std::find(calls.begin(),calls.end(),builder)==calls.end())continue;
  uint32_t uniform_offset=0,color_offset=0,load_offset=0,param_offset=0;bool view_rect=false,view_stencil=false;
  for(const auto& i:c.code){
   if(i.d.opcode==0x89 && i.d.modrm==0x46 && i.d.rex_w && i.d.rex_b)uniform_offset=i.d.disp.disp8;
   if(i.d.opcode==0x0f && i.d.opcode2==0x11 && i.d.modrm==0x46 && i.d.rex_b && !i.d.p_rep)color_offset=i.d.disp.disp8;
   if(i.d.opcode==0x0f && i.d.opcode2==0x11 && i.d.modrm==0x4e && i.d.rex_b && i.d.p_rep==0xf2)load_offset=i.d.disp.disp8;
   if(i.d.opcode==0x8d && i.d.modrm==0x46 && i.d.rex_w && i.d.rex_b && i.d.rex_r)param_offset=i.d.disp.disp8;
   view_rect|=i.d.opcode==0x0f && i.d.opcode2==0x10 && i.d.modrm==0xb4 && i.d.sib==0x24 && i.d.rex_b && i.d.disp.disp32==b.rect;
   view_stencil|=i.d.opcode==0x80 && i.d.modrm==0xbc && i.d.sib==0x24 && i.d.rex_b && i.d.disp.disp32==b.stencil && !i.d.imm.imm8;
  }
  if(!uniform_offset || param_offset!=uniform_offset || color_offset-param_offset!=b.params_color || load_offset-param_offset!=b.params_load || !view_rect || !view_stencil)return false;
  uintptr_t constructor=0;
  for(auto call:calls){Body p;if(!p.Load(call) || p.Calls()!=base_calls)continue;
   if(PassCapture(p,true)==overlay_capture && !Unique(call,&constructor))return false;
  }
  if(!constructor || !Unique(target,&b.early) || !Unique(constructor,&b.early_pass))return false;
 }
 if(!b.early || !b.early_pass)return false;
 // The after-postprocess pass takes FScreenPassTexture references, unlike the
 // two overlay entries above. Keep its native view/depth calculations intact.
 // Before-bloom content deliberately uses a different color-space contract.
 for(auto target:consumers){
  if(target==b.late || target==b.early)continue;Body c;if(!c.Load(target) || c.Text(L"LGUIBeforeBloom"))continue;
  const auto calls=c.Calls();if(std::find(calls.begin(),calls.end(),builder)==calls.end())continue;
  bool color_ref=false,depth_ref=false,color_rect=false,depth_rect=false,stencil=false;
  uint32_t extent_color=0,extent_depth=0,uniform_offset=0,color_offset=0,load_offset=0,param_offset=0;
  for(size_t n=0;n<c.code.size();++n){const auto& i=c.code[n];
   if(n<24 && i.d.opcode==0x8b && i.d.rex_w && i.d.rex_b && !i.d.rex_r){color_ref|=i.d.modrm==0;depth_ref|=i.d.modrm==1;}
   color_rect|=i.d.opcode==0x0f && i.d.opcode2==0x10 && !i.d.p_rep && i.d.modrm==0x40 && i.d.disp.disp8==8;
   depth_rect|=i.d.opcode==0x0f && i.d.opcode2==0x10 && !i.d.p_rep && i.d.modrm==0x4d && i.d.rex_b && i.d.disp.disp8==8;
   if(i.d.opcode==0x8b && i.d.rex_w && i.d.modrm==0x7f)extent_color=i.d.disp.disp8;
   if(i.d.opcode==0x8b && i.d.rex_w && i.d.modrm==0x70)extent_depth=i.d.disp.disp8;
   if(i.d.opcode==0x89 && i.d.rex_w && i.d.rex_b && i.d.modrm==0x45)uniform_offset=i.d.disp.disp8;
   if(i.d.opcode==0x0f && i.d.opcode2==0x11 && !i.d.p_rep && i.d.rex_b && i.d.modrm==0x45)color_offset=i.d.disp.disp8;
   if(i.d.opcode==0x0f && i.d.opcode2==0x11 && i.d.p_rep==0xf2 && i.d.rex_b && i.d.modrm==0x4d)load_offset=i.d.disp.disp8;
   if(i.d.opcode==0x8d && i.d.rex_w && i.d.rex_b && i.d.rex_r && i.d.modrm==0x45)param_offset=i.d.disp.disp8;
   stencil|=i.d.opcode==0x80 && i.d.modrm==0xb8 && i.d.disp.disp32==b.stencil && !i.d.imm.imm8;
  }
  if(!color_ref || !depth_ref || !color_rect || !depth_rect || !stencil || !extent_color || extent_color!=extent_depth ||
     !uniform_offset || uniform_offset!=param_offset || color_offset-param_offset!=b.params_color || load_offset-param_offset!=b.params_load)continue;
  uintptr_t constructor=0;
  for(auto call:calls){Body p;if(!p.Load(call) || p.Calls()!=base_calls)continue;
   const auto capture=PassCapture(p,false);
   if(capture && capture<=overlay_capture && overlay_capture-capture<16 && !Unique(call,&constructor))return false;
  }
  if(!constructor || !Unique(target,&b.after) || !Unique(constructor,&b.after_pass))return false;
  // The draw callback receives viewport, color/depth extents and color/depth
  // rectangles by value. Derive the color fields from the native capture stores
  // so output resizing never overwrites its independent depth mapping.
  int capture_base=0,color_extent=0,depth_extent=0;std::vector<int> rectangles;
  for(size_t n=0;n<c.code.size();++n){const auto& i=c.code[n];
   if(i.d.opcode==0x0f && i.d.opcode2==0x11 && !i.d.p_rep && i.d.modrm==0x75)rectangles.push_back(static_cast<int8_t>(i.d.disp.disp8));
   if(i.d.opcode==0x89 && i.d.rex_w && !i.d.rex_r && i.d.modrm==0x7d)color_extent=static_cast<int8_t>(i.d.disp.disp8);
   if(i.d.opcode==0x89 && i.d.rex_w && !i.d.rex_r && i.d.modrm==0x75)depth_extent=static_cast<int8_t>(i.d.disp.disp8);
   if(i.d.opcode==0xe8 && i.Target()==constructor){
    for(size_t j=n;j>0 && n-j<8;--j){const auto& p=c.code[j-1].d;if(p.opcode==0x8d && p.rex_w && !p.rex_r && p.modrm==0x45){capture_base=static_cast<int8_t>(p.disp.disp8);break;}}
   }
  }
  std::sort(rectangles.begin(),rectangles.end());
  if(!capture_base || rectangles.size()!=2 || rectangles[0]<=capture_base || rectangles[0]-capture_base>64 ||
     color_extent!=rectangles[0]+16 || depth_extent!=color_extent+8 || rectangles[1]!=depth_extent+8)return false;
  b.after_viewport=rectangles[0]-capture_base;b.after_extent=color_extent-capture_base;b.after_rect=rectangles[1]-capture_base;
  b.rdg_extent=extent_color;
 }
 if(!b.after || !b.after_pass || !b.rdg_extent)return false;
 result->failure="Unavailable: Slate UI target";
 b.slate=metadata.Named(L"SlateComposite");Body slate;if(!slate.Load(b.slate) || !slate.Text(L"UITargetRT") || !slate.Text(L"HDRSourceRT"))return false;
 for(size_t n=0;n<slate.code.size();++n){Body single;single.code={slate.code[n]};if(!single.Text(L"UITargetRT"))continue;for(size_t j=n;j>0 && n-j<45;--j){const auto& i=slate.code[j-1];if(i.d.opcode==0x8d && i.d.rex_r && i.d.rex_b && i.d.modrm==0x4d){if(b.viewport_ui)return false;b.viewport_ui=i.d.disp.disp8;break;}}}
 std::vector<uintptr_t> composite_roots;metadata.Named(L"r.HDR.UI.CompositeMode",&composite_roots);for(auto target:composite_roots){Body c;if(c.Load(target) && c.end-c.begin<=160){const auto value=TypedStore(c);if(value && !Unique(value,&b.composite_value))return false;}}
 if(!b.viewport_ui || !b.composite_value || !b.rect)return false;
 b.batches=metadata.Named(L"SlateBatches");Body batches;if(!b.batches || !batches.Load(b.batches) || !batches.Has(0x84,0xf6))return false;
 for(size_t n=0;n<slate.code.size();++n){const auto& i=slate.code[n];
  if(i.d.opcode!=0x8b || !i.d.rex_b || i.d.modrm!=0x4d || i.d.disp.disp8!=b.viewport_ui)continue;
  for(size_t j=n+1;j<slate.code.size() && j<n+24;++j){const auto& a=slate.code[j];
   if(a.d.opcode==0x8b && a.d.modrm==0x49 && a.d.rex_w && !b.pool_texture)b.pool_texture=a.d.disp.disp8;
   if(a.d.opcode==0x39 && a.d.modrm==0x78){if(a.d.rex_r)b.width=a.d.disp.disp8;else b.height=a.d.disp.disp8;}
   if(a.d.opcode==0x0f && a.d.opcode2==0xb6 && a.d.modrm==0x48)b.format=a.d.disp.disp8;
  }
  if(b.width && b.height && b.format)break;
 }
 if(!b.pool_texture || b.height!=b.width+4 || !b.format || b.width>=512 || b.format>=512)return false;
 *result=b;return true;
}
struct ViewportLifetime {uintptr_t destroy=0,release=0;};
inline bool ResolveViewport(uintptr_t table,const Bindings& binding,ViewportLifetime* output){
 *output={};std::array<uintptr_t,8> methods{};if(!memory::Read(table,methods.data(),sizeof(methods)))return false;
 Body destroy;if(!destroy.Load(methods[0]))return false;
 bool identity=false,ui=false,scene=false,pool_release=false;
 for(const auto& i:destroy.code){
  identity|=i.d.opcode==0x8d && i.d.modrm==5 && i.Relative()==table;
  if(i.d.opcode==0x8b && i.d.modrm==0x4e && i.d.rex_w){ui|=i.d.disp.disp8==binding.viewport_ui;scene|=i.d.disp.disp8==binding.viewport_ui+16;}
  pool_release|=i.d.opcode==0xff && i.d.modrm==0x50 && i.d.disp.disp8==0x40;
 }
 if(!identity || !ui || !scene || !pool_release)return false;
 uintptr_t release=0;
 for(size_t n=1;n<methods.size();++n){Body body;if(!body.Load(methods[n]))continue;bool clear_ui=false,clear_scene=false,call=false;
  for(const auto& i:body.code){if(i.d.opcode==0xc7 && i.d.modrm==0x43 && i.d.rex_w && !i.d.imm.imm32){clear_ui|=i.d.disp.disp8==binding.viewport_ui;clear_scene|=i.d.disp.disp8==binding.viewport_ui+16;}call|=i.d.opcode==0xff && i.d.modrm==0x50 && i.d.disp.disp8==0x40;}
  if(clear_ui && clear_scene && call && !Unique(methods[n],&release))return false;
 }
 if(!release)return false;*output={methods[0],release};return true;
}

}
