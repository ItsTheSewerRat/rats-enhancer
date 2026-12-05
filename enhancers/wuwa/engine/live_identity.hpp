// SPDX-License-Identifier: MIT
#pragma once
#include "lgui_inspector.hpp"
namespace wuwa::inspector {
struct UiLayout { uint32_t alpha=0,children=0,active=0,parent=0,name=0;uintptr_t item_class=0; };
inline UiLayout ui_layout;
inline bool ResolveUiLayout(const lgui::Snapshot& snapshot,UiLayout* output) {
  *output={};
  for(const char* name:{"Alpha","UIChildren","bIsUIActive"})if(!snapshot.properties.contains(name))return false;
  const auto& alpha=snapshot.properties.at("Alpha");const auto& children=snapshot.properties.at("UIChildren");const auto& active=snapshot.properties.at("bIsUIActive");
  if(alpha.type!="FloatProperty" || alpha.size!=4 || children.type!="ArrayProperty" || children.size!=16
      || active.type!="BoolProperty" || active.size!=1 || active.byte_offset!=0 || (active.mask!=1 && active.mask!=255))return false;
  for(const auto offset:{alpha.offset,children.offset,active.offset})if(offset<0x30 || offset>0x10000)return false;
  *output={static_cast<uint32_t>(alpha.offset),static_cast<uint32_t>(children.offset),static_cast<uint32_t>(active.offset)};
  const auto parent=snapshot.properties.find("AttachParent"),name=snapshot.properties.find("displayName");
  if(parent!=snapshot.properties.end() && name!=snapshot.properties.end() && children.object_class
      && parent->second.type=="ObjectProperty" && parent->second.size==8 && parent->second.offset>=0x30 && parent->second.offset<=0x10000
      && name->second.type=="StrProperty" && name->second.size==16 && name->second.offset>=0x30 && name->second.offset<=0x10000) {
    output->parent=parent->second.offset;output->name=name->second.offset;output->item_class=children.object_class;
  }
  return true;
}
struct LiveIdentity {
  uintptr_t address = 0, slot_address = 0;
  lgui::Object object{};
  lgui::Slot slot{};
};
// Read the bounded child list in one transfer, rather than one syscall per child.
// The caller validates both object identities; this validates their live link.
inline bool HasLiveChild(lgui::ReadMemory read,uintptr_t parent,uintptr_t child) {
  lgui::Array before{},after{};
  if(!read(parent+ui_layout.children,&before,sizeof(before)) || !lgui::Inspector::ValidArray(before,4096) || before.count<1)return false;
  std::array<uintptr_t,4096> children;
  if(!read(before.data,children.data(),static_cast<size_t>(before.count)*sizeof(uintptr_t))
      || !read(parent+ui_layout.children,&after,sizeof(after)) || std::memcmp(&before,&after,sizeof(before)))return false;
  return std::find(children.begin(),children.begin()+before.count,child)!=children.begin()+before.count;
}
inline bool ValidateIdentity(lgui::ReadMemory read, const LiveIdentity& expected) {
  lgui::Object object{}, after{};
  lgui::Slot slot{}, last{};
  if (!read(expected.slot_address, &slot, sizeof(slot)) || !read(expected.address, &object, sizeof(object))
      || slot.object != expected.address || slot.serial != expected.slot.serial
      || (slot.flags & ((1u << 28) | (1u << 29))) || (object.flags & (0x10 | 0x20 | 0x8000 | 0x10000))
      || object.index != expected.object.index || object.type != expected.object.type || object.vtable != expected.object.vtable
      || object.outer != expected.object.outer || std::memcmp(&object.name, &expected.object.name, sizeof(object.name))) return false;
  return read(expected.address, &after, sizeof(after)) && read(expected.slot_address, &last, sizeof(last))
         && !std::memcmp(&object, &after, sizeof(object)) && !std::memcmp(&slot, &last, sizeof(slot));
}
inline bool ResolveLiveIdentity(lgui::ReadMemory read,uintptr_t object_array,uintptr_t address,LiveIdentity* identity) {
  *identity={};lgui::Object object{};lgui::ObjectArray array{};uintptr_t chunk=0;
  if(!read(address,&object,sizeof(object)) || object.index<0 || !read(object_array,&array,sizeof(array))
      || array.count<0 || array.count>1000000 || object.index>=array.count || array.num_chunks<1 || array.num_chunks>128
      || object.index/65536>=array.num_chunks || !read(array.chunks+(object.index/65536)*8,&chunk,8))return false;
  identity->address=address;identity->object=object;identity->slot_address=chunk+(object.index%65536)*sizeof(lgui::Slot);
  return read(identity->slot_address,&identity->slot,sizeof(identity->slot)) && ValidateIdentity(read,*identity);
}
struct UiAncestry {std::vector<LiveIdentity> items;std::string path;};
inline bool ReadUiName(lgui::ReadMemory read,const LiveIdentity& identity,std::string* name) {
  if(!ui_layout.name || !ui_layout.item_class)return false;
  uintptr_t type=identity.object.type;bool item=false;
  for(unsigned depth=0;type && depth<16;++depth) {
    if(type==ui_layout.item_class){item=true;break;}
    if(!read(type+0x48,&type,sizeof(type)))return false;
  }
  lgui::Array text{},after{};std::array<char16_t,256> buffer{};
  if(!item || !read(identity.address+ui_layout.name,&text,sizeof(text)) || !lgui::Inspector::ValidArray(text,2048)
      || text.count<1 || text.count>static_cast<int>(buffer.size()) || !read(text.data,buffer.data(),text.count*sizeof(char16_t))
      || buffer[text.count-1]!=0 || !read(identity.address+ui_layout.name,&after,sizeof(after)) || std::memcmp(&text,&after,sizeof(text)))return false;
  *name=lgui::Utf8(std::u16string(buffer.data(),text.count-1));
  return !name->empty() && name->find('/')==std::string::npos && name->find('\0')==std::string::npos;
}
// Bounded direct lineage: no global snapshot, metadata scan, asset reads or
// managed calls. The bidirectional link check refuses stale/reparented objects.
inline bool ResolveUiAncestry(lgui::ReadMemory read,uintptr_t array,uintptr_t address,const LiveIdentity& root,UiAncestry* result) {
  *result={};if(!ui_layout.parent || !root.address)return false;
  for(unsigned depth=0;address && depth<24;++depth) {
    if(std::any_of(result->items.begin(),result->items.end(),[&](const auto& item){return item.address==address;}))return false;
    LiveIdentity identity;std::string name;
    if(!ResolveLiveIdentity(read,array,address,&identity) || !ReadUiName(read,identity,&name))return false;
    if(!result->items.empty() && !HasLiveChild(read,address,result->items.back().address))return false;
    result->path=name+(result->path.empty()?"":"/"+result->path);result->items.push_back(identity);
    if(address==root.address)return identity.slot.serial==root.slot.serial && ValidateIdentity(read,root);
    if(!read(address+ui_layout.parent,&address,sizeof(address)))return false;
  }
  return false;
}
inline bool ValidateNativeChain(lgui::ReadMemory read,const lgui::CombatSignal& signal) {
  for(const auto& object:signal.objects)
    if(!ValidateIdentity(read,{object.address,object.slot_address,object.object,object.slot}))return false;
  for(const auto& link:signal.links) {
    uintptr_t value=0;
    if(!read(link.field,&value,sizeof(value)) || value!=link.value)return false;
  }
  return true;
}
} // namespace wuwa::inspector
