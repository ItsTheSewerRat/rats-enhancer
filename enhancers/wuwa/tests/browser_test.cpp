// SPDX-License-Identifier: MIT
#include "../cvars/browser.hpp"
#include <array>
#include <cassert>
namespace wuwa::console { enum class Kind { Integer, Float, String, Boolean }; }
using namespace wuwa::console::browser;
using wuwa::console::Kind;

struct Source {
  static uintptr_t Find(const wchar_t* name) {
    if(!std::wcscmp(name,L"r.B"))return 11;
    if(!std::wcscmp(name,L"r.A"))return 12;
    if(!std::wcscmp(name,L"r.C"))return 13;
    return 0;
  }
  static int FallbackCount(){return 2;}
  static std::wstring Fallback(int i){return i?L"r.Unknown":L"r.B";}
  void Reset(){}
  void Describe(uintptr_t p,const wchar_t* name,Rows* rows) {
    rows->push_back({std::string(name,name+std::wcslen(name)),p==13?Kind::String:Kind::Integer,p==12});
  }
  int calls=0;
  Details Inspect(const std::string& name,bool hover) {
    ++calls;
    return {name,hover?"Help":"","42"};
  }
};

int main() {
  std::array<Registry::Pair,512> slots{};
  const auto pair=[](const wchar_t* key,uintptr_t object) {
    return Registry::Pair{{reinterpret_cast<uintptr_t>(key),4,4},object,0,0};
  };
  slots[0]=pair(L"r.B",11);
  slots[2]=pair(L"r.A",12);
  slots[4]=pair(L"r.C",13);
  slots[5]=pair(L"r.A",11); // stale slot
  slots[7]=pair(L"r.C",13); // duplicate
  slots[8]=pair(L"r.C",13);
  slots[8].key.capacity=3;
  std::array<Registry::Array,32> manager{};
  manager[4]={reinterpret_cast<uintptr_t>(slots.data()),512,512};
  const auto owner=reinterpret_cast<uintptr_t>(manager.data());
  Source source;
  Catalog catalog;
  catalog.Tick(source,owner,1);
  assert(!catalog.building && !catalog.published);
  catalog.visible_until=10000;
  catalog.Tick(source,owner,2);
  assert(catalog.building && !catalog.published);
  --manager[4].count;
  catalog.Tick(source,owner,3);
  assert(!catalog.building && !catalog.published);
  for(unsigned i=0;i<256 && !catalog.published;++i)catalog.Tick(source,owner,200);
  assert(catalog.published && !catalog.limited && catalog.published->size()==4);
  Index view;
  view.Rebuild(catalog.published,{"R.b"});
  view.Filter("R.",0,false);
  assert(view.filtered==std::vector<size_t>({1,2}));
  view.Filter("",0,true);
  assert(view.filtered==std::vector<size_t>{2});
  view.Filter("",1,false);
  assert(view.filtered==std::vector<size_t>{1});
  view.Filter("r.c",3,false);
  assert(view.filtered==std::vector<size_t>{2});
  // An identical refresh can reuse the sort keys, but saved controls, type
  // changes and a rename at the same row count must be visible immediately.
  auto copy=std::make_shared<Rows>(*catalog.published);
  view.Rebuild(copy,{"r.A"});
  view.Filter("",0,false);
  assert(view.rows==copy && view.filtered==std::vector<size_t>({0,2}));
  auto changed=std::make_shared<Rows>(*copy);
  (*changed)[0]={"r.Z",Kind::Boolean,true};
  view.Rebuild(changed,{});
  view.Filter("r.z",4,false);
  assert(view.filtered==std::vector<size_t>{0});
  view.Filter("",0,true);
  assert(view.filtered==std::vector<size_t>{2});
  catalog.SetVisible({0});
  catalog.hover="r.C";
  catalog.Tick(source,owner,300);
  assert(catalog.detail.help=="Help" && catalog.values.at(0).value=="42" && source.calls==2);
  catalog.Tick(source,owner,301);
  assert(source.calls==2);
  catalog.Tick(source,owner,10000);
  assert(source.calls==2);
  catalog.Tick(source,0,10001);
  assert(!catalog.published && catalog.values.empty() && catalog.detail.name.empty());
  manager[4]={};
  catalog.visible_until=12000;
  catalog.Tick(source,owner,10002);
  assert(catalog.limited && catalog.published && catalog.published->size()==1);
}
