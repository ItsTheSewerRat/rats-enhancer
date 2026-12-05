// SPDX-License-Identifier: MIT
// Inspector member: resolve enum values by display metadata, never ordinal IDs.
void CaptureCameraConfig(const std::unordered_map<uintptr_t,std::vector<int32_t>>& instances,CameraConfigBinding* output) {
  CameraConfigBinding result;
  for(const auto& [type,indices]:instances) {
    const auto name=ClassName(type);
    if(name!="BP_FightCameraConfig_C" && name!="CameraBlueprintFunctionLibrary_C")continue;
    for(auto index:indices) {
      Slot slot{};Object object{};
      if(!GetObject(index,&slot,&object))continue;
      const auto path=AssetPath(slot.object);
      if(path=="/Game/Aki/Data/Camera/DA_FightcameraConfig.DA_FightCameraConfig") {
        if(result.asset.address || !NativeIdentity(slot.object,&result.asset))return;
      } else if(path=="/Game/Aki/TypeScript/Game/Camera/CameraBlueprintFunctionLibrary.Default__CameraBlueprintFunctionLibrary_C") {
        if(result.library.address || !(object.flags&0x10) || (object.flags&(0x8000|0x10000)))return;
        result.library={slot.object,chunks_[index/65536]+static_cast<uintptr_t>(index%65536)*sizeof(Slot),object,slot};
      }
    }
  }
  if(!result.asset.address || !result.library.address)return;
  std::map<std::string,Property> fields;
  if(!Fields(result.asset.object.type,&fields))return;
  const auto field=fields.find(Utf8(u"\u57fa\u7840"));
  if(field==fields.end() || field->second.type!="MapProperty" || field->second.size!=80)return;
  uintptr_t key=0,value=0,kind=0,enumeration=0;Name kind_name{};Object enum_object{};
  std::array<int32_t,6> layout{};
  if(!memory.Value(field->second.address+0x80,&key) || !memory.Value(field->second.address+0x88,&value)
      || !memory.Value(key+8,&kind) || !memory.Value(kind,&kind_name) || NameString(kind_name)!="ByteProperty"
      || !memory.Value(value+8,&kind) || !memory.Value(kind,&kind_name) || NameString(kind_name)!="FloatProperty"
      || !memory.Value(key+0x80,&enumeration) || (!ReadObject(enumeration,&enum_object) || ClassName(enum_object.type)!="UserDefinedEnum")
      || !memory.Read(field->second.address+0x90,layout.data(),sizeof(layout))
      || layout!=std::array<int32_t,6>{4,8,12,16,4,16})return;
  Array names{},display{};int32_t free_entries=0,free_display=0;
  result.map_field=result.asset.address+field->second.offset;
  if(!memory.Value(result.map_field,&result.entries) || !ValidArray(result.entries,256) || !result.entries.count
      || !memory.Value(result.map_field+52,&free_entries) || free_entries
      || !memory.Value(enumeration+0x48,&names) || !ValidArray(names,256)
      || !memory.Value(enumeration+0x68,&display) || !ValidArray(display,256)
      || !memory.Value(enumeration+0x68+52,&free_display) || free_display)return;
  const std::array<std::string,6> labels={Utf8(u"\u6700\u5c0f\u81c2\u957f"),Utf8(u"\u6700\u5927\u81c2\u957f"),
      Utf8(u"\u76f8\u673a\u81c2Z\u968f\u81c2\u957f\u53d8\u5316\u81ea\u52a8\u504f\u79fb\uff08\u6700\u5c0f\u81c2\u957f\uff09"),
      Utf8(u"\u76f8\u673a\u81c2Z\u968f\u81c2\u957f\u53d8\u5316\u81ea\u52a8\u504f\u79fb\uff08\u6700\u5927\u81c2\u957f\uff09"),
      Utf8(u"\u76f8\u673a\u81c2Z\u968f\u81c2\u957f\u53d8\u5316\u81ea\u52a8\u504f\u79fb\uff08\u6700\u5c0fZ\u504f\u79fb\uff09"),
      Utf8(u"\u76f8\u673a\u81c2Z\u968f\u81c2\u957f\u53d8\u5316\u81ea\u52a8\u504f\u79fb\uff08\u6700\u5927Z\u504f\u79fb\uff09")};
  for(int i=0;i<display.count;++i) {
    Name symbol{};uintptr_t text=0;Array string{};std::string label;
    if(!memory.Value(display.data+i*48,&symbol) || !memory.Value(display.data+i*48+16,&text)
        || !memory.Value(text+0x28,&string) || !ReadString(string,&label))return;
    const auto match=std::find(labels.begin(),labels.end(),label);if(match==labels.end())continue;
    const size_t selected=match-labels.begin();if(result.values[selected])return;
    int64_t ordinal=-1;
    for(int n=0;n<names.count;++n) {
      Name candidate{};int64_t number=0;
      if(!memory.Value(names.data+n*24,&candidate) || !memory.Value(names.data+n*24+16,&number))return;
      auto qualified=NameString(candidate);const auto separator=qualified.rfind("::");
      if(separator!=std::string::npos)qualified.erase(0,separator+2);
      if(qualified==NameString(symbol)){if(ordinal!=-1)return;ordinal=number;}
    }
    if(ordinal<0 || ordinal>255)return;
    for(int n=0;n<result.entries.count;++n) {
      uint8_t entry=0;float number=0;
      if(!memory.Value(result.entries.data+n*16,&entry) || !memory.Value(result.entries.data+n*16+4,&number))return;
      if(entry==ordinal) {
        if(result.values[selected] || !std::isfinite(number))return;
        result.values[selected]=result.entries.data+n*16+4;result.keys[selected]=entry;
      }
    }
    if(!result.values[selected])return;
  }
  if(std::all_of(result.values.begin(),result.values.end(),[](uintptr_t p){return p!=0;}))*output=result;
}
