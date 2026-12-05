#include "../../tracker/tracker_progress.hpp"
#include <cassert>

int main() {
  using namespace endfield::tracker;
  Progress daily_claim;
  Row daily_points{.group="daily",.current=100,.target=100,.state=1};
  Observe(daily_points,1000,1,&daily_claim);assert(daily_claim.eligible && !daily_claim.complete);
  daily_points.state=2;Observe(daily_points,1000,1,&daily_claim);assert(daily_claim.complete);
  daily_points.current=0;daily_points.state=0;
  Observe(daily_points,2000,1,&daily_claim);assert(!daily_claim.complete);
  Progress monitoring;
  Row missions{.group="monitoring",.current=0,.target=3,.state=3};
  Observe(missions,1000,1,&monitoring,false,false);assert(!monitoring.eligible && !monitoring.complete);
  missions.current=1;missions.refill=1;missions.state=0;
  Observe(missions,1000,1,&monitoring,false,false);assert(monitoring.eligible && !monitoring.complete);
  missions.refill=0;Observe(missions,1000,1,&monitoring,false,false);assert(!monitoring.complete); // Accepted, not finished.
  missions.current=0;Observe(missions,1000,1,&monitoring,false,false);assert(monitoring.complete);
  Observe(missions,2000,1,&monitoring,false,true);assert(!monitoring.eligible && !monitoring.complete);
  missions.current=2;missions.refill=2;Observe(missions,2000,1,&monitoring,false,true);assert(!monitoring.eligible);
  missions.current=3;missions.refill=3;Observe(missions,2000,1,&monitoring,false,true);assert(monitoring.eligible && monitoring.full_seen);
  missions.refill=0;Observe(missions,2000,1,&monitoring,false,true);assert(monitoring.eligible && !monitoring.complete);
  missions.current=0;Observe(missions,2000,1,&monitoring,false,true);assert(monitoring.complete);
  missions.current=1;missions.refill=1;Observe(missions,3000,1,&monitoring,false,true);assert(!monitoring.eligible && !monitoring.complete);
  Observe(missions,3000,1,&monitoring,false,false);assert(monitoring.eligible);
  Observe(missions,3000,1,&monitoring,false,true);assert(!monitoring.eligible); // Switching modes respects the full threshold.
  Progress cabin;
  Row output{.group="cabins",.current=0,.target=1,.state=6};
  Observe(output,1000,1,&cabin);assert(cabin.eligible && !cabin.complete);
  output.current=5;Observe(output,1000,1,&cabin);assert(!cabin.complete);
  output.current=0;Observe(output,1000,1,&cabin);assert(cabin.complete);
  output.current=2;Observe(output,1000,1,&cabin);assert(cabin.complete);
  Observe(output,2000,1,&cabin);assert(!cabin.complete);
  Progress growth;
  Row crop{.group="growth",.target=1,.state=5,.next_time=1200};
  Observe(crop,1000,1,&growth);assert(!growth.eligible);
  crop.next_time=1000;Observe(crop,1000,1,&growth);assert(!growth.eligible);
  crop.next_time=900;Observe(crop,1000,1,&growth);assert(growth.eligible && !growth.complete);
  crop.state=6;crop.next_time=0;Observe(crop,1000,1,&growth);assert(!growth.complete);
  crop.state=4;Observe(crop,1000,1,&growth);assert(!growth.complete);
  crop.state=5;crop.next_time=1500;Observe(crop,1000,1,&growth);assert(growth.complete);
  Observe(crop,2000,1,&growth);assert(growth.eligible && !growth.complete);
  // Harvest -> empty stays pending until replanted. Once complete, later
  // crops cannot reopen the daily. Empty boxes at startup still need planting.
  crop.state=4;crop.next_time=0;Observe(crop,2000,1,&growth);
  crop.state=6;Observe(crop,2000,1,&growth);assert(growth.eligible && !growth.complete);
  growth={};Observe(crop,2000,1,&growth);assert(growth.eligible && !growth.complete);
  crop.state=5;crop.next_time=2500;Observe(crop,2000,1,&growth);assert(growth.complete);
  crop.state=6;crop.next_time=0;Observe(crop,2000,1,&growth);assert(growth.complete);
  crop.state=5;crop.next_time=1900;Observe(crop,2000,1,&growth);assert(growth.complete);
  Observe(crop,3000,1,&growth);assert(growth.eligible && !growth.complete);
  crop.state=4;Observe(crop,3000,1,&growth);assert(!growth.complete);
  crop.state=5;crop.next_time=2900;Observe(crop,3000,1,&growth);assert(growth.complete);
  auto saved_growth=growth;
  Observe(crop,3000,1,&saved_growth);assert(saved_growth.complete);
  crop.state=4;Observe(crop,3000,1,&saved_growth);assert(saved_growth.complete);
  Observe(crop,4000,1,&saved_growth);assert(!saved_growth.complete);
  Progress reception;
  Row clues{.group="reception",.current=3,.target=7,.state=0};
  Observe(clues,1000,1,&reception);assert(reception.eligible && !reception.complete);
  reception.skipped=true;Observe(clues,1000,1,&reception);assert(reception.complete);
  Observe(clues,2000,1,&reception);assert(!reception.skipped && !reception.complete);
  clues.state=5;Observe(clues,2000,1,&reception);assert(reception.complete);
  clues.state=4;Observe(clues,3000,1,&reception);assert(!reception.complete);
  clues.state=0;Observe(clues,3000,1,&reception);assert(reception.complete);
  Snapshot periods{.daily_reset=1000,.weekly_reset=2000,.battle_pass_end=3000};
  assert(ResetFor(Row{.group="battlepass"},periods)==3000);
  assert(ResetFor(Row{.group="weekly"},periods)==2000);
  assert(ResetFor(Row{.group="daily"},periods)==1000);
  Progress gated;
  Row goods{.group="shops",.current=100,.target=430,.refill=215};
  Observe(goods,1000,1,&gated,true);assert(!gated.eligible);
  goods.current=430;Observe(goods,1000,1,&gated,true);assert(gated.eligible && !gated.complete);
  goods.current=215;Observe(goods,1000,1,&gated,true);assert(gated.eligible && gated.complete);
  auto saved_gated=gated;Observe(goods,1000,1,&saved_gated,true);assert(saved_gated.eligible);
  Observe(goods,2000,1,&gated,true);assert(!gated.eligible && !gated.full_seen);
  gated.skipped=true;Observe(goods,2000,1,&gated,true);assert(gated.complete && gated.eligible);
  goods.current=430;Observe(goods,2000,1,&gated,true);assert(gated.complete);
  gated.skipped=false;Observe(goods,2000,1,&gated,true);assert(!gated.complete);
  gated.skipped=true;Observe(goods,3000,1,&gated,true);assert(!gated.skipped && !gated.complete);
  Progress booster;
  Row dose{.group="weekly",.id="boosters",.current=12,.target=1};
  Observe(dose,2000,1,&booster);assert(booster.eligible && !booster.complete);
  dose.current=0;Observe(dose,2000,1,&booster);assert(booster.complete);
  Observe(dose,3000,1,&booster);assert(!booster.eligible && !booster.complete);
  Snapshot deadline{.server_time=100000,.daily_reset=180000,.weekly_reset=186400,.battle_pass_end=300000};
  assert(InDeadlineWindow(Row{.group="weekly"},deadline,1,1));
  assert(!InDeadlineWindow(Row{.group="weekly"},deadline,0,1));
  deadline.weekly_reset++;
  assert(!InDeadlineWindow(Row{.group="weekly"},deadline,1,1));
  assert(InDeadlineWindow(Row{.group="weekly"},deadline,2,1));
  assert(InDeadlineWindow(Row{.group="battlepass",.id="missions:weekly",.next_time=150000},deadline,1,1));
  assert(!InDeadlineWindow(Row{.group="battlepass",.id="level",.next_time=150000},deadline,1,1));
  assert(!InDeadlineWindow(Row{.group="battlepass",.id="rewards"},deadline,1,1));
  assert(InDeadlineWindow(Row{.group="battlepass",.id="rewards"},deadline,1,3));
  Progress bp;
  Observe(Row{.group="battlepass",.id="missions:weekly",.current=100,.target=100,.state=1},3000,1,&bp);
  assert(bp.eligible && !bp.complete); // Complete mission still needs reward claim.
  Observe(Row{.group="battlepass",.current=100,.target=100,.state=2},3000,1,&bp);
  assert(bp.complete);
  Observe(Row{.group="battlepass",.current=0,.target=100},3000,1,&bp);
  assert(!bp.complete); // Weekly/event mission batches can expand within a version.
  Progress value;
  Row row{.group="resources", .current=80, .target=240};
  Observe(row, 1000, 1, &value);
  assert(value.eligible && !value.complete);
  row.current=79; Observe(row, 1000, 1, &value);
  row.current=240; Observe(row, 1000, 1, &value);
  assert(value.complete);
  Observe(row, 2000, 1, &value); assert(!value.complete);
  value={}; row={.group="settlements", .current=10, .target=100};
  Observe(row, 1000, 1, &value); assert(!value.complete);
  row.current=9; Observe(row, 1000, 1, &value); assert(value.complete);
  row.current=100; Observe(row, 1000, 1, &value); assert(value.complete);
  // A low balance at reset/startup does not count as trading today.
  row.current=5; Observe(row,2000,1,&value); assert(!value.complete && value.spent==0);
  Observe(row,2000,1,&value); assert(!value.complete);
  row.current=6; Observe(row,2000,1,&value); assert(!value.complete); // Regeneration.
  row.current=4; Observe(row,2000,1,&value); assert(value.complete && value.spent==2);
  auto settlement_saved=value;
  Observe(row,2000,1,&settlement_saved); assert(settlement_saved.complete);
  Observe(row,3000,1,&settlement_saved); assert(!settlement_saved.complete);
  row.current=3;row.target=200;
  Observe(row,3000,1,&settlement_saved);assert(!settlement_saved.complete); // Capacity change is not a trade.
  row.current=2;Observe(row,3000,1,&settlement_saved);assert(settlement_saved.complete);
  value={};row={.group="settlements",.current=0,.target=100};
  Observe(row,4000,1,&value);assert(!value.complete);


  value={}; row={.group="shops", .current=430, .target=430, .refill=215};
  Observe(row, 1000, 1, &value);
  row.current=330; Observe(row, 1000, 1, &value); assert(value.spent==100 && !value.complete);
  row.current=215; Observe(row, 1000, 1, &value); assert(value.spent==215 && value.complete);
  auto restored=value;
  Observe(row, 1000, 1, &restored); assert(restored.spent==215 && restored.complete);
  row.current=430; Observe(row, 2000, 1, &restored); assert(restored.spent==0 && !restored.complete);
  row.current=100; row.target=100; Observe(row, 2000, 1, &restored); assert(restored.spent==0);

  value={}; row={.group="shops", .current=640, .target=960, .refill=320};
  Observe(row, 3000, 1, &value); assert(value.complete && value.spent==0);
  value={}; row={.group="shops", .current=0, .target=430, .refill=215};
  Observe(row, 3000, 1, &value); assert(value.complete);
  row.current=215; Observe(row, 4000, 1, &value); assert(value.complete);
  row.current=430; Observe(row, 5000, 1, &value); assert(!value.complete);
  value={}; row={.group="shops", .current=641, .target=960, .refill=320};
  Observe(row, 3000, 1, &value); assert(!value.complete);
  row.current=640; Observe(row, 3000, 1, &value); assert(value.complete);

  value={}; row={.group="gathering", .current=2, .target=5};
  Observe(row, 1000, 1, &value); assert(!value.eligible);
  row.current=0; Observe(row, 1000, 1, &value); assert(!value.complete && !value.eligible);
  row.current=5; Observe(row, 1000, 1, &value); assert(value.eligible && !value.complete);
  row.current=1; Observe(row, 1000, 1, &value); assert(!value.complete);
  row.current=0; Observe(row, 1000, 1, &value); assert(value.complete);
  row.current=2; Observe(row, 1000, 1, &value); assert(value.complete);
  Observe(row, 2000, 1, &value); assert(!value.eligible && !value.complete);

  value={}; row={.group="harvesting", .current=3, .target=1};
  Observe(row, 1000, 4, &value); assert(!value.complete);
  Observe(row, 1000, 3, &value); assert(value.complete);
  Observe(row, 1000, 4, &value); assert(!value.complete);
  row.state=7; row.current=9; Observe(row, 1000, 4, &value); assert(!value.complete);

  value={}; row={.group="recycling", .current=0, .target=1, .state=5};
  Observe(row, 1000, 1, &value); assert(!value.eligible);
  row.state=4; Observe(row, 1000, 1, &value); assert(value.eligible && !value.complete);
  row.state=5; Observe(row, 1000, 1, &value); assert(value.complete);
  value={}; row={.group="farms", .current=40, .target=100, .state=5};
  Observe(row,1000,1,&value);assert(!value.eligible && !value.complete);
  row.next_time=1000;Observe(row,1000,1,&value);assert(!value.eligible); // Next reset is excluded.
  row.next_time=999;Observe(row,1000,1,&value);assert(value.eligible && !value.complete);
  Observe(row,1000,1,&value);assert(!value.complete); // Growing is not a harvest.
  row.next_time=1100;Observe(row,1000,1,&value);assert(!value.eligible); // Delayed beyond reset.
  row.order=3;Observe(row,1000,1,&value);assert(!value.eligible && !FarmNeedsInteraction(row)); // Active irrigation.
  row.next_time=900;Observe(row,1000,1,&value);assert(value.eligible && !value.complete);
  row.next_time=1100;
  row.state=4;row.order=1;Observe(row,1000,1,&value);assert(value.eligible && !value.complete); // Watering is due even after reset.
  row.next_time=900;Observe(row,1000,1,&value);assert(value.eligible && !value.complete);
  row.state=5;row.order=0;Observe(row,1000,1,&value);assert(!value.complete);
  row.state=4;row.next_time=0;Observe(row,1000,1,&value);assert(value.eligible && !value.complete);
  row.state=6;row.order=2;Observe(row,1000,1,&value);assert(value.eligible && !value.complete); // Cultivation still needs input.
  assert(FarmNeedsInteraction(row) && FarmDailyDue(row,1000));
  row.state=5;row.order=0;row.next_time=3000;Observe(row,1000,1,&value);assert(value.complete);
  row.state=5;row.next_time=3000;Observe(row,1000,1,&value);assert(value.complete);
  Observe(row,2000,1,&value);assert(!value.eligible && !value.complete);
  // Swordmancy counts explicit clears, not consumed/abandoned attempts.
  value={};row={.group="swordmancy",.current=0,.target=2,.refill=1};
  Observe(row,1000,1,&value);assert(!value.complete && value.spent==0);
  row.current=1;Observe(row,1000,1,&value);assert(!value.complete && value.spent==1);
  Observe(row,1000,1,&value);assert(value.spent==1);
  // A restarted collector retains the saved clear and counts the next once.
  row.current=0;Observe(row,1000,1,&value);assert(value.spent==1);
  row.current=1;Observe(row,1000,1,&value);assert(value.complete && value.spent==2);
  row.current=0;Observe(row,2000,1,&value);assert(!value.complete && value.spent==0);
  // Accepting the third depot job is not completion; hand-in still remains.
  value={};row={.group="depots",.id="jobs",.current=3,.target=3,.state=8};
  Observe(row,1000,1,&value);assert(value.eligible && !value.complete);
  row.state=6;Observe(row,1000,1,&value);assert(!value.complete);
  row.state=3;Observe(row,1000,1,&value);assert(value.complete);
  row.state=8;Observe(row,1000,1,&value);assert(!value.complete);
  // The server clock rolls over first; provider counters arrive later.
  for (const char* group : {"daily", "weekly", "harvesting", "credits", "depots"}) {
    value={}; row={.group=group,.id="jobs",.current=100,.target=100,.state=2};
    Observe(row,1000,1,&value); assert(value.complete);
    Observe(row,2000,1,&value); assert(value.complete);
    row.current=0;row.state=0;
    Observe(row,2000,1,&value); assert(!value.complete);
    row.current=100;row.state=2;
    Observe(row,2000,1,&value); assert(value.complete);
  }
  value={};row={.group="shops",.current=640,.target=960,.refill=320};
  Observe(row,1000,1,&value);assert(value.complete);
  Observe(row,2000,1,&value);assert(value.complete && value.spent==0);
  row.current=960;Observe(row,2000,1,&value);assert(!value.complete);
  row.current=640;Observe(row,2000,1,&value);assert(value.complete && value.spent==320);
  // Harvest -> empty soil stays pending until replanted by default.
  value={};row={.group="farms",.target=100,.state=4};
  Observe(row,1000,1,&value);
  row.state=6;row.order=0;Observe(row,1000,1,&value);
  assert(value.eligible && !value.complete && FarmNeedsInteraction(row));
  row.state=5;row.next_time=3000;Observe(row,1000,1,&value);
  assert(value.complete);
  // Opting out completes at harvest and excludes planting, even with an estimate.
  value={};row={.group="farms",.target=100,.state=4};
  Observe(row,1000,1,&value,false,false,false);
  row.state=6;row.next_time=900;Observe(row,1000,1,&value,false,false,false);
  assert(value.complete && !FarmDailyDue(row,1000,false) && !FarmNeedsInteraction(row,false));
  value={};Observe(row,1000,1,&value,false,false,false);assert(!value.eligible);
  // Automatic Wuling watering remains non-actionable after replanting.
  value={};row={.group="farms",.target=100,.state=6};Observe(row,1000,1,&value);
  row.state=5;row.order=3;row.next_time=3000;Observe(row,1000,1,&value);
  assert(value.complete && !FarmNeedsInteraction(row));

  // A second crop due today must not require a second daily harvest.
  value={};row={.group="farms",.target=100,.state=4};Observe(row,1000,1,&value);
  row.state=6;row.order=2;Observe(row,1000,1,&value);assert(!value.complete);
  row.state=4;row.order=1;Observe(row,1000,1,&value);assert(!value.complete);
  row.state=5;row.order=0;row.next_time=900;Observe(row,1000,1,&value);
  assert(value.eligible && value.complete);
  restored=value; // Saved progress survives a collector restart.
  Observe(row,1000,1,&restored);assert(restored.complete);
  row.state=4;Observe(row,1000,1,&restored);assert(restored.complete);
  row.state=6;Observe(row,1000,1,&restored);assert(restored.complete);
  Observe(row,2000,1,&restored);assert(restored.eligible && !restored.complete && restored.spent==0);
  // Replanting an already harvested plot also completes if the next crop is due today.
  value={};row={.group="farms",.target=100,.state=6};Observe(row,1000,1,&value);
  row.state=5;row.next_time=900;Observe(row,1000,1,&value);assert(value.complete);

  // Echoes follows its own cycle, not the weekly routine's reset.
  Snapshot cycle; cycle.server_time=100000; cycle.daily_reset=180000; cycle.weekly_reset=700000;
  row={.group="echoes",.id="echoes:1:2:a",.current=3,.target=3,.state=3,.next_time=150000};
  assert(ResetFor(row,cycle)==150000 && InDeadlineWindow(row,cycle,1,0));
  assert(InDeadlineWindow(row,cycle,0,0,1));
  assert(!InDeadlineWindow(row,cycle,7,60,0));
  cycle.weekly_reset=100001; row.next_time=400000;
  assert(!InDeadlineWindow(row,cycle,7,60,1));
  row.next_time=150000;
  value={};Observe(row,ResetFor(row,cycle),1,&value);assert(value.complete);
  row.next_time=250000;row.current=0;row.state=0;
  Observe(row,ResetFor(row,cycle),1,&value);assert(!value.complete && value.reset==250000);
  row={.group="events",.id="unknown",.state=7,.next_time=250000};
  value={};Observe(row,ResetFor(row,cycle),1,&value);assert(!value.eligible && !value.complete);

  row={.group="events",.id="event",.current=0,.target=1,.state=0,.next_time=150000};
  assert(InDeadlineWindow(row,cycle,0,0,0,1));
  assert(!InDeadlineWindow(row,cycle,7,60,60,0));
  value={};Observe(row,ResetFor(row,cycle),1,&value);assert(!value.complete);
  row.current=1;row.state=2;Observe(row,ResetFor(row,cycle),1,&value);assert(value.complete);
}
