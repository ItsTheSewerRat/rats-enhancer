#include "../../tracker/tracker_format.hpp"
#include <cassert>
#include <limits>
int main() {
  using endfield::tracker::CompactNumber;
  assert(CompactNumber(2500000)=="2.5m");
  assert(CompactNumber(38)=="38");
  assert(CompactNumber(200500)=="200.5k");
  assert(CompactNumber(5252400)=="5.25m");
  assert(CompactNumber(1000)=="1k");
  assert(CompactNumber(999)=="999");
  assert(CompactNumber(0)=="0");
  assert(CompactNumber(999999)=="1m");
  assert(CompactNumber(1000000000)=="1b");
  assert(CompactNumber(-200500)=="-200.5k");
  assert(CompactNumber(std::numeric_limits<double>::infinity())=="--");
  const auto normal=endfield::tracker::MissionDetailText("Long mission title",0,80000,false,false);
  assert(normal.find("Long mission title</size>\n")!=std::string::npos);
  assert(normal.find("<nobr>0 / 80k</nobr>")!=std::string::npos);
  const auto compact=endfield::tracker::MissionDetailText("Long mission title",0,80000,false,true);
  assert(compact.find("[0 / 80k]")<compact.find("Long mission title"));
  assert(endfield::tracker::MissionDetailText("Ready",1,1,true,true).find("[CLAIM]")!=std::string::npos);  endfield::tracker::Row farm{.group="farms",.state=6,.next_time=44200,.order=2};
  assert(endfield::tracker::FarmHarvestText(farm,1000,1000)=="After Cultivation ~12h 00m");
  assert(endfield::tracker::FarmHarvestText(farm,1000,1001)=="After Cultivation ~12h 00m");
  farm.next_time=44201;
  assert(endfield::tracker::FarmHarvestText(farm,1001,1002)=="After Cultivation ~12h 00m");
  farm.order=0;
  assert(endfield::tracker::FarmHarvestText(farm,1001,1002)=="After Planting ~12h 00m");
  farm.state=5;
  assert(endfield::tracker::FarmHarvestText(farm,1001,1002)=="Harvest ~11h 59m");
  farm.order=3;
  assert(endfield::tracker::FarmHarvestText(farm,1001,1002)=="After Watering ~12h 00m");

  for (bool compact_mode : {false,true}) {
    const auto objective=endfield::tracker::ActivityDetailText("Fight",0,3,false,compact_mode);
    assert(objective.find("[0 / 3]") < objective.find("Fight"));
    assert(std::count(objective.begin(),objective.end(),'\n')==1);
    assert(objective.find("<line-height=5>")==std::string::npos);
  }
}
