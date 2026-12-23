// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cmath>
#include <rats/widget_visibility.hpp>
namespace wuwa::automation {
struct Rule : rats::ui::widgets::Rule {
  bool reveal_mech_flight=false,reveal_mech_combat=false;
};
struct FullGauge {
  bool seen_not_full=false;
  unsigned full_samples=0;
  bool Update(bool valid,float fill) {
    if(!valid || !std::isfinite(fill) || fill<0 || fill>1){seen_not_full=false;full_samples=0;return false;}
    if(fill<.999f){seen_not_full=true;full_samples=0;return false;}
    if(full_samples<2)++full_samples;
    return seen_not_full && full_samples>=2;
  }
};
inline bool Hidden(Rule* rule,uint64_t now,bool reveal) {
  if(rule->mode==0)return false;
  if(rule->mode==1)return true;
  if(reveal)rule->reveal_until=now+static_cast<uint64_t>(rule->delay_seconds)*1000;
  return now>=rule->reveal_until;
}
}
