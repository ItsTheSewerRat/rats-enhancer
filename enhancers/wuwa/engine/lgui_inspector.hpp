// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wuwa::inspector::lgui {

// Memory access is the only host boundary. No UObject methods or game callbacks.
using ReadMemory = bool (*)(uintptr_t, void*, size_t);
struct Range {
  uintptr_t address;
  size_t size;
};
struct Name {
  uint32_t comparison, display, number;
};
struct Object {
  uintptr_t vtable;
  uint32_t flags;
  int32_t index;
  uintptr_t type;
  Name name;
  uint32_t padding;
  uintptr_t outer;
};
static_assert(sizeof(Object) == 0x30);
struct Slot {
  uintptr_t object;
  uint32_t flags;
  int32_t cluster;
  int32_t serial;
  uint32_t padding;
};
static_assert(sizeof(Slot) == 0x18);
struct Array {
  uintptr_t data;
  int32_t count, capacity;
};
struct ObjectArray {
  uintptr_t chunks, preallocated;
  int32_t capacity, count, max_chunks, num_chunks;
};
static_assert(sizeof(ObjectArray) == 0x20);
struct Property {
  uintptr_t address = 0;
  uintptr_t object_class = 0;
  std::string type;
  int32_t offset = 0, size = 0;
  uint8_t byte_offset = 0, mask = 0;
  uint64_t flags = 0;
};
struct Item {
  uintptr_t live_address = 0, slot_address = 0;
  int32_t index = 0, serial = 0;
  std::string object_name, class_name, display_name, outer_name;
  bool active = false;
  float alpha = 0, width = 0, height = 0;
  std::vector<int32_t> children, parents;
  size_t unavailable_children = 0;
  Array children_descriptor{};
  Array display_descriptor{};
  std::map<std::string, std::string> evidence;
  uintptr_t instance_vtable = 0;
};
struct Setter {
  std::string name, owner_name, package_name;
  uintptr_t address=0, slot_address=0;
  int32_t index = 0, serial = 0;
  uint32_t flags = 0;
  uintptr_t native_thunk = 0;
  std::map<std::string, Property> parameters;
};
struct NativeObject {
  uintptr_t address=0,slot_address=0;
  Object object{}; Slot slot{};
};
struct OutlineMetadata {
  Setter scalar_setter;
  Name parameter{};
  uint32_t scalar_offset=0;
  std::vector<NativeObject> instances;
  bool complete=false;
};
struct NativeLink { uintptr_t field=0,value=0; };
struct CombatSignal {
  std::vector<NativeObject> objects;
  std::vector<NativeLink> links;
  uintptr_t field=0;
  uint8_t mask=0;
};
struct LocalPlayerBinding { NativeObject pawn; CombatSignal chain; };
struct RenderCombatBinding {
  CombatSignal signal;
  uintptr_t world=0,subsystem=0;
  unsigned candidates=0;
  std::string status="Not inspected";
};
struct SkillCameraBinding {
  Setter method;
  NativeObject owner;
  uint32_t config_offset=0,config_size=0,pawn_offset=0;
  std::array<uint32_t,7> zoom_flags{};
  uint32_t additive_distance=0;
};
struct CameraConfigBinding {
  NativeObject asset,library;
  uintptr_t map_field=0,pawn_field=0; Array entries{};
  std::array<uintptr_t,6> values{};
  std::array<uint8_t,6> keys{};
};
struct Snapshot {
  static constexpr size_t kMaxUiItems=16000;
  CameraConfigBinding camera_config;
  std::array<SkillCameraBinding,3> skill_cameras;
  RenderCombatBinding render_combat;
  std::vector<LocalPlayerBinding> local_players;

  std::string status;
  uintptr_t object_array = 0, name_pool = 0;
  size_t slots = 0, skipped = 0, defaults = 0;
  bool complete = false, reused_roots=false;
  bool hierarchy_type_rejected=false;
  std::map<std::string, Property> properties;
  std::vector<Item> items;
  std::unordered_map<int32_t,size_t> item_lookup;
  std::unordered_map<uintptr_t,size_t> address_lookup;
  std::unordered_map<int32_t,std::string> item_paths;
  std::unordered_map<std::string,std::vector<size_t>> path_lookup, sprite_lookup;
  bool paths_indexed=false;
  const Item* FindItem(int32_t index) const {
    const auto found=item_lookup.find(index);
    if(found!=item_lookup.end() && found->second<items.size() && items[found->second].index==index)return &items[found->second];
    if(paths_indexed)return nullptr;
    // Synthetic/partial snapshots may be assembled without an index.
    for(const auto& item:items)if(item.index==index)return &item;
    return nullptr;
  }
  const Item* FindAddress(uintptr_t address) const {
    if(paths_indexed) {
      const auto found=address_lookup.find(address);
      return found==address_lookup.end()?nullptr:&items[found->second];
    }
    for(const auto& item:items)if(item.live_address==address)return &item;
    return nullptr;
  }
  std::string ItemPath(const Item& item) const {
    if(paths_indexed) {
      const auto found=item_paths.find(item.index);
      return found==item_paths.end()?std::string{}:found->second;
    }
    // Hierarchy capture can visit thousands of leaves at once. Collect the
    // validated chain first and allocate the final string only once.
    std::array<const Item*,32> chain;
    size_t count=0,length=0;
    for(const Item* node=&item;node && count<chain.size();) {
      for(size_t i=0;i<count;++i)if(chain[i]->index==node->index)return {};
      chain[count++]=node;
      length+=node->display_name.size();
      if(node->parents.empty()) {
        // Preserve the original treatment of empty trailing display names.
        size_t first=0;
        while(first<count && chain[first]->display_name.empty())++first;
        if(first==count)return {};
        std::string path;
        path.reserve(length+count-first-1);
        while(count>first) {
          path+=chain[--count]->display_name;
          if(count>first)path+='/';
        }
        return path;
      }
      if(node->parents.size()!=1)return {};
      node=FindItem(node->parents.front());
    }
    return {};
  }
  void IndexPaths() {
    paths_indexed=false;
    path_lookup.clear();sprite_lookup.clear();item_paths.clear();address_lookup.clear();
    path_lookup.reserve(items.size());item_paths.reserve(items.size());address_lookup.reserve(items.size());
    for(size_t i=0;i<items.size();++i) {
      auto path=ItemPath(items[i]);
      if(!path.empty()){path_lookup[path].push_back(i);item_paths.emplace(items[i].index,std::move(path));}
      address_lookup.emplace(items[i].live_address,i);
      const auto asset=items[i].evidence.find("UISpriteBase.sprite");
      if(asset!=items[i].evidence.end())sprite_lookup[asset->second.substr(asset->second.find_last_of('/')+1)].push_back(i);
    }
    paths_indexed=true;
  }
  std::vector<const Item*> FindPath(const std::string& path) const {
    std::vector<const Item*> result;
    if(paths_indexed) {
      const auto found=path_lookup.find(path);
      if(found!=path_lookup.end())for(auto position:found->second)result.push_back(&items[position]);
    } else for(const auto& item:items)if(ItemPath(item)==path)result.push_back(&item);
    return result;
  }
  std::vector<const Item*> FindSprite(const std::string& asset) const {
    std::vector<const Item*> result;
    if(paths_indexed) {
      const auto found=sprite_lookup.find(asset+"."+asset);
      if(found!=sprite_lookup.end())for(auto position:found->second)result.push_back(&items[position]);
    } else for(const auto& item:items)result.push_back(&item);
    return result;
  }
  std::vector<Setter> setters;
  struct TickCandidate {
    int32_t index = 0, serial = 0, property_offset = 0;
    uintptr_t vtable = 0;
    uintptr_t actor_address = 0, tick_address = 0, actor_vtable = 0, slot_address = 0;
    std::array<uint8_t, 48> raw{};
    std::array<uintptr_t, 8> entries{};
  };
  std::vector<TickCandidate> manager_ticks;
};

inline bool Pointer(uintptr_t value) {
  return value >= 0x10000 && value < 0x0000800000000000ull && value % 8 == 0;
}

inline std::string Utf8(const std::u16string& input) {
  std::string out;
  for (size_t i = 0; i < input.size(); ++i) {
    uint32_t ch = input[i];
    if (ch >= 0xD800 && ch <= 0xDBFF) {
      if (i + 1 >= input.size() || input[i + 1] < 0xDC00 || input[i + 1] > 0xDFFF) return {};
      ch = 0x10000 + ((ch - 0xD800) << 10) + (input[++i] - 0xDC00);
    } else if (ch >= 0xDC00 && ch <= 0xDFFF)
      return {};
    if (ch < 0x80)
      out += static_cast<char>(ch);
    else if (ch < 0x800) {
      out += static_cast<char>(0xC0 | (ch >> 6));
      out += static_cast<char>(0x80 | (ch & 63));
    } else if (ch < 0x10000) {
      out += static_cast<char>(0xE0 | (ch >> 12));
      out += static_cast<char>(0x80 | ((ch >> 6) & 63));
      out += static_cast<char>(0x80 | (ch & 63));
    } else {
      out += static_cast<char>(0xF0 | (ch >> 18));
      out += static_cast<char>(0x80 | ((ch >> 12) & 63));
      out += static_cast<char>(0x80 | ((ch >> 6) & 63));
      out += static_cast<char>(0x80 | (ch & 63));
    }
  }
  return out;
}

class Reader {
 public:
  explicit Reader(ReadMemory read) : read_(read) {}
  bool Read(uintptr_t address, void* output, size_t size) {
    if (!size) return true;
    if (address < 0x10000 || address >= 0x0000800000000000ull || size > 0x0000800000000000ull - address) return false;
    if (bytes_ + size > 128 * 1024 * 1024 || ++calls_ > 1500000 || Expired()) {
      limited = true;
      return false;
    }
    bytes_ += size;
    return read_(address, output, size);
  }
  template <typename T>
  bool Value(uintptr_t address, T* output) { return Read(address, output, sizeof(T)); }
  bool Expired() const { return std::chrono::steady_clock::now() - start_ > std::chrono::seconds(8); }
  bool limited = false;

 private:
  ReadMemory read_;
  size_t bytes_ = 0, calls_ = 0;
  std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

// The layout hypotheses below are validated against live names, object indices,
// class/package relationships and reflected property types. SDK RVAs are not used.
class Inspector {
 public:
  // Shared bound for enumeration and synchronous hierarchy admission.
  static constexpr size_t kMaxUiItems=Snapshot::kMaxUiItems;
  explicit Inspector(ReadMemory read) : memory(read) {}
  Reader memory;

  Snapshot Capture(const std::vector<Range>& image_data,uintptr_t array_hint=0,uintptr_t pool_hint=0,bool gameplay_only=false) {
    Snapshot out;
    const auto in_image=[&](uintptr_t address,size_t size) {
      return std::any_of(image_data.begin(),image_data.end(),[&](const auto& range){return address>=range.address && size<=range.size && address-range.address<=range.size-size;});
    };
    out.reused_roots=array_hint && pool_hint && in_image(array_hint,sizeof(ObjectArray)) && in_image(pool_hint,24) && CheckPair(array_hint,pool_hint);
    if(gameplay_only && !out.reused_roots) {
      out.status="REFUSED: gameplay recovery requires validated engine roots.";
      return out;
    }
    if (!out.reused_roots && !Discover(image_data)) {
      out.status = memory.limited ? "REFUSED: discovery budget exhausted." : "REFUSED: no unique validated object array/name pool pair.";
      out.status += discovery_note_;
      return out;
    }
    out.object_array = array_address_;
    out.name_pool = pool_address_;
    out.slots = array_.count;
    uintptr_t ui_class = 0;
    std::vector<int32_t> function_candidates;
    std::unordered_map<uintptr_t, std::vector<int32_t>> instances;
    // Enumeration only: batch slot reads to avoid one syscall per engine object.
    // Candidate rows still use fresh GetObject reads before publication/use.
    std::array<Slot,512> slot_batch;
    bool batch_valid=false;
    // First establish the unique class, not an instance named UIItem.
    for (int32_t i = 0; i < array_.count && !memory.limited; ++i) {
      Object object{};
      Slot slot{};
      if(i%slot_batch.size()==0) {
        const size_t count=std::min(slot_batch.size(),static_cast<size_t>(array_.count-i));
        batch_valid=memory.Read(chunks_[i/65536]+static_cast<uintptr_t>(i%65536)*sizeof(Slot),slot_batch.data(),count*sizeof(Slot));
      }
      bool valid=false;
      if(batch_valid) {
        slot=slot_batch[i%slot_batch.size()];
        valid=!(slot.flags&((1u<<28)|(1u<<29))) && ReadObject(slot.object,&object) && object.index==i;
      } else valid=GetObject(i,&slot,&object);
      if (!valid) {
        ++out.skipped;
        continue;
      }
      instances[object.type].push_back(i);
      if(gameplay_only)continue;
      if (ClassName(object.type) == "Function" || ClassName(object.type)=="JSGeneratedFunction") {
        const auto name = NameString(object.name);
        if (name == "SetAlpha" || name == "SetUIActive" || name == "GetPositionInScreenWithPivot"
            || name == "GetConsoleVariableFloatValue" || name == "GetConsoleVariableIntValue"
            || name == "SetDitherEffect" || name == "K2_Notify" || name == "K2_NotifyBegin" || name == "K2_NotifyEnd"
            || name == "ReloadCameraConfig" || name == "GetCharacterInBattle" || name == "SetCharacterInBattle") function_candidates.push_back(i);
      }
      if (ClassName(object.type) == "Class" && NameString(object.name) == "UIItem" && ObjectName(object.outer) == "/Script/LGUI") {
        if (ui_class) {
          out.status = "REFUSED: multiple LGUI.UIItem classes.";
          return out;
        }
        ui_class = slot.object;
      }
    }
    if(gameplay_only) {
      // Delayed local-player/world creation must not rebuild UI hierarchies,
      // hook bindings, camera assets or console metadata after bootstrap.
      CaptureLocalPlayers(instances,&out.local_players);
      CaptureRenderCombat(instances,&out);
      if(out.local_players.size()==1 && !out.local_players.front().chain.objects.empty()) {
        Property pawn;const auto& controller=out.local_players.front().chain.objects.front();
        if(NativeProperty(controller.object.type,"PlayerController","/Script/Engine","AcknowledgedPawn","ObjectProperty",8,&pawn))
          out.camera_config.pawn_field=controller.address+pawn.offset;
      }
      out.complete=!memory.limited && out.local_players.size()==1 && out.render_combat.candidates==1;
      out.status=out.render_combat.status;
      return out;
    }
    if (!ui_class || !Properties(ui_class, &out.properties)) {
      out.status = memory.limited ? "REFUSED: class discovery budget exhausted." : "REFUSED: LGUI.UIItem reflection layout/type validation failed.";
      return out;
    }
    const auto& props = out.properties;
    // Read the manager's reflected Actor tick struct; never assume a virtual
    // slot is ExecuteTick. The first-pointer/vtable layout remains a hypothesis.
    for (const auto& [type, indices] : instances) {
      Object manager_class{};
      if (ClassName(type) != "LGUIManagerActor" || !ReadObject(type, &manager_class) || ObjectName(manager_class.outer) != "/Script/LGUI") continue;
      uintptr_t actor = type;
      std::set<uintptr_t> visited;
      for (int depth = 0; actor && depth < 32 && visited.insert(actor).second; ++depth) {
        if (ClassName(actor) == "Actor") break;
        if (!memory.Value(actor + 0x48, &actor)) actor = 0;
      }
      Object actor_class{};
      std::map<std::string, Property> fields;
      if (!actor || ClassName(actor) != "Actor" || !ReadObject(actor, &actor_class) || ObjectName(actor_class.outer) != "/Script/Engine"
          || !Fields(actor, &fields) || !fields.contains("PrimaryActorTick")) continue;
      const auto& property = fields.at("PrimaryActorTick");
      uintptr_t structure = 0;
      Object structure_object{};
      if (property.type != "StructProperty" || property.size != 48 || property.offset < 0x30
          || !memory.Value(property.address + 0x80, &structure) || !ReadObject(structure, &structure_object)
          || NameString(structure_object.name) != "ActorTickFunction" || ObjectName(structure_object.outer) != "/Script/Engine") continue;
      for (auto index : indices) {
        if (out.manager_ticks.size() >= 2) break;
        Object object{}, after{};
        Slot slot{}, after_slot{};
        Snapshot::TickCandidate candidate;
        std::array<uint8_t, 48> raw_after{};
        if (!GetObject(index, &slot, &object) || object.type != type || (object.flags & (0x10 | 0x20)) || HasDefaultOuter(object.outer)) continue;
        candidate.index = index; candidate.serial = slot.serial; candidate.property_offset = property.offset;
        candidate.actor_address = slot.object;
        candidate.slot_address = chunks_[index / 65536] + (index % 65536) * sizeof(Slot);
        candidate.tick_address = slot.object + property.offset;
        candidate.actor_vtable = object.vtable;
        if (!memory.Read(slot.object + property.offset, candidate.raw.data(), candidate.raw.size())) continue;
        std::memcpy(&candidate.vtable, candidate.raw.data(), sizeof(uintptr_t));
        uintptr_t tick_owner = 0;
        std::memcpy(&tick_owner, candidate.raw.data() + 0x28, sizeof(tick_owner));
        if (tick_owner != slot.object) continue;
        if (!Pointer(candidate.vtable) || !memory.Read(candidate.vtable, candidate.entries.data(), sizeof(candidate.entries))
            || !memory.Read(slot.object + property.offset, raw_after.data(), raw_after.size()) || candidate.raw != raw_after
            || !GetObject(index, &after_slot, &after) || slot.object != after_slot.object || slot.serial != after_slot.serial
            || std::memcmp(&object, &after, sizeof(object))) continue;
        out.manager_ticks.push_back(candidate);
      }
    }
    CaptureLocalPlayers(instances,&out.local_players);
    CaptureRenderCombat(instances,&out);
    CaptureCameraConfig(instances,&out.camera_config);
    if(out.camera_config.asset.address && out.local_players.size()==1 && !out.local_players.front().chain.objects.empty()) {
      Property pawn;const auto& controller=out.local_players.front().chain.objects.front();
      if(NativeProperty(controller.object.type,"PlayerController","/Script/Engine","AcknowledgedPawn","ObjectProperty",8,&pawn))
        out.camera_config.pawn_field=controller.address+pawn.offset;
    }
    for (auto index : function_candidates) {
      Object function{}, after{};
      Slot slot{}, after_slot{};
      if (!GetObject(index, &slot, &function)) continue;
      const auto function_name = NameString(function.name);
      Object owner{};
      const bool camera_reload=function_name=="ReloadCameraConfig" && ReadObject(function.outer,&owner)
          && ClassName(owner.type)=="TypeScriptGeneratedClass" && NameString(owner.name)=="CameraBlueprintFunctionLibrary_C"
          && ObjectName(owner.outer)=="/Game/Aki/TypeScript/Game/Camera/CameraBlueprintFunctionLibrary";
      const bool combat_candidate=(function_name=="GetCharacterInBattle" || function_name=="SetCharacterInBattle")
          && ReadObject(function.outer,&owner) && NameString(owner.name)=="KuroRenderingRuntimeBPPluginBPLibrary"
          && ObjectName(owner.outer)=="/Script/KuroRenderingRuntimeBPPlugin";
      const bool console_candidate=(function_name=="GetConsoleVariableFloatValue" || function_name=="GetConsoleVariableIntValue")
          && ReadObject(function.outer,&owner) && NameString(owner.name)=="KismetSystemLibrary"
          && ObjectName(owner.outer)=="/Script/Engine";
      const bool character_fade_candidate=function_name=="SetDitherEffect"
          && ReadObject(function.outer,&owner) && ClassName(owner.type)=="TypeScriptGeneratedClass"
          && ((NameString(owner.name)=="CharRenderingComponent_C"
                  && ObjectName(owner.outer)=="/Game/Aki/TypeScript/Game/Render/Character/Manager/CharRenderingComponent")
              || (NameString(owner.name)=="TsBaseCharacter_C"
                  && ObjectName(owner.outer)=="/Game/Aki/TypeScript/Game/Character/TsBaseCharacter"));
      const bool skill_camera_candidate=ReadObject(function.outer,&owner) && ClassName(owner.type)=="TypeScriptGeneratedClass"
          && ((function_name=="K2_Notify" && NameString(owner.name)=="TsAnimNotifyCameraModify_C"
                  && ObjectName(owner.outer)=="/Game/Aki/TypeScript/Game/AnimNotify/TsAnimNotifyCameraModify")
              || ((function_name=="K2_NotifyBegin" || function_name=="K2_NotifyEnd")
                  && NameString(owner.name)=="TsAnimNotifyStateCameraModify_C"
                  && ObjectName(owner.outer)=="/Game/Aki/TypeScript/Game/AnimNotifyState/TsAnimNotifyStateCameraModify"));
      if (function.outer != ui_class && !camera_reload && !skill_camera_candidate && !character_fade_candidate && !combat_candidate && !console_candidate) continue;
      if(!ReadObject(function.outer,&owner) || (ClassName(owner.type)!="Class" && !camera_reload && !skill_camera_candidate && !character_fade_candidate))continue;
      Setter setter;
      setter.name = function_name;
      setter.owner_name=NameString(owner.name);setter.package_name=ObjectName(owner.outer);
      setter.address=slot.object;setter.slot_address=chunks_[index/65536]+static_cast<uintptr_t>(index%65536)*sizeof(Slot);
      setter.index = index;
      setter.serial = slot.serial;
      if (!Fields(slot.object, &setter.parameters)
          || !memory.Value(slot.object + 0xB8, &setter.flags)
          || !memory.Value(slot.object + 0xE0, &setter.native_thunk)
          || !GetObject(index, &after_slot, &after) || after_slot.object != slot.object || after_slot.serial != slot.serial
          || std::memcmp(&function, &after, sizeof(function))) {
        setter.parameters.clear();
        setter.flags = 0;
        setter.native_thunk = 0;
      }
      if(skill_camera_candidate) {
        SkillCameraBinding binding;
        std::map<std::string,Property> fields,config_fields;
        uintptr_t config_type=0;Object config_object{};
        bool valid=Fields(function.outer,&fields) && NativeIdentity(function.outer,&binding.owner);
        const auto config=fields.find("相机修改配置");
        valid=valid && config!=fields.end() && config->second.type=="StructProperty"
            && memory.Value(config->second.address+0x80,&config_type) && ReadObject(config_type,&config_object)
            && NameString(config_object.name)=="SCameraModifier_Settings"
            && ObjectName(config_object.outer)=="/Game/Aki/Character/BaseCharacter/Camera/SCameraModifier_Settings"
            && Fields(config_type,&config_fields);
        const std::array<std::string,5> names={"IsModifiedArmLength_","IsModifiedCameraFov_","ResetFinalArmLength_",
            "IsResetFinalArmLengthToSpecificValue_","IsResetFinalArmLengthToDynamicValue_"};
        for(size_t flag=0;valid && flag<names.size();++flag) {
          unsigned matches=0;
          for(const auto& [name,property]:config_fields)if(name.starts_with(names[flag])) {
            std::array<uint8_t,4> boolean{};
            valid=valid && property.type=="BoolProperty" && property.size==1
                && memory.Read(property.address+0x80,boolean.data(),boolean.size())
                && boolean==std::array<uint8_t,4>{1,0,1,255};
            binding.zoom_flags[flag]=property.offset;++matches;
          }
          valid=valid && matches==1;
        }
        unsigned additive_matches=0,curve_matches=0;
        for(const auto& [name,property]:config_fields) {
          if(name.starts_with("ArmLengthAdditional_")) {
            valid=valid && property.type=="FloatProperty" && property.size==4;
            binding.additive_distance=property.offset;++additive_matches;
          }
          if(name.starts_with("ModifySettingsAdditional_")) {
            uintptr_t additional_type=0;Object additional_object{};std::map<std::string,Property> additional;
            valid=valid && property.type=="StructProperty"
                && memory.Value(property.address+0x80,&additional_type) && ReadObject(additional_type,&additional_object)
                && NameString(additional_object.name)=="SCameraModifier_SettingsAdditional"
                && ObjectName(additional_object.outer)=="/Game/Aki/Character/BaseCharacter/Camera/SCameraModifier_SettingsAdditional"
                && Fields(additional_type,&additional);
            for(const auto& [label,field]:additional) {
              const bool arm=label.starts_with("IsUseArmLengthFloatCurve_");
              if(!arm && !label.starts_with("IsUseFovFloatCurve_"))continue;
              std::array<uint8_t,4> boolean{};
              valid=valid && field.type=="BoolProperty" && field.size==1 && field.offset<property.size
                  && memory.Read(field.address+0x80,boolean.data(),boolean.size())
                  && boolean==std::array<uint8_t,4>{1,0,1,255};
              binding.zoom_flags[arm?5:6]=property.offset+field.offset;++curve_matches;
            }
          }
        }
        valid=valid && additive_matches==1 && curve_matches==2;
        Property pawn;
        valid=valid && !out.local_players.empty() && !out.local_players.front().chain.objects.empty()
            && NativeProperty(out.local_players.front().chain.objects.front().object.type,"PlayerController","/Script/Engine",
                "AcknowledgedPawn","ObjectProperty",8,&pawn);
        if(valid) {
          binding.method=setter;binding.config_offset=config->second.offset;binding.config_size=config->second.size;
          binding.pawn_offset=pawn.offset;out.skill_cameras[function_name=="K2_Notify"?0:function_name=="K2_NotifyBegin"?1:2]=std::move(binding);
        }
      }
      out.setters.push_back(std::move(setter));
    }
    std::vector<int32_t> candidates;
    std::set<uintptr_t> derived;
    for (const auto& [type, indices] : instances)
      if (IsSubclass(type, ui_class)) {
        derived.insert(type);
        candidates.insert(candidates.end(), indices.begin(), indices.end());
      }
    std::sort(candidates.begin(), candidates.end());
    for (int32_t i : candidates) {
      if (memory.limited) break;
      Object object{};
      Slot slot{};
      if (!GetObject(i, &slot, &object)) {
        ++out.skipped;
        continue;
      }
      if (!derived.contains(object.type)) {
        ++out.skipped;
        continue;
      }
      if (object.flags & (0x10 | 0x20) || HasDefaultOuter(object.outer)) {
        ++out.defaults;
        continue;
      }
      if (out.items.size() >= kMaxUiItems) {
        memory.limited = true;
        break;
      }
      Item item;
      if(!ReadItem(i,slot,object,ui_class,props,&item)){++out.skipped;continue;}
      out.items.push_back(std::move(item));
    }
    std::unordered_map<int32_t, size_t> indices;
    for (size_t i = 0; i < out.items.size(); ++i) indices[out.items[i].index] = i;
    for (auto& item : out.items) {
      for (auto child : item.children) {
        if (indices.contains(child)) out.items[indices.at(child)].parents.push_back(item.index);
      }
    }
    ObjectArray current{};
    std::vector<uintptr_t> current_chunks(chunks_.size());
    out.complete = !memory.limited && memory.Value(array_address_, &current)
        && current.count>=array_.count && current.count<=current.capacity && current.count<=1000000
        && current.num_chunks>=array_.num_chunks && current.num_chunks<=128 && current.max_chunks>=current.num_chunks && current.max_chunks<=128
        && current.capacity<=current.max_chunks*65536
        && current.count<=current.num_chunks*65536 && Pointer(current.chunks)
        && memory.Read(current.chunks,current_chunks.data(),current_chunks.size()*sizeof(uintptr_t)) && current_chunks==chunks_;
    // Appending unrelated engine objects does not invalidate the captured prefix.
    // Every candidate row was checked twice and every call revalidates its identity.
    // Shrinkage/replacement of captured chunk storage still refuses publication.
    out.status = out.complete ? "Captured validated object prefix; later appended objects excluded."
        : memory.limited ? "PARTIAL: discovery read/time budget exhausted"
        : "PARTIAL: captured object storage changed or became unreadable";
    out.item_lookup=std::move(indices);
    if(out.complete)out.IndexPaths(); // Indexing CPU time cannot expire completed memory enumeration.
    return out;
  }

  // Rebuild only a supplied live hierarchy. No UObject enumeration, image scan,
  // manager discovery or combat discovery. Intended for a verified canvas boundary;
  // the caller owns thread admission and preserves independently validated metadata.
  Snapshot CaptureHierarchy(uintptr_t array,uintptr_t pool,uintptr_t root,
                            const Snapshot* cached=nullptr,const std::set<int32_t>* refresh=nullptr) {
    Snapshot out;
    // These roots were paired during bootstrap. Revalidate their containers here,
    // then corroborate the supplied live root against LGUI metadata below. Sampling
    // unrelated UObject slots again can reject a valid hierarchy during GC and
    // repeatedly restart global validation at every canvas boundary.
    if(!CheckArray(array) || !CheckPool(pool)) {out.status="REFUSED: invalid metadata roots";return out;}
    NativeObject identity;
    if(!NativeIdentity(root,&identity)){out.status="REFUSED: invalid hierarchy root";return out;}
    uintptr_t ui_class=identity.object.type;std::set<uintptr_t> types;bool found_ui_class=false;
    for(unsigned depth=0;ui_class && depth<32;++depth) {
      if(!types.insert(ui_class).second){ui_class=0;break;}
      Object type{};
      if(!ReadObject(ui_class,&type)){ui_class=0;break;}
      if(NameString(type.name)=="UIItem" && ObjectName(type.outer)=="/Script/LGUI"){found_ui_class=true;break;}
      if(!memory.Value(ui_class+0x48,&ui_class)){ui_class=0;break;}
    }
    if(!found_ui_class || !Properties(ui_class,&out.properties)) {
      out.hierarchy_type_rejected=true;
      out.status="REFUSED: hierarchy UIItem metadata unavailable";return out;
    }
    // The game-thread caller checked every watched construction site before this
    // traversal. Re-read changed branches and their ancestors; retain unrelated
    // cached branches. Every actual hide still validates identity and attachment.
    // No cache is accepted across metadata/root replacement.
    std::set<int32_t> revisit;
    if(cached && refresh && cached->object_array==array && cached->name_pool==pool) {
      for(const auto& [name,property]:out.properties) {
        const auto old=cached->properties.find(name);
        if(old==cached->properties.end() || old->second.address!=property.address || old->second.offset!=property.offset
            || old->second.type!=property.type || old->second.size!=property.size || old->second.mask!=property.mask) {cached=nullptr;break;}
      }
      if(cached)for(auto index:*refresh) {
        const Item* item=cached->FindItem(index);
        for(unsigned depth=0;item && depth<32;++depth) {
          revisit.insert(item->index);
          if(item->parents.empty())break;
          if(item->parents.size()!=1){cached=nullptr;break;}
          item=cached->FindItem(item->parents.front());
        }
        if(!cached)break;
      }
    } else cached=nullptr;
    // The caller supplies the dirty construction frontier, on the game thread.
    // Retain unchanged branches without walking their live objects again. This
    // is a topology cache, not permission to write: consumers still validate
    // identities, semantic ownership and each live parent/child edge at use.
    // Children reached through a freshly read edge get a lifetime check even
    // when their object index already exists in the cache.
    revisit.insert(identity.object.index);
    std::set<int32_t> fresh;
    std::set<int32_t> check_edge,story_items;
    std::vector<int32_t> pending{identity.object.index};std::set<int32_t> visited;
    for(size_t cursor=0;cursor<pending.size();++cursor) {
      if(pending.size()>kMaxUiItems || !visited.insert(pending[cursor]).second) {
        out.status="REFUSED: oversized, cyclic or multiply-owned hierarchy";return out;
      }
      Slot slot{};Object object{};Item item;
      if(cached && !revisit.contains(pending[cursor]))if(const auto* previous=cached->FindItem(pending[cursor])) {
        if(!check_edge.contains(previous->index) || (GetObject(previous->index,&slot,&object)
            && slot.object==previous->live_address && slot.serial==previous->serial && object.vtable==previous->instance_vtable)) {
          item=*previous;item.parents.clear();
          if(item.display_name=="PC_UiView_Plot" || story_items.contains(item.index))story_items.insert(item.children.begin(),item.children.end());
          pending.insert(pending.end(),item.children.begin(),item.children.end());
          out.item_lookup[item.index]=out.items.size();out.items.push_back(std::move(item));
          continue;
        }
      }
      if(!GetObject(pending[cursor],&slot,&object) || !IsSubclass(object.type,ui_class)
          || (object.flags&(0x10|0x20)) || HasDefaultOuter(object.outer)
          || !ReadItem(pending[cursor],slot,object,ui_class,out.properties,&item,!story_items.contains(pending[cursor])) || item.unavailable_children) {
        out.status="REFUSED: hierarchy changed or contains invalid children";return out;
      }
      pending.insert(pending.end(),item.children.begin(),item.children.end());
      check_edge.insert(item.children.begin(),item.children.end());
      if(item.display_name=="PC_UiView_Plot" || story_items.contains(item.index))story_items.insert(item.children.begin(),item.children.end());
      fresh.insert(item.index);
      out.item_lookup[item.index]=out.items.size();out.items.push_back(std::move(item));
    }
    // Recheck all container descriptors and identities, not only the first root.
    for(auto& item:out.items) {
      Slot slot{};Object object{};Array children{};
      if(fresh.contains(item.index) && (!GetObject(item.index,&slot,&object) || slot.object!=item.live_address || slot.serial!=item.serial
          || !memory.Value(item.live_address+out.properties.at("UIChildren").offset,&children)
          || std::memcmp(&children,&item.children_descriptor,sizeof(children)))) {
        out.status="REFUSED: hierarchy changed before publication";return out;
      }
      for(auto child:item.children)out.items[out.item_lookup.at(child)].parents.push_back(item.index);
    }
    NativeObject after;
    if(!NativeIdentity(root,&after) || after.slot.serial!=identity.slot.serial
        || std::memcmp(&after.object,&identity.object,sizeof(Object)))return out;
    out.object_array=array;out.name_pool=pool;out.slots=visited.size();
    out.complete=true;out.IndexPaths();out.status="Captured validated root hierarchy without global enumeration";
    return out;
  }

  // Read-only metadata used to validate runtime lifecycle bindings.
  bool DescribeNative(uintptr_t address,const char* owner,const char* package,
                      NativeObject* identity,std::map<std::string,Property>* fields) {
    NativeObject after{};Object type{};
    return NativeIdentity(address,identity) && ReadObject(identity->object.type,&type)
        && NameString(type.name)==owner && ObjectName(type.outer)==package
        && Fields(identity->object.type,fields) && NativeIdentity(address,&after)
        && after.slot.serial==identity->slot.serial && !std::memcmp(&after.object,&identity->object,sizeof(Object));
  }

  static bool ValidArray(const Array& value, int32_t limit) {
    return value.count >= 0 && value.capacity >= value.count && value.capacity <= limit
           && (value.count == 0 || Pointer(value.data));
  }

  // An on-demand material discovery, never part of recurring HUD enumeration.
  OutlineMetadata OutlineMaterials(uintptr_t array,uintptr_t pool) {
    OutlineMetadata out;
    if(!CheckPair(array,pool))return out;
    constexpr std::string_view parameter="OutlineClipWidth";
    for(uint32_t block=0;block<=pool_block_ && !out.parameter.comparison;++block) {
      uintptr_t data=0;
      const size_t size=block==pool_block_?pool_cursor_:65536*stride_;
      std::vector<uint8_t> bytes(size);
      if(!memory.Value(pool+16+block*8,&data) || !memory.Read(data,bytes.data(),size))return {};
      for(size_t offset=0;offset+string_offset_+parameter.size()<=size;offset+=stride_) {
        uint16_t header=0;std::memcpy(&header,bytes.data()+offset+header_offset_,2);
        if((header&1) || (header>>length_shift_)!=parameter.size()
            || std::memcmp(bytes.data()+offset+string_offset_,parameter.data(),parameter.size()))continue;
        const uint32_t id=(block<<16)|static_cast<uint32_t>(offset/stride_);
        uint32_t comparison=id;
        if(string_offset_==6)std::memcpy(&comparison,bytes.data()+offset,4);
        auto comparison_text=Entry(comparison);
        for(auto& ch:comparison_text)if(ch>='A' && ch<='Z')ch+='a'-'A';
        if(Entry(id)!=parameter || comparison_text!="outlineclipwidth")return {};
        out.parameter={comparison,id,0};break;
      }
    }
    if(!out.parameter.comparison)return {};
    std::map<uintptr_t,std::pair<uint32_t,uint32_t>> material_types;
    std::map<uintptr_t,bool> outline_parents;
    std::array<Slot,512> batch{};
    for(int32_t index=0;index<array_.count && !memory.limited;++index) {
      if(index%batch.size()==0 && !memory.Read(chunks_[index/65536]+static_cast<uintptr_t>(index%65536)*sizeof(Slot),
          batch.data(),std::min(batch.size(),static_cast<size_t>(array_.count-index))*sizeof(Slot)))return {};
      const auto& slot=batch[index%batch.size()];Object object{};
      if((slot.flags&((1u<<28)|(1u<<29))) || !ReadObject(slot.object,&object) || object.index!=index)continue;
      const auto type=ClassName(object.type);
      if(type=="Function" && NameString(object.name)=="SetScalarParameterValue") {
        Object owner{};
        if(!ReadObject(object.outer,&owner) || NameString(owner.name)!="MaterialInstanceDynamic"
            || ObjectName(owner.outer)!="/Script/Engine")continue;
        if(out.scalar_setter.address)return {};
        auto& method=out.scalar_setter;method.address=slot.object;method.index=index;method.serial=slot.serial;
        method.slot_address=chunks_[index/65536]+static_cast<uintptr_t>(index%65536)*sizeof(Slot);
        if(!Fields(slot.object,&method.parameters) || !memory.Value(slot.object+0xb8,&method.flags)
            || !memory.Value(slot.object+0xe0,&method.native_thunk))return {};
      }
      if((type!="MaterialInstanceConstant" && type!="MaterialInstanceDynamic") || (object.flags&0x30))continue;
      if(!material_types.contains(object.type)) {
        Property scalar,parent;
        if(!NativeProperty(object.type,"MaterialInstance","/Script/Engine","ScalarParameterValues","ArrayProperty",16,&scalar)
            || !NativeProperty(object.type,"MaterialInstance","/Script/Engine","Parent","ObjectProperty",8,&parent))return {};
        if(out.scalar_offset && out.scalar_offset!=scalar.offset)return {};
        out.scalar_offset=scalar.offset;material_types.emplace(object.type,std::pair{scalar.offset,parent.offset});
      }
      uintptr_t parent=slot.object;bool outline=false;
      for(unsigned depth=0;parent && depth<24;++depth) {
        if(outline_parents.contains(parent)){outline=outline_parents.at(parent);break;}
        Object ancestor{};
        if(!ReadObject(parent,&ancestor))break;
        const auto kind=ClassName(ancestor.type);
        if(kind=="Material") {
          outline=NameString(ancestor.name).find("Outline")!=std::string::npos;
          outline_parents.emplace(parent,outline);break;
        }
        if(kind!="MaterialInstanceConstant" && kind!="MaterialInstanceDynamic")break;
        if(!memory.Value(parent+material_types.at(object.type).second,&parent))break;
      }
      if(!outline)continue;
      NativeObject identity;
      if(NativeIdentity(slot.object,&identity))out.instances.push_back(identity);
      if(out.instances.size()>8192)return {};
    }
    out.complete=!memory.limited && out.scalar_setter.address && out.scalar_offset && !out.instances.empty();
    return out;
  }

 private:
  bool ReadItem(int32_t i,const Slot& slot,const Object& object,uintptr_t ui_class,
                const std::map<std::string,Property>& props,Item* item,bool asset_evidence=true) {
      item->live_address = slot.object;
      item->slot_address = chunks_[i / 65536] + (i % 65536) * sizeof(Slot);
      item->index = i;
      item->serial = slot.serial;
      item->object_name = NameString(object.name);
      item->class_name = ClassName(object.type);
      item->outer_name = ObjectName(object.outer);
      Array children{}, display{};
      uint8_t active = 0;
      // These fields belong to the same reflected UIItem allocation. Copy the
      // bounded span once instead of making six process-memory calls per row.
      // Descriptor/lifetime checks below still re-read live memory afterward.
      struct FieldRead { int32_t offset; size_t size; void* output; };
      const FieldRead fields[]={
          {props.at("UIChildren").offset,sizeof(children),&children},
          {props.at("displayName").offset,sizeof(display),&display},
          {props.at("Alpha").offset,sizeof(item->alpha),&item->alpha},
          {props.at("Width").offset,sizeof(item->width),&item->width},
          {props.at("Height").offset,sizeof(item->height),&item->height},
          {props.at("bIsUIActive").offset+props.at("bIsUIActive").byte_offset,sizeof(active),&active}};
      size_t first=0x10000,last=0;
      for(const auto& field:fields) {
        if(field.offset<0x30 || field.offset>0x10000 || field.size>0x10000-field.offset)return false;
        first=std::min(first,static_cast<size_t>(field.offset));
        last=std::max(last,field.offset+field.size);
      }
      item_bytes_.resize(last-first);
      if(!memory.Read(slot.object+first,item_bytes_.data(),item_bytes_.size()))return false;
      for(const auto& field:fields)std::memcpy(field.output,item_bytes_.data()+field.offset-first,field.size);
      if(!ValidArray(children,4096) || !ReadString(display,&item->display_name)
          || !std::isfinite(item->alpha) || !std::isfinite(item->width) || !std::isfinite(item->height)
          || std::abs(item->alpha)>1000 || std::abs(item->width)>1000000 || std::abs(item->height)>1000000)return false;
      item->active = (active & props.at("bIsUIActive").mask) != 0;
      item->instance_vtable = object.vtable;
      // Story controls bind by declared paths/managed ownership, never texture
      // names or text contents. Avoid recursively reading those assets at show.
      if(asset_evidence)Evidence(slot.object, object.type, &item->evidence);
      std::vector<uintptr_t> pointers(children.count);
      if (!memory.Read(children.data, pointers.data(), pointers.size() * sizeof(uintptr_t))) {
        return false;
      }
      for (auto child : pointers) {
        Object child_object{};
        Slot child_slot{};
        if (ReadObject(child, &child_object) && GetObject(child_object.index, &child_slot, &child_object)
            && child_slot.object == child && IsSubclass(child_object.type, ui_class))
          item->children.push_back(child_object.index);
        else
          ++item->unavailable_children;
      }
      // Detect destruction/reuse and changed container headers across this row.
      // This is a best-effort snapshot, not synchronization with garbage collection.
      Array children_after{}, display_after{};
      Object after{};
      Slot after_slot{};
      if (!GetObject(i, &after_slot, &after) || after_slot.object != slot.object || after_slot.serial != slot.serial
          || std::memcmp(&object, &after, sizeof(object)) != 0
          || !memory.Value(slot.object + props.at("UIChildren").offset, &children_after)
          || !memory.Value(slot.object + props.at("displayName").offset, &display_after)
          || std::memcmp(&children, &children_after, sizeof(children)) || std::memcmp(&display, &display_after, sizeof(display))) {
        return false;
      }
      item->children_descriptor=children_after;
      item->display_descriptor=display_after;
    return true;
  }

  ObjectArray array_{};
  uintptr_t array_address_ = 0, pool_address_ = 0;
  std::vector<uintptr_t> chunks_;
  std::unordered_map<uint32_t, std::string> names_;
  std::unordered_map<uintptr_t, std::string> class_names_;
  uint32_t pool_block_ = 0, pool_cursor_ = 0;
  uint32_t string_offset_ = 0, header_offset_ = 0, stride_ = 0, length_shift_ = 0;
  std::string discovery_note_;
  std::vector<uint8_t> item_bytes_;
  std::map<std::pair<uintptr_t,uintptr_t>,bool> subclass_cache_;
  std::map<uintptr_t,std::vector<std::pair<std::string,Property>>> evidence_reads_;
  std::map<uintptr_t, std::map<std::string, Property>> evidence_fields_;

  // Resolve fields through the runtime declaring class, never SDK offsets.
  bool NativeProperty(uintptr_t type,const char* owner,const char* package,const char* name,const char* kind,int size,Property* result) {
    std::set<uintptr_t> seen;
    for(unsigned depth=0;type && depth<32 && seen.insert(type).second;++depth) {
      Object object{};
      if(!ReadObject(type,&object))return false;
      if(ClassName(type)==owner && ObjectName(object.outer)==package) {
        if(!evidence_fields_.contains(type)) {
          std::map<std::string,Property> fields;
          if(!Fields(type,&fields))return false;
          evidence_fields_[type]=std::move(fields);
        }
        const auto& fields=evidence_fields_.at(type);
        const auto found=fields.find(name);
        if(found==fields.end())return false;
        if(found->second.type!=kind || found->second.size!=size || found->second.offset<0x30) {
          return false;
        }
        *result=found->second;return true;
      }
      if(!memory.Value(type+0x48,&type))return false;
    }
    return false;
  }
  bool NativeIdentity(uintptr_t address,NativeObject* result) {
    Object confirmed{};
    if(!ReadObject(address,&result->object) || !GetObject(result->object.index,&result->slot,&confirmed)
        || result->slot.object!=address || std::memcmp(&confirmed,&result->object,sizeof(Object))
        || (confirmed.flags&(0x10|0x20|0x8000|0x10000)) || HasDefaultOuter(confirmed.outer))return false;
    result->address=address;
    result->slot_address=chunks_[confirmed.index/65536]+(confirmed.index%65536)*sizeof(Slot);
    return true;
  }
  bool NativeFollow(const NativeObject& source,const char* owner,const char* package,const char* name,CombatSignal* signal,NativeObject* result) {
    Property property;uintptr_t value=0,after=0;
    if(!NativeProperty(source.object.type,owner,package,name,"ObjectProperty",8,&property)
        || !memory.Value(source.address+property.offset,&value) || !NativeIdentity(value,result)
        || !memory.Value(source.address+property.offset,&after) || after!=value)return false;
    signal->objects.push_back(*result);signal->links.push_back({source.address+property.offset,value});return true;
  }
  bool ExactNativeClass(const NativeObject& object,const char* name,const char* package) {
    Object type{};
    return ReadObject(object.object.type,&type) && ClassName(object.object.type)==name && ObjectName(type.outer)==package;
  }
  #include "../camera/config_capture.inl"
  void CaptureRenderCombat(const std::unordered_map<uintptr_t,std::vector<int32_t>>& instances,Snapshot* out) {
    auto& binding=out->render_combat;
    if(out->local_players.size()!=1){binding.status="Local player unavailable or ambiguous";return;}
    const auto& local=out->local_players.front();
    // Resolve the gameplay world from the validated local pawn, as before.
    // A controller can have a different Outer; it is not proof of a Level.
    // Retain stable local-player/world ownership, not the transient pawn link,
    // so normal character changes do not request engine rediscovery.
    if(local.chain.objects.size()<2 || local.chain.links.empty())return;
    CombatSignal chain;NativeObject level,world;
    chain.objects.assign(local.chain.objects.begin(),local.chain.objects.begin()+2);
    chain.links.push_back(local.chain.links.front()); // Controller.Player -> LocalPlayer
    if(!NativeIdentity(local.pawn.object.outer,&level) || !ExactNativeClass(level,"Level","/Script/Engine")) {
      binding.status="Local pawn level unavailable";return;
    }
    chain.objects.push_back(level);
    if(!NativeFollow(level,"Level","/Script/Engine","OwningWorld",&chain,&world)
        || !ExactNativeClass(world,"World","/Script/Engine")) {
      binding.status="Local level world unavailable";return;
    }
    binding.world=world.address;
    for(const auto& [type,indices]:instances) {
      Object cls{};
      if(ClassName(type)!="KuroGISystem" || !ReadObject(type,&cls)
          || ObjectName(cls.outer)!="/Script/KuroRenderingRuntimeBPPlugin")continue;
      if(indices.size()>32){binding.signal={};binding.status="Subsystem candidate limit";return;}
      for(auto index:indices) {
        Slot slot{};Object object{};NativeObject subsystem;
        if(!GetObject(index,&slot,&object) || !NativeIdentity(slot.object,&subsystem)
            || subsystem.object.outer!=world.address || !ExactNativeClass(subsystem,"KuroGISystem","/Script/KuroRenderingRuntimeBPPlugin"))continue;
        ++binding.candidates;
        auto signal=chain;signal.objects.push_back(subsystem);
        signal.mask=0xFF; // Native resolver supplies the verified getter/setter field offset.
        binding.signal=std::move(signal);binding.subsystem=subsystem.address;
      }
    }
    if(binding.candidates!=1){binding.signal={};binding.subsystem=0;binding.status="World subsystem missing or ambiguous";return;}
    binding.status="World-owned subsystem candidate; code and live identity checks required";
  }
  void CaptureLocalPlayers(const std::unordered_map<uintptr_t,std::vector<int32_t>>& instances,std::vector<LocalPlayerBinding>* local_players) {
    for(const auto& [type,indices]:instances) {
      Property player_property;
      if(!NativeProperty(type,"PlayerController","/Script/Engine","Player","ObjectProperty",8,&player_property))continue;

      if(indices.size()>16)continue;
      for(auto index:indices) {
        Slot slot{};Object object{};NativeObject controller,player,pawn;
        CombatSignal signal;
        if(!GetObject(index,&slot,&object) || !NativeIdentity(slot.object,&controller))continue;

        signal.objects.push_back(controller);
        if(!NativeFollow(controller,"PlayerController","/Script/Engine","Player",&signal,&player))continue;

        // Accept engine LocalPlayer subclasses but never a remote NetConnection.
        uintptr_t player_type=player.object.type;bool local=false;std::set<uintptr_t> seen;
        for(unsigned depth=0;player_type && depth<32 && seen.insert(player_type).second;++depth) {
          Object cls{};if(!ReadObject(player_type,&cls))break;
          if(ClassName(player_type)=="LocalPlayer" && ObjectName(cls.outer)=="/Script/Engine"){local=true;break;}
          if(!memory.Value(player_type+0x48,&player_type))break;
        }
        if(!local)continue;

        if(!NativeFollow(controller,"PlayerController","/Script/Engine","AcknowledgedPawn",&signal,&pawn)) {

          if(!NativeFollow(controller,"Controller","/Script/Engine","Pawn",&signal,&pawn))continue;
          NativeObject pawn_controller;
          if(!NativeFollow(pawn,"Pawn","/Script/Engine","Controller",&signal,&pawn_controller)
              || pawn_controller.address!=controller.address)continue;

        }

        if(local_players->size()<4)local_players->push_back({pawn,signal});
      }
    }
  }

  // Common FField header layout, validated against each declaring struct.
  bool Fields(uintptr_t owner, std::map<std::string, Property>* result,int32_t size_limit=0x10000,int field_limit=512) {
    uintptr_t field = 0;
    int32_t size = 0;
    if (!memory.Value(owner + 0x60, &size) || size < 0 || size > size_limit
        || !memory.Value(owner + 0x58, &field)) return false;
    std::set<uintptr_t> visited;
    for (int i = 0; field && i < field_limit; ++i) {
      std::array<uint8_t, 0x80> bytes{};
      if (!Pointer(field) || !visited.insert(field).second || !memory.Read(field, bytes.data(), bytes.size())) return false;
      uintptr_t declared_owner = 0, kind = 0, next = 0;
      Name name{}, kind_name{};
      int32_t dim = 0;
      Property property;
      property.address = field;
      std::memcpy(&kind, bytes.data() + 8, 8);
      std::memcpy(&declared_owner, bytes.data() + 0x10, 8);
      std::memcpy(&next, bytes.data() + 0x20, 8);
      std::memcpy(&name, bytes.data() + 0x28, sizeof(name));
      std::memcpy(&dim, bytes.data() + 0x38, 4);
      std::memcpy(&property.size, bytes.data() + 0x3C, 4);
      std::memcpy(&property.offset, bytes.data() + 0x4C, 4);
      std::memcpy(&property.flags, bytes.data() + 0x40, 8);
      const auto label = NameString(name);
      if (declared_owner != owner || bytes[0x18] != 1 || label.empty() || result->contains(label)
          || !Pointer(kind) || !memory.Value(kind, &kind_name) || dim < 1 || dim > 4096
          || property.size <= 0 || property.offset < 0 || property.offset > size
          || static_cast<int64_t>(property.size) * dim > size - property.offset) return false;
      property.type = NameString(kind_name);
      if (property.type.empty()) return false;
      // Only scalar properties are eligible for evidence reads.
      if (dim == 1) (*result)[label] = property;
      field = next;
    }
    return field == 0;
  }

  std::string AssetPath(uintptr_t address) {
    std::string path;
    std::set<uintptr_t> seen;
    for (int depth = 0; address && depth < 32; ++depth) {
      Object object{}, confirmed{};
      Slot slot{};
      if (!seen.insert(address).second || !ReadObject(address, &object)
          || !GetObject(object.index, &slot, &confirmed) || slot.object != address
          || std::memcmp(&object, &confirmed, sizeof(object))) return {};
      const auto name = NameString(object.name);
      if (name.empty()) return {};
      path = name + (path.empty() ? "" : "." + path);
      if (path.size() > 4096) return {};
      address = object.outer;
    }
    return address ? std::string{} : path;
  }

  void Evidence(uintptr_t address, uintptr_t type, std::map<std::string, std::string>* output) {
    // Bindings consume UI asset identities and text fields, not fill amounts or
    // the textures nested inside sprite/texture assets. Do not traverse those
    // unused rendering resources for every decorative UI element.
    const auto original_type=type;
    if(!evidence_reads_.contains(type)) {
      std::vector<std::pair<std::string,Property>> fields_to_read;
      std::set<uintptr_t> visited;
      for(int level=0;type && level<32;++level) {
        if(!visited.insert(type).second)return;
        const auto label=ClassName(type);
        const char* field_name=label=="UIText"?"text":label=="UISpriteBase"?"sprite":label=="UITextureBase"?"texture":nullptr;
        if(field_name) {
          if(!evidence_fields_.contains(type)) {
            std::map<std::string,Property> fields;
            if(!Fields(type,&fields))return;
            evidence_fields_[type]=std::move(fields);
          }
          const auto& fields=evidence_fields_.at(type);
          if(const auto found=fields.find(field_name);found!=fields.end())fields_to_read.emplace_back(label+"."+field_name,found->second);
        }
        if(!memory.Value(type+0x48,&type))return;
      }
      if(type)return;
      evidence_reads_.emplace(original_type,std::move(fields_to_read));
    }
    // Class descriptors are cached only for this Inspector/capture, like names
    // and reflected fields. Mutable values and asset identities are always fresh.
    for(const auto& [key,property]:evidence_reads_.at(original_type)) {
      if (key == "UIText.text" && property.type == "StrProperty" && property.size == 16) {
        Array before{}, after{};
        std::string text;
        if (memory.Value(address + property.offset, &before) && ReadString(before, &text)
            && memory.Value(address + property.offset, &after) && !std::memcmp(&before, &after, sizeof(before))) {
          (*output)[key] = text;
          (*output)[key + ".field_address"] = std::to_string(address + property.offset);

        }
      } else if (property.type == "ObjectProperty" && property.size == 8) {
        uintptr_t target = 0, after = 0;
        Object object{}, confirmed{};
        Slot slot{}, after_slot{};
        if (memory.Value(address + property.offset, &target) && target == 0) {

          if(key=="UISpriteBase.sprite" || key=="UITextureBase.texture") {
            (*output)[key+".field_address"]=std::to_string(address+property.offset);
            (*output)[key+".object_address"]="0";
          }
        } else if (ReadObject(target, &object) && GetObject(object.index, &slot, &confirmed) && slot.object == target
                   && !std::memcmp(&object, &confirmed, sizeof(object))) {
          const auto path = AssetPath(target);
          if (!path.empty()) {
            if (memory.Value(address + property.offset, &after) && after == target
                && GetObject(object.index, &after_slot, &confirmed) && after_slot.object == target
                && after_slot.serial == slot.serial && !std::memcmp(&object, &confirmed, sizeof(object))) {
              (*output)[key] = path;
              if (key == "UISpriteBase.sprite" || key == "UITextureBase.texture") {
                (*output)[key + ".field_address"] = std::to_string(address + property.offset);
                (*output)[key + ".object_address"] = std::to_string(target);
                (*output)[key + ".object_index"] = std::to_string(object.index);
                (*output)[key + ".object_serial"] = std::to_string(slot.serial);
              }

            }
          }
        }
      }
    }
  }

  bool ReadObject(uintptr_t address, Object* value) {
    return Pointer(address) && memory.Value(address, value) && Pointer(value->vtable) && Pointer(value->type)
           && value->index >= 0 && value->index < array_.count && !(value->flags & (0x8000 | 0x10000));
  }

  bool GetObject(int32_t index, Slot* slot, Object* object) {
    if (index < 0 || index >= array_.count || static_cast<size_t>(index / 65536) >= chunks_.size()) return false;
    return memory.Value(chunks_[index / 65536] + (index % 65536) * sizeof(Slot), slot)
           && !(slot->flags & ((1u << 28) | (1u << 29))) && ReadObject(slot->object, object) && object->index == index;
  }

  std::string Entry(uint32_t id) {
    if (names_.contains(id)) return names_.at(id);
    const uint32_t block = id >> 16, offset = (id & 65535) * stride_;
    uintptr_t data = 0;
    if (block > pool_block_ || !memory.Value(pool_address_ + 16 + block * 8, &data) || !Pointer(data)) return {};
    const uint32_t end = block == pool_block_ ? pool_cursor_ : 65536 * stride_;
    uint16_t header = 0;
    if (offset > end || string_offset_ > end - offset || !memory.Value(data + offset + header_offset_, &header)) return {};
    const uint32_t length = header >> length_shift_;
    const uint32_t bytes = length * ((header & 1) ? 2 : 1);
    if (length == 0 || length > 1023 || bytes > end - offset - string_offset_) return {};
    std::string text;
    if (header & 1) {
      std::u16string chars(length, u'\0');
      if (!memory.Read(data + offset + string_offset_, chars.data(), bytes)) return {};
      text = Utf8(chars);
    } else {
      text.resize(length);
      if (!memory.Read(data + offset + string_offset_, text.data(), bytes)) return {};
      // Reflection identifiers use ASCII. Reject implausible name-pool decodes.
      for (unsigned char ch : text)
        if (ch < 32 || ch >= 127) return {};
    }
    if (!text.empty()) names_[id] = text;
    return text;
  }

  std::string NameString(const Name& name) {
    auto text = Entry(name.display);
    if (!text.empty() && name.number) text += "_" + std::to_string(name.number - 1);
    return text;
  }

  std::string ObjectName(uintptr_t address) {
    Object value{};
    return ReadObject(address, &value) ? NameString(value.name) : std::string{};
  }

  const std::string& ClassName(uintptr_t address) {
    if (!class_names_.contains(address)) class_names_[address] = ObjectName(address);
    return class_names_.at(address);
  }

  bool CheckArray(uintptr_t address) {
    ObjectArray value{};
    if (!memory.Value(address, &value) || !Pointer(value.chunks) || value.count < 128 || value.count > 1000000
        || value.capacity < value.count || value.capacity > 8 * 1024 * 1024
        || value.num_chunks < 1 || value.num_chunks > 128 || value.max_chunks < value.num_chunks || value.max_chunks > 128
        || value.capacity > value.max_chunks * 65536 || value.count > value.num_chunks * 65536) return false;
    std::vector<uintptr_t> chunks(value.num_chunks);
    if (!memory.Read(value.chunks, chunks.data(), chunks.size() * 8)
        || std::any_of(chunks.begin(), chunks.end(), [](auto p) { return !Pointer(p); })) return false;
    size_t good = 0;
    for (int32_t i = 0; i < 64; ++i) {
      Slot slot{};
      Object object{};
      if (memory.Value(chunks[0] + i * sizeof(Slot), &slot) && Pointer(slot.object)
          && memory.Value(slot.object, &object) && object.index == i && Pointer(object.type) && Pointer(object.vtable)) ++good;
    }
    if (good < 24) return false;
    array_ = value;
    chunks_ = std::move(chunks);
    array_address_ = address;
    return true;
  }

  bool CheckPool(uintptr_t address) {
    std::array<uint8_t, 24> state{};
    if (!memory.Read(address, state.data(), state.size())) return false;
    uint32_t block = 0, cursor = 0;
    uintptr_t first = 0;
    std::memcpy(&block, state.data() + 8, 4);
    std::memcpy(&cursor, state.data() + 12, 4);
    std::memcpy(&first, state.data() + 16, 8);
    if (block > 8191 || cursor < 32 || cursor > 262144 || !Pointer(first)) return false;
    std::array<uint8_t, 128> bytes{};
    if (!memory.Read(first, bytes.data(), bytes.size())) return false;
    for (uint32_t text_offset : {2u, 6u}) {
      if (std::memcmp(bytes.data() + text_offset, "None", 4)) continue;
      const uint32_t alignment = text_offset == 2 ? 2 : 4;
      const uint32_t next = (text_offset + 4 + alignment - 1) & ~(alignment - 1);
      if (std::memcmp(bytes.data() + next + text_offset, "ByteProperty", 12)) continue;
      uint16_t none = 0, byte = 0;
      std::memcpy(&none, bytes.data() + text_offset - 2, 2);
      std::memcpy(&byte, bytes.data() + next + text_offset - 2, 2);
      for (uint32_t shift = 1; shift < 12; ++shift) {
        if ((none >> shift) != 4 || (byte >> shift) != 12 || (none & 1) || (byte & 1)) continue;
        pool_address_ = address;
        pool_block_ = block;
        pool_cursor_ = cursor;
        string_offset_ = text_offset;
        header_offset_ = text_offset - 2;
        stride_ = alignment;
        length_shift_ = shift;
        names_.clear();
        class_names_.clear();
        return true;
      }
    }
    return false;
  }

  bool CheckPair(uintptr_t array,uintptr_t pool) {
    if(!CheckArray(array) || !CheckPool(pool))return false;
        size_t valid = 0;
        std::set<std::string> types;
        for (int32_t i = 0; i < 64; ++i) {
          Object object{};
          Slot slot{};
          if (GetObject(i, &slot, &object) && !NameString(object.name).empty()) {
            const auto type = ClassName(object.type);
            if (type == "Class" || type == "Package" || type == "ScriptStruct" || type == "Enum" || type == "Function") {
              ++valid;
              types.insert(type);
            }
          }
        }
        // Validate names at distant object indices too, beyond the first name block.
        size_t distant = 0;
        for (int32_t i = 1; i <= 32; ++i) {
          Object object{};
          Slot slot{};
          if (GetObject(static_cast<int32_t>((static_cast<int64_t>(array_.count - 1) * i) / 32), &slot, &object)
              && !NameString(object.name).empty() && !ClassName(object.type).empty()) ++distant;
        }
    return valid>=24 && !types.empty() && distant>=8;
  }

  bool Discover(const std::vector<Range>& ranges) {
    std::vector<uintptr_t> arrays, pools;
    // Scan image data only. No heap-wide scan, hardcoded public SDK root RVA or code execution.
    for (const auto& range : ranges) {
      if (range.size > 64 * 1024 * 1024) return false;
      for (size_t start = 0; start < range.size && !memory.limited; start += 4096) {
        std::array<uint8_t, 4096 + 32> bytes{};
        const size_t amount = std::min(bytes.size(), range.size - start);
        if (!memory.Read(range.address + start, bytes.data(), amount)) continue;
        for (size_t i = 0; i + 32 <= amount && i < 4096; i += 8) {
          ObjectArray a{};
          std::memcpy(&a, bytes.data() + i, sizeof(a));
          if (Pointer(a.chunks) && a.count >= 128 && a.count <= 1000000 && a.capacity >= a.count
              && a.num_chunks > 0 && a.num_chunks <= 128 && a.max_chunks >= a.num_chunks && a.max_chunks <= 128
              && a.count <= a.num_chunks * 65536 && CheckArray(range.address + start + i)) arrays.push_back(range.address + start + i);
          uint32_t block = 0, cursor = 0;
          uintptr_t first = 0;
          std::memcpy(&block, bytes.data() + i + 8, 4);
          std::memcpy(&cursor, bytes.data() + i + 12, 4);
          std::memcpy(&first, bytes.data() + i + 16, 8);
          if (block <= 8191 && cursor >= 32 && cursor <= 262144 && Pointer(first) && CheckPool(range.address + start + i)) pools.push_back(range.address + start + i);
          if (arrays.size() > 8 || pools.size() > 8) return false;
        }
      }
    }
    discovery_note_ = " Structural candidates: object arrays=" + std::to_string(arrays.size()) + ", name pools=" + std::to_string(pools.size()) + ".";
    uintptr_t chosen_array = 0, chosen_pool = 0;
    for (auto array : arrays)
      for (auto pool : pools) {
        if (CheckPair(array,pool)) {
          if (chosen_array) return false;
          chosen_array = array;
          chosen_pool = pool;
        }
      }
    return chosen_array && CheckArray(chosen_array) && CheckPool(chosen_pool);
  }

  bool IsSubclass(uintptr_t type, uintptr_t expected) {
    const auto key=std::make_pair(type,expected);
    if(const auto found=subclass_cache_.find(key);found!=subclass_cache_.end())return found->second;
    std::set<uintptr_t> visited;
    for(int i=0;type && i<64;++i) {
      if(type==expected){subclass_cache_[key]=true;return true;}
      if(!Pointer(type) || !visited.insert(type).second || !memory.Value(type+0x48,&type))return false;
    }
    if(!type)subclass_cache_[key]=false;
    return false;
  }

  bool HasDefaultOuter(uintptr_t outer) {
    std::set<uintptr_t> visited;
    for (int i = 0; outer && i < 32; ++i) {
      Object object{};
      if (!visited.insert(outer).second || !ReadObject(outer, &object)) return true;
      if (object.flags & (0x10 | 0x20)) return true;
      outer = object.outer;
    }
    return outer != 0;
  }

  bool Properties(uintptr_t type, std::map<std::string, Property>* result) {
    const std::map<std::string, std::pair<std::string, int32_t>> required = {
        {"UIChildren", {"ArrayProperty", 16}}, {"displayName", {"StrProperty", 16}}, {"Alpha", {"FloatProperty", 4}}, {"Width", {"FloatProperty", 4}}, {"Height", {"FloatProperty", 4}}, {"bIsUIActive", {"BoolProperty", 1}}};
    uintptr_t field = 0, super = 0;
    int32_t class_size = 0;
    if (!memory.Value(type + 0x48, &super) || ClassName(super) != "SceneComponent"
        || !memory.Value(type + 0x60, &class_size) || class_size < 0x100 || class_size > 0x10000
        || !memory.Value(type + 0x58, &field)) return false;
    std::set<uintptr_t> visited;
    for (int i = 0; field && i < 512; ++i) {
      std::array<uint8_t, 0x80> bytes{};
      if (!Pointer(field) || !visited.insert(field).second || !memory.Read(field, bytes.data(), bytes.size())) return false;
      uintptr_t owner = 0, kind = 0, next = 0;
      Name name{};
      int32_t dim = 0;
      Property property;
      property.address = field;
      std::memcpy(&kind, bytes.data() + 8, 8);
      std::memcpy(&owner, bytes.data() + 0x10, 8);
      std::memcpy(&next, bytes.data() + 0x20, 8);
      std::memcpy(&name, bytes.data() + 0x28, sizeof(name));
      std::memcpy(&dim, bytes.data() + 0x38, 4);
      std::memcpy(&property.size, bytes.data() + 0x3C, 4);
      std::memcpy(&property.offset, bytes.data() + 0x4C, 4);
      const auto field_name = NameString(name);
      if (field_name.empty() || owner != type || bytes[0x18] != 1) return false;
      if (required.contains(field_name)) {
        Name kind_name{};
        if (!Pointer(kind) || !memory.Value(kind, &kind_name)) return false;
        property.type = NameString(kind_name);
        if (result->contains(field_name) || property.type != required.at(field_name).first || dim != 1
            || property.size != required.at(field_name).second || property.offset < 0x30
            || property.offset > class_size - property.size) return false;
        if (field_name == "bIsUIActive") {
          std::array<uint8_t, 4> boolean{};
          if (!memory.Read(field + 0x80, boolean.data(), boolean.size()) || boolean[0] != 1 || boolean[1] != 0
              || boolean[2] == 0 || boolean[3] == 0) return false;
          property.byte_offset = boolean[1];
          property.mask = boolean[3];
        }
        if (field_name == "UIChildren") {
          uintptr_t inner = 0, child_class = 0, inner_kind = 0;
          Name inner_name{};
          if (!memory.Value(field + 0x80, &inner) || !Pointer(inner) || !memory.Value(inner + 8, &inner_kind)
              || !memory.Value(inner_kind, &inner_name) || NameString(inner_name) != "ObjectProperty"
              || !memory.Value(inner + 0x80, &child_class) || child_class != type) return false;
          property.object_class=child_class;
        }
        (*result)[field_name] = property;
      }
      field = next;
    }
    if (field || result->size() != required.size()) return false;
    // Refuse overlapping fields even when their individual descriptors look valid.
    for (const auto& [a, first] : *result)
      for (const auto& [b, second] : *result) {
        if (a != b && first.offset < second.offset + second.size && second.offset < first.offset + first.size) return false;
      }
    // Optional direct ownership path for pre-show registration. This is the
    // reflected USceneComponent link used by UUIItem.SetUIParent, corroborated
    // against UIChildren at every use; never a guessed instance offset.
    Property parent;
    uintptr_t parent_class=0;
    if(NativeProperty(super,"SceneComponent","/Script/Engine","AttachParent","ObjectProperty",8,&parent)
        && memory.Value(parent.address+0x80,&parent_class) && parent_class==super) {
      parent.object_class=parent_class;(*result)["AttachParent"]=parent;
    }
    return true;
  }

  bool ReadString(const Array& string, std::string* output) {
    if (!ValidArray(string, 2048)) return false;
    if (string.count == 0) {
      output->clear();
      return true;
    }
    std::u16string value(string.count, u'\0');
    if (!memory.Read(string.data, value.data(), value.size() * 2) || value.back() != 0) return false;
    value.pop_back();
    if (value.find(u'\0') != std::u16string::npos) return false;
    *output = Utf8(value);
    return value.empty() || !output->empty();
  }
};
}  // namespace wuwa::inspector::lgui
