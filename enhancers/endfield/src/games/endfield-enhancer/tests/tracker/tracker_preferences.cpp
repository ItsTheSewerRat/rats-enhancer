#include "../../tracker/tracker_preferences.hpp"
#include <cassert>
int main() {
  using namespace endfield::tracker;
  GlobalPreference global;
  CategoryPreference category;
  Preference item;
  assert(IsTracked(global,category,item) && !IsHidden(global,category,item));
  item.flags=1;
  assert(IsTracked(global,category,item) && IsHidden(global,category,item));
  item.flags=2;
  assert(!IsTracked(global,category,item) && !IsHidden(global,category,item));
  item.flags=0; category.enabled=false;
  assert(IsTracked(global,category,item) && !IsHidden(global,category,item));
  category.enabled=true; category.count=false;
  assert(IsTracked(global,category,item) && !IsHidden(global,category,item));
  category.count=true; global.hide=true;
  assert(IsTracked(global,category,item) && !IsHidden(global,category,item));
  global.hide=false; global.tracking=false;
  assert(IsTracked(global,category,item) && !IsHidden(global,category,item));
  Preference selection[]={{5},{0},{2}};
  for (auto& option : selection) SetPreferenceFlag(&option,2,true);
  for (const auto& option : selection) assert(!IsTracked(global,category,option));
  SetPreferenceFlag(&selection[0],2,false);
  assert(IsTracked(global,category,selection[0]) && selection[0].flags==5);
  assert(!IsTracked(global,category,selection[1]));
  for (auto& option : selection) SetPreferenceFlag(&option,1,true);
  assert(IsTracked(global,category,selection[0]));
  for (auto& option : selection) assert(IsHidden(global,category,option));
  category.enabled=false; global.hide=true;
  SetPreferenceFlag(&selection[1],1,false);
  assert(!IsHidden(global,category,selection[1]));
  assert(IsHidden(global,category,selection[0]) && IsHidden(global,category,selection[2]));
  for (auto& option : selection) SetPreferenceFlag(&option,1,false);
  for (const auto& option : selection) assert(!IsHidden(global,category,option));
  global.tracking=true;
  category.details=1; item.flags=3;
  SetDetails(true,&item); assert(ShowDetails(category,item) && (item.flags&3)==3);
  SetDetails(false,&item); assert(!ShowDetails(category,item) && (item.flags&3)==3);
  SetDetails(false,&item); assert(!ShowDetails(category,item));
  category.details=0; SetDetails(true,&item); assert(ShowDetails(category,item));
  category.details=1; SetDetails(false,&item); assert(!ShowDetails(category,item));
  category.details=0;
  assert(!ShowMissionDetails(category,true,false));
  assert(!ShowMissionDetails(category,false,true));
  assert(ShowMissionDetails(category,true,true));
  SetDetails(true,&item);
  assert(!ShowMissionDetails(category,true,false)); // An old item override cannot expand it.
  category.details=1;
  assert(ShowMissionDetails(category,false,false));
}
