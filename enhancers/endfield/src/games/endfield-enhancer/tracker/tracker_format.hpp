#pragma once
#include "../ui/localization/localization.hpp"
#include <cstdio>
#include "./tracker_model.hpp"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

namespace endfield::tracker {
inline std::string FarmHarvestText(const Row& row, int64_t sampled_time, int64_t current_time) {
  if (row.next_time <= 0) return {};
  const bool waiting = row.state == 6 || row.order == 1 || row.order == 3;
  const auto remaining = std::max<int64_t>(0, row.next_time - (waiting ? sampled_time : current_time));
  const char* label = row.state == 6 ? (row.order == 2 ? "After Cultivation" : "After Planting")
      : waiting ? "After Watering" : "Harvest";
  return localization::Printf("%s ~%lldh %02lldm", localization::Translate(label),
      static_cast<long long>(remaining / 3600), static_cast<long long>(remaining / 60 % 60));
}

inline std::string CompactNumber(double value) {
  if (!std::isfinite(value)) return "--";
  const double magnitude = std::abs(value);
  double divisor = 1;
  const char* suffix = "";
  int precision = 0;
  if (magnitude >= 999950000.) { divisor=1e9; suffix="b"; precision=2; }
  else if (magnitude >= 999950.) { divisor=1e6; suffix="m"; precision=2; }
  else if (magnitude >= 1000.) { divisor=1e3; suffix="k"; precision=1; }
  std::ostringstream output;
  output.imbue(std::locale::classic());
  output << std::fixed << std::setprecision(precision) << value/divisor;
  std::string result=output.str();
  if (precision) {
    while (result.back()=='0') result.pop_back();
    if (result.back()=='.') result.pop_back();
  }
  return result+suffix;
}
// Shared weekly/pass row styling. Keep counters together and visually separate
// from long, localized titles; compact rows put a short badge before the title.
inline std::string MissionDetailText(const std::string& title, double current, double target, bool claimable, bool compact) {
  const std::string count=claimable ? localization::Translate("CLAIM") : CompactNumber(current)+" / "+CompactNumber(target);
  const std::string color=claimable ? "#FFF000" : "#AAB5BD";
  if (compact) return "<line-height=19><size=12><color="+color+"><nobr>["+count+"]</nobr></color>  "
      +title+"</size></line-height>\n";
  return "<line-height=5>\n</line-height><indent=10><line-height=20><size=14>"+title
      +"</size>\n<size=12><color="+color+"><nobr>"+count+"</nobr></color></size></line-height></indent>\n";
}

// Uniform single-row objectives for events, world dailies and cycle fights.
inline std::string ActivityDetailText(const std::string& title, double current, double target, bool claimable, bool compact) {
  return std::string("<line-height=") + (compact ? "19><size=12>" : "20><size=14>")
      + "<color=#AAB5BD><nobr>[" + (claimable ? std::string(localization::Translate("CLAIM")) : CompactNumber(current)+" / "+CompactNumber(target))
      + "]</nobr></color>  " + title + "</size></line-height>\n";
}

}
