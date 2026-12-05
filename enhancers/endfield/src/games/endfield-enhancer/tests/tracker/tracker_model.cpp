#include "../../tracker/tracker_model.hpp"
#include <cassert>
#include <fstream>

struct CommaDecimal : std::numpunct<char> {
  char do_decimal_point() const override { return ','; }
};

int main(int argc, char** argv) {
  using namespace endfield::tracker;
  Snapshot snapshot;
  std::set<size_t> display_groups(kDisplayOrder.begin(), kDisplayOrder.end());
  assert(display_groups.size() == kGroups.size() && *display_groups.rbegin() < kGroups.size());
  assert(kGroupLabels.size() == kGroups.size());
  for (const char* group : {"archery", "cabins", "reception", "growth", "monitoring"}) {
    assert(Parse(std::string("T 100000 180000 700000\nR ") + group + " 61 62 0 1 5 103600",500,&snapshot));
    assert(snapshot.rows.size()==1 && snapshot.rows[0].group==group);
  }
  const std::string header = "T\t100000\t100002\t700000\n";
  assert(Parse(header + "R\tdaily\t61\te697a5\t3\t5\t1\t0\nE\tweekly", 500, &snapshot));
  assert(snapshot.rows[0].name == "\xe6\x97\xa5");
  assert(snapshot.errors.contains("weekly"));
  assert(Fresh(snapshot, 500));
  assert(Fresh(snapshot, 2499));
  assert(!Fresh(snapshot, 2500)); // Reset boundary invalidates previous completion.
  assert(!Fresh(snapshot, 499));
  for (const auto* bad : {"R\tdaily\t61\t62\t-1\t5\t0\t0", "R\tdaily\t61\t62\t1\t5\t9\t0",
                          "R\tdaily\t61\tzz\t1\t5\t0\t0",
                          "R\tdaily\t61\t62\t1\t5\t0\t0\nR\tdaily\t61\t62\t1\t5\t0\t0"}) {
    assert(Parse(header + bad + "\nR\tweekly\t61\t62\t3\t5\t0\t0", 500, &snapshot));
    assert(snapshot.errors.contains("daily"));
    assert(!snapshot.error_details.at("daily").empty());
    assert(snapshot.rows.size() == 1 && snapshot.rows[0].group == "weekly");
    assert(Fresh(snapshot, 500));
  }
  assert(!Parse("T\t100000\t99999\t700000", 500, &snapshot));
  assert(!Parse("T\t100000\t100001\t800000", 500, &snapshot));
  assert(!Parse("", 500, &snapshot));
  assert(snapshot.rows[0].current == 3); // Failed parse is transactional.
  assert(Parse("T\t100000\t180000\t700000", 500, &snapshot));
  assert(snapshot.rows.empty()); // A new snapshot replaces previous account data.
  assert(Fresh(snapshot, 5499));
  assert(!Fresh(snapshot, 5500)); // A frozen game thread cannot leave live-looking data.
  const auto previous_locale = std::locale();
  std::locale::global(std::locale(previous_locale, new CommaDecimal));
  assert(Parse(header + "R\tfarms\t61\t62\t33.3333333333333\t100\t5\t0", 500, &snapshot));
  assert(snapshot.errors.empty() && snapshot.rows.size() == 1);
  std::locale::global(previous_locale);
  assert(Parse(header + "C\tbattlepass\t2000000", 500, &snapshot));
  assert(snapshot.battle_pass_end == 2000000 && snapshot.rows.empty());
  assert(!Parse(header + "C\tbattlepass\t-1", 500, &snapshot));
  assert(!Parse(header + "C\tbattlepass\t2000000\nC\tbattlepass\t2000001", 500, &snapshot));
  assert(Parse(header, 500, &snapshot) && snapshot.battle_pass_end == 0);
  assert(Parse(header + "A\t6163636f756e74\nR\tshops\t61\t62\t430\t430\t4\t0\t215", 500, &snapshot));
  assert(snapshot.account == "account" && snapshot.rows[0].refill == 215);
  assert(!Parse(header + "A\t61\nA\t62", 500, &snapshot));
  assert(Parse(header + "R\tshops\t61\t62\t430\t430\t4\t0\t-1", 500, &snapshot));
  assert(snapshot.errors.contains("shops"));
  assert(Parse(header + "R\tdaily\t61\t62\t40\t100\t0\t0\nD\tdaily\t61\t62\t4\t10\t0\t0", 500, &snapshot));
  assert(snapshot.rows.size() == 1 && snapshot.details.size() == 1);
  assert(snapshot.details[0].current == 4 && snapshot.rows[0].current == 40);
  assert(Parse(header + "R\tbattlepass\t6d697373696f6e733a65\t45\t0\t100\t0\t0\t0\t3\n"
      "R\tbattlepass\t6d697373696f6e733a77\t57\t0\t100\t0\t0\t0\t1\n"
      "R\tbattlepass\t6d697373696f6e733a63\t43\t0\t100\t0\t0\t0\t2",500,&snapshot));
  assert(snapshot.errors.empty() && snapshot.rows.size()==3);
  assert(snapshot.rows[0].name=="W" && snapshot.rows[1].name=="C" && snapshot.rows[2].name=="E");
  assert(Parse(header + "R\tfarms\t61\t62\t40\t100\t5\t0\nG\tfarms\t61\t726567696f6e\t56616c6c6579204956",500,&snapshot));
  assert(snapshot.rows[0].region=="region" && snapshot.regions.at("region")=="Valley IV");
  assert(Parse(header + "P\tweekly\t1.25\nP\tweekly\t0.75",500,&snapshot));
  assert(snapshot.provider_ms.at("weekly")==2.0 && snapshot.rows.empty());
  assert(!Parse(header + "P\tdaily\t-1",500,&snapshot));
  assert(!Parse(header + "P\tdaily\t70000",500,&snapshot));
  assert(Parse(header + "D\tevents\t6576656e743a73686f703a61\t6c6162656c\t0\t1\t0\t0\nD\tevents\t6576656e743a7472696d6d65643a6d\t6c6162656c\t0\t1\t0\t0\nD\tevents\t6576656e743a7461736b3a61\t6c6162656c\t0\t1\t0\t0\nD\tevents\t6576656e743a6d6564616c3a6d\t6c6162656c\t0\t1\t0\t0\n",500,&snapshot));
  assert(snapshot.details.size()==4 && snapshot.errors.empty());
  assert(snapshot.details[0].id=="event:medal:m" && snapshot.details[1].id=="event:trimmed:m");
  if (argc == 2) {
    std::ifstream file(argv[1]);
    assert(file.good());
    assert(Parse(std::string(std::istreambuf_iterator<char>(file), {}), 500, &snapshot));
    assert(snapshot.errors.empty() && snapshot.rows.size() >= 10);
  }
}
