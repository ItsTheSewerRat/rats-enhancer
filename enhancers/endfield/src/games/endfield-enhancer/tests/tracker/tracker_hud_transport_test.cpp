#include "../../tracker/tracker_hud_transport.hpp"
#include <cassert>
#include <iostream>
int main() {
  using namespace endfield::tracker;
  HudPacket a={"spec.show=true\n","spec.activities={1}\n","spec.timers='t'\n","spec.totals='a'\n","spec.body='b'\n","spec.translations={}\n"};
  const auto full=HudUpdateScript(a);
  for (const auto& field:a) assert(full.find(field)!=std::string::npos);
  const auto idle=HudUpdateScript(a,&a);
  for (const auto& field:a) assert(idle.find(field)==std::string::npos);
  auto dropped=a;dropped[4]="spec.body='changed'\n";
  auto latest=dropped;latest[2]="spec.timers='next'\n";
  const auto delta=HudUpdateScript(latest,&a);
  assert(delta.find(latest[4])!=std::string::npos && delta.find(latest[2])!=std::string::npos);
  assert(delta.find(a[1])==std::string::npos);
  assert(HudUpdateScript(latest,&latest)==idle);
  a[1]="spec.activities={"+std::string(16000,' ')+"}\n";
  assert(HudUpdateScript(a,&a).size()*10<HudUpdateScript(a).size());
  std::cout<<"HUD delta transport checks passed\n";
}
