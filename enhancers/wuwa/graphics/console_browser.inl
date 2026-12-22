// SPDX-License-Identifier: MIT
// Cache validated interface layouts for this catalog, never registry objects.
// Saved controls continue to own their original, separate restore snapshots.
struct BrowserSource {
  std::unordered_map<uintptr_t,console::Variable> interfaces;
  void Reset(){interfaces.clear();}
  static uintptr_t Find(const wchar_t* name){return LookupGraphicsVariable(name);}
  static int FallbackCount(){return static_cast<int>(std::size(kAlteriaCVars));}
  static std::wstring Fallback(int i){
    const std::string_view name=kAlteriaCVars[i].name;
    return {name.begin(),name.end()};
  }

  bool Resolve(uintptr_t address,console::Variable* binding,uint32_t* flags) {
    uintptr_t table=0;
    if(!address || !Read(address,&table,sizeof(table)) || !table)return false;
    auto it=interfaces.find(table);
    if(it==interfaces.end()){
      if(interfaces.size()>=256)return false;
      console::Variable layout;
      if(BindGraphicsVariable(address,&layout) && layout.table==table)layout.address=0;
      else layout={};
      it=interfaces.emplace(table,layout).first;
    }
    if(!it->second.table)return false;
    *binding=it->second;
    binding->address=address;
    return console::Validate(Read,*binding,flags) && !(*flags&0x18);
  }

  void Describe(uintptr_t address,const wchar_t* name,browser::Rows* rows) {
    console::Variable binding;
    uint32_t flags=0;
    if(Resolve(address,&binding,&flags))
      rows->push_back({std::string(name,name+std::wcslen(name)),binding.kind,(flags&4)!=0});
  }

  browser::Details Inspect(const std::string& name,bool hover) {
    browser::Details info{name,{},{}};
    console::Variable binding;
    uint32_t flags=0;
    if(!Resolve(Find(std::wstring(name.begin(),name.end()).c_str()),&binding,&flags)){
      info.status="Value unavailable";
      return info;
    }
    if(hover && !ReadConsoleString(binding.address+sizeof(uintptr_t),&info.help))info.help.clear();
    if(flags&4){info.status="Read-only";return info;}
    if(binding.kind==console::Kind::String){
      if(hover && !ReadConsoleText(binding,&info.value))info.status="Value unavailable";
      if(info.value.size()>256){
        size_t end=256;
        while(end && (static_cast<unsigned char>(info.value[end])&0xc0)==0x80)--end;
        info.value.resize(end);
        info.value+="...";
      }
      return info;
    }
    char text[48]{};
    if(binding.kind==console::Kind::Float)std::snprintf(text,sizeof(text),"%.9g",GetConsoleNumber<float>(binding));
    else std::snprintf(text,sizeof(text),"%d",binding.kind==console::Kind::Boolean?int(GetConsoleNumber<bool>(binding)):GetConsoleNumber<int>(binding));
    info.value=text;
    return info;
  }
};
BrowserSource browser_source;
