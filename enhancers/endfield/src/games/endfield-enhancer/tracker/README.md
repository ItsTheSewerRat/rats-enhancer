# Activity Record

**Activity Record > Activity Record** controls the floating HUD. Turning it off stops collection by default. Enable **Track While Off**
to continue collecting with the HUD disabled. **Pause When Dailies Are Done**
finishes visible completion effects, closes the HUD, and stops activity collection
until daily reset. While paused, only an account/reset check runs every 30 seconds.
New activities becoming due later that day are not detected until reset; disable
the pause option to resume immediately. Both options are off by default. An optional
Toggle Activity Record binding is under **Shortcuts > UI Shortcuts**.

The HUD is a fixed native Unity panel using the game's loaded font and material.
Timers and Daily/Weekly/Protocol Pass totals stay fixed above a scrollable activity
list with faded edges. A top inset keeps the first line clear of the fade at rest.
Hover scrolling requires a visible cursor and consumes the
camera zoom input over the panel. Native menu visibility and fades are respected.
After native screens, fades or cursor hiding, hover reveal requires leaving the
tracker rectangle and entering it again during gameplay. A cursor left over the
panel cannot reveal it on return; the separate menu-return reveal option is unchanged.
Dragging does not reposition the panel or scroll its content; release the left
mouse button to scroll with the wheel.
No font assets are redistributed.

## Click navigation

With the cursor visible, click a category heading or an activity name to open its
native screen. The fixed Daily, Weekly, and Protocol Pass headings also respond.
Click individual location entries with Show Details enabled to select that exact
location; category headings open the related overview or current map.
Links, including Skip today, turn yellow and underline on hover. Pressing turns
them white, with a brief white flash after a click; moving away restores their
original appearance without changing wrapping or scroll position.

| Entry | Destination |
| --- | --- |
| Daily / daily missions | Adventure Book, Daily tab |
| Weekly / weekly missions | The corresponding Weekly Routine activity |
| Protocol Pass | Pass overview; mission groups open Tasks with the matching mission section selected |
| Sanity | Adventure Book, Index tab |
| Weekly Sanity Boosters | Sanity recovery window |
| Gathering node | Map focused on that node |
| Recycling station | Map focused on that station |
| Eco-Farm plot | Map focused on that plot's live factory marker |
| Settlement / Elastic Goods | Matching region's settlement or trade screen |
| Depot / jobs | Regional depot screen |
| Daily Credits | Credit Store |
| Archery Range | Range map marker by default; optional daily training menu |
| Environment Monitoring | Heading opens monitoring menu; unaccepted missions open their station page; accepted missions open their map position |
| Manufacturing Cabins / Reception Room / Growth Chamber | Dijiang Control Center |
| Trial of Swordmancy | Map focused on the trial marker |
| Daily Harvesting / Muck Collection | Display only; no click action |

Swordmancy and recycling resolve their markers through `GetMapMarkInstId`, whose
Lua return values are `(success, markerId)`. Only a successful, nonempty marker
is passed to the Map phase with its runtime level; neither route opens the local
interaction menu. Navigation tests model this two-value contract.

Navigation uses native phase availability checks and never collects, claims,
purchases, or teleports automatically. Missing/stale map targets are refused rather
than silently selecting another node. Clicks require a visible cursor, an unfaded
HUD, and press/release on the same visible link. Dragging, scrolling, account
changes, or a daily reset cancel the press. Existing Skip Today links retain their
original behavior.
Clicks and scrolling also require visible, interactive parent CanvasGroups and
the gameplay phase on top. Hiding the HUD cancels an in-progress click.

Offline checks: `tests/tracker/tracker_navigation.py` and `tracker_hud.py` under the
addon directory. In game, verify each target from multiple regions, opening and
closing native screens, clicking menu items over the hidden tracker, hiding it
between press and release, header clicks, clipped rows, dragging/scrolling, and
existing Skip Today behavior. In-game acceptance remains pending.

## Configuration

**Environment Monitoring** shows each unlocked Wuling Outpost's unfinished
remaining mission count, number available to accept, mission names, and the native timer
until the next mission spawns. The timer is suppressed while all slots contain
unfinished missions. **Counts as daily** selects **One mission available**
(default) or **All slots available**. The full-slots threshold uses missions
available to accept, and stays due after accepting them. Completion requires
clearing all outstanding missions, not merely accepting them; it remains saved
for that server day. The threshold and completion reset with the daily reset.
Monitoring stays visible while not due so its spawn timer can still be checked;
Hide When Complete applies after completion.

Mission links validate the current Outpost/task state, track the accepted mission,
and wait for the native tracking-ready event before opening its exact map target
directly, without the Mission panel. This changes the tracked mission. Unaccepted
missions open their station page instead. The heading opens the monitoring menu.
Clicking does not accept missions or teleport. Polling reads mission configuration
and states without modifying the shared mission-ID list used by native Accept buttons.
Pending map jumps
expire after ten seconds and are cancelled by another tracker navigation.

Archery Range shows **Daily Training**, with **Highest Tier: x / 3 stars**
for the highest unlocked tier. The native tier offset removes lower-tier stars;
earning all stars there completes the daily. **Click destination** defaults to
the range's map marker, with the daily training menu as an option.

Daily Activity includes points from completed, unclaimed daily missions. At the
100-point target it shows **Claim** and remains incomplete until the final daily
activation reward is claimed.

Eco-Farm harvest estimates use the live plot timer when available and the saved
`growTime`/`recordTime` server milliseconds otherwise, matching native
`GrowOperationProgress`. Remaining growth phases are included; player-dependent
watering and cultivation can delay the estimate. Plots requiring watering, cultivation or harvesting appear in Dailies regardless
of the harvest date. Otherwise, only plots estimated to be ready strictly before
the next daily reset appear. Manual work appears above growing plots.
Automated irrigation (`WaterGun` behavior or `isWaterGunWorking`, including Wuling)
shows as Auto-Watering and follows the harvest deadline, not the manual-work rule.
Growing plots appear below other tracked daily activities. Activities excluded
from daily tracking, and weeklies/pass entries outside their promotion window, follow tracked dailies;
per-item tracking overrides are respected. Completion
requires resolving manual work with no further harvest due before reset. Growing
alone does not complete it, and manual work after harvesting stays visible.
Manufacturing Cabins tracks each manufacturing cabin's uncollected output and next
production timer; an observed output decrease completes its daily collection.
An empty cabin on first observation is not assumed collected.

Reception Room shows available clue types, exchange readiness, and the active
exchange countdown. An exchange underway satisfies the daily entry; collecting
a ready exchange also completes it when observed. Hide When Complete hides the
completed entry, including its timer; disable it to keep the countdown visible.
**Skip today** is available when clue types are
missing, with Undo skip in settings; it changes only the local tracker and resets
at the next daily reset.

Growth Chamber groups slots with the same crop, state, harvest timestamp and
daily status within a chamber, showing their count (for example, `Crop x4`)
instead of slot numbers. Different crops or timers remain separate. Individual
slot identities and preferences still control daily tracking. The HUD shows
growing/paused/collectable state and estimated harvest time using the game's
production rate. A slot contributes
to today's category when ready or expected before the next server reset. Later
harvests remain visible as information without adding a daily obligation. Empty
slots are hidden. A ready-to-empty/growing transition completes that slot for the
day; cancelling an unfinished crop does not. Growing timers remain visible after
completion. Cabin and growth collections made before observation cannot be
reconstructed; saved completion survives restarts within the same day. Friend
Dijiang visits do not overwrite own-room progress.

- Tracking controls inclusion in completion totals; Hide independently controls
  visibility. Global/category/region Tracking controls change item flags directly,
  allowing subsequent individual overrides. They do not act as parent gates.
- Regions can be edited across all sections or within a section, with separate
  Tracking and Hide controls. Filter Hidden and Untracked Regions removes settings
  entries when every item in that section/region has both flags; controls remain
  accessible to restore them. Disable the filter to inspect all entries.
- Show Details is available for meaningful mission/location/plot lists. Global
  and category controls bulk-set item detail choices. Swordmancy, Daily Credits,
  Daily Harvesting and Sanity always use their standard displays. Weekly and
  Protocol Pass mission expansion follows the category Show Details switch or
  the enabled deadline-expansion window, ignoring old individual detail overrides.
  Protocol Pass uses a new explicit category preference, initially off, because
  older builds inherited global details without exposing its category checkbox.
- Hide When Complete defaults to on. Hidden completions still count. Every due
  daily category contributes one daily activity; all tracked due items must finish.
- Gathering nodes marked Not Due are hidden from the HUD. When no gathering
  nodes remain visible, the category heading is hidden too. Collection continues
  in the background so newly due nodes reappear automatically.
- Muck's configurable goal is beside its entry in Daily Harvesting. Elastic Goods
  supports counting a region only after its allowance reaches cap and a per-day
  Skip action in settings and on the HUD.
- UI > Auto-Hide > Activity Record provides combat, AIC HUD mode, Dijiang,
  non-overworld, daily completion and idle hiding, plus hover/progress/menu-return
  reveal options. Leaving a hiding condition starts a visible interval. AIC mode
  uses Utils.isInFactoryMode(), not a factory-area test. The reusable settings
  editor accepts per-element storage sections; existing tracker keys are retained.

## Coverage and completion

| Category | Progress and completion |
| --- | --- |
| Daily | Daily Activity points; optional unfinished mission details |
| Weekly | Weekly Routine points and optional unfinished missions; header counts reward milestones (e.g. 6 points = 3/5) |
| Weekly Sanity Boosters | Remaining limited doses expiring before the next weekly reset; longer-lived and permanent items excluded |
| Sanity | Current/cap and time until full; daily completion latches after observing below 80 |
| Protocol Pass | Level/cap, outstanding reward claims including limitless repeats, mission progress and optional deadline promotion |
| Depot Jobs and Deliveries | Daily acceptance and delivery completion goals |
| Settlement Trades | Funds/cap and cap timer; observed sale leaving below 10% triggers daily completion |
| Elastic Goods | Regional purchase allowance/cap and live refill timer; daily refill consumed, allowance empty, or room for the next refill |
| Recycling Stations | Ready stations become cooling down after collection |
| Rare Gathering Nodes | Due after observing full capacity; complete after fully collecting that node |
| Eco-Farms | Regional plot numbers, tending state and total estimated time until harvest; only harvests due before reset count; completed after collection |
| Daily Credits | Daily reward claimed |
| Daily Harvesting | Server Muck interaction count reaches the configured goal |
| Trial of Swordmancy | Successful trial clears reach the daily goal; abandoning does not count |
| Archery Range | Daily stars for the current unlocked level |
| Environment Monitoring | One available mission or all slots available; clear all outstanding missions after becoming due |
| Manufacturing Cabins | One observed output collection per manufacturing cabin each day |
| Reception Room | Active exchange, observed reward collection, or local Skip today |
| Growth Chamber | Harvest and replant; empty boxes need planting, and another harvest due before reset keeps the slot pending |

Completion is saved per hashed account identity and server reset deadline. It
survives restarts within the same period. The next server reset clears completion,
including when the game was closed at reset. Settlement funds already below 10%
do not automatically complete the new day: another observed sale is required.
Daily/Weekly countdowns use native server refresh functions. Version uses the
active Protocol Pass season's close time. Unavailable data is not treated as done.

Observation-based actions before the addon first sees their state cannot always
be reconstructed. Harvest estimates exclude future watering/cultivation delays.
No speculative Elastic Goods best-buy or price-tier recommendation is included.
Etchspace is not tracked.

## Implementation and validation

The existing validated LuaManager tick bridge reads live game state on the game
thread. Providers run incrementally across successive ticks; only complete fresh
packets publish. Account/reset changes or collection exceeding two seconds reject
that packet. Game objects never cross into background workers.

Gathering metadata is cached, with dictionary/count invalidation and a rotating
catalog refresh for same-count changes. HUD updates run on separate ticks from
collection, reuse compiled Lua and skip unchanged text/layout writes. Measurements
reduced steady HUD bridge updates from approximately 4.7-5.1 ms to 0.75-1.19 ms;
scan slices averaged 0.8-0.9 ms. The user confirmed smoother gameplay. Diagnostic
UI and periodic timing logs were subsequently removed.

Build the `endfield-enhancer` target in Release. Artifact:
`build/Release/renodx-endfield-enhancer.addon64`. Back up the installed addon before
replacement; a running game needs a restart to load the replacement.

Regression coverage lives in `../tests/tracker/tracker_{model,progress,preferences,format}.cpp`
and `../tests/tracker/tracker_{script,hud}.py` (Python requires lupa). The collector suite has
26 tests and the HUD suite 22, including lifecycle, visible-cursor input, cached
layout, reset reveal and AIC-mode fade behavior. Release builds passed. Earlier
tracker behavior and performance were verified in-game; latest presentation and
menu refinements still require visual confirmation after restart.

Manual checks: toggle global Tracking off then one item on; exercise regional
Hide independently of counts; restore filtered entries; change Muck's goal;
verify reset latches, Protocol Pass repeat display, inline Skip, scroll isolation,
menu fades and AIC mode entry/exit. Inspect the Daily completion overview when a
count needs explanation. Test new account/session data without retaining stale rows.
For Dijiang, collect and replant a ready slot, cancel an unfinished crop, pause
production, and compare a harvest before versus after reset. Verify cabin daily
completion stays latched after production resumes, Reception skip/undo and reset,
the exchange countdown, friend-visit isolation, and Archery's unlocked star target.
For Environment Monitoring, verify partial/full slots under both daily modes,
acceptance without completion, completion followed by refresh/reset, the next
spawn timer, and each mission's map position in Wuling. With tracking enabled,
leave a station menu open through several polls, then accept a mission. Verify
the heading opens the menu, unaccepted missions open their station page, and
accepted missions open their map location.

Integration into `endfield-enhancer` preserves the existing ReShade settings UI.
The reusable menu and wheel modules are available under `src/games/endfield-enhancer/ui/native_menu/`
but are not installed or populated automatically. The Enhancer custom settings
menu, its shortcut, branding assets and wheel launcher are not included.
The tracker empty-state message distinguishes hidden unfinished activities,
unavailable data, no activities due and completed activities.

## Compact layout and activity effects

**Compact Mode** tightens line and section spacing and removes Daily Pending
lines while preserving timers, completion labels and Skip today actions.
**Activity animations** enables a queued gold slide-in for newly due dailies and
a green lift-to-top completion card. A completed card holds briefly, then fades
out; the saved Hide when complete setting still governs the ordinary list.
The completion card starts at the old visible row position, or the viewport edge
when that row is offscreen. It never captures clicks.

Reappear on progress change keeps the HUD visible throughout queued animations,
including the final daily before Hide when all dailies complete takes effect.
Native menus, cutscenes and configured hide conditions pause the presentation.
With progress reveal disabled, effects wait until the HUD is otherwise visible.
Initial snapshots, reloads and account/reset changes do not celebrate existing
progress. Multiple updates queue rather than overlapping.

## Deadline promotion

Weekly and Protocol Pass each have **Days before deadline as daily (0 disables)**
and **Show Details Near Deadline** settings. Both default to one day
and expanded details. Weekly uses the weekly reset; Protocol Pass mission groups
use their native expiration when available, otherwise the season end. Pass reward
claims use the season end. Locked or invisible missions and unowned reward tracks
are excluded. Promotion temporarily overrides ordinary daily-count exclusion.

An unfinished entry entering the window moves above untracked activities, counts
in the daily total and participates in activity animations. Its completion stays
counted for that server day; initially completed entries are not added. Settings,
account, daily reset and each native period remain separate. Weeklies also retain
their weekly total. Protocol Pass level/XP progression never becomes a daily.

Pass missions stay incomplete until their task rewards are claimed. **Claim
Rewards** reports remaining reward bundles across owned tracks, including the
number of limitless claims after subtracting `recurringTimes` already collected.
These are claimable rewards, not the sum of individual item quantities.

Mission detail rows use indented titles with a separate muted progress line in
normal mode. Compact Mode uses a smaller inline, nonbreaking progress badge.
Claimable task rewards use a yellow CLAIM badge. Protocol Pass reward totals
have a separate header line, with reserved height for every header line.

The Weekly header counts routine reward milestones plus each other eligible tracked
weekly activity. Expiring Sanity Boosters contribute one activity until all are used,
then remain completed for the week; boosters not expiring this week do not count.

Check pause behavior by completing the last daily with progress reveal enabled:
the completion animation should finish before the HUD closes. Turn the record off
and verify snapshot sampling stops; enable background tracking to opt back in.

Settings help appears in short option tooltips; completion diagnostics are collapsed
under **Completion Debug**. Hover Tracking and deadline options for their rules.

Grouped Tracking and Hide controls bulk-edit their objectives and defaults for
new objectives. Individual changes remain independent afterward. Section Hide
shows checked only when all objectives are hidden; existing hidden sections are
migrated to individual Hide flags. Verify by hiding a section, unhiding one
objective, then repeating with region controls and Tracking.

HUD Opacity controls the darkest part of the background: 100% makes that part
solid while preserving the left-to-right gradient. Native UI and auto-hide fades still apply.

**Fade Width** sets how much of the background fades toward the right edge:
0% disables the broad fade, 50% keeps the left half solid, and 100% fades across
the full width (default). Opacity and text scale are independent.
All three sliders use the standard circular-arrow reset control.

Activity effects wait for a fully visible panel and retain their queue through
loading-screen HUD teardown/recreation. Interrupted effects restart on the rebuilt
panel; account/reset changes or explicitly disabling the record clear them.
Check by completing an activity during an instance transition, then returning to
gameplay: the effect should still play and progress reveal should stay until it ends.

Completion cards identify depot objectives as **Depot Job: <location>**.
Update cards describe observed actions or changed counters instead of repeating
the category name. Swordmancy listens for `ON_SIMULATION_TRAINING_GIVE_UP` and
shows **Trial Abandoned**, including free abandons and the final daily attempt.
Successful `ON_SIMULATION_TRAINING_BATTLE_COMPLETE` notifications advance a saved,
account/reset-scoped clear total. The effect says **Swordmancy Trial Cleared: x / goal**.
Consumed attempts never seed this total, since they can include abandoned runs.
Previously observed clears survive restart; clears before this tracking was
enabled cannot be reconstructed from the attempt counter. Growth cancellation and
skipping use explicit descriptions; ordinary status changes use **Activity
Updated** instead of implying positive progress. Where a snapshot only proves a
counter change, the card names that counter rather than guessing its cause.

Completed Growth Chamber rows honor **Hide Completed** even while the next crop
is growing. Disable that option to retain their timers. `tests/tracker/tracker_restore.cpp`
checks the actual saved-clear restore path, daily rollover, and completed-row visibility
with a mock ReShade configuration host. Compile it using the include/link options
for `tests/compatibility/lua_runtime_test.cpp` in `tests/README.md`.
The **Daily Deliveries** counter shows successful hand-ins out of the daily goal,
plus the active own or remote delivery stage:
**Pick Up Package**, **Delivering**, or **Expired**. Accepting the third job does
not complete the daily while that job is unfinished. Acceptance never advances the delivered count after sampling starts. A successful
hand-in advances it; own deliveries count too. On starting tracking, the native
used quota seeds earlier progress after excluding the unfinished remote package.
The game does not expose a separate history of earlier failed deliveries.
Successful hand-ins also retain the game's `ON_FINISH_DOMAIN_DEPOT_DELIVER`
notification and play **Delivery Complete** even if polling sees unchanged
counters or an already-complete objective. Failed/other-player notifications do
not create this effect. The listener is removed when tracking stops or pauses,
and replaced on account/reset changes. Delivery stages and notifications both
participate in reappear-on-progress detection.
For runtime validation, accept, pick up, and finish a job with animations enabled;
repeat for the third job and check that completion occurs after hand-in. An own
depot package also shows its delivery stage in Daily Deliveries.
Their starting position uses the visible objective link, then the category heading.
If neither is visible, the card appears at the top without an invented upward slide.

Completion effects retain the objective name and displayed link from before the
action, so harvesting/replanting cannot replace the completed crop name. Growth
slots sharing a displayed row merge into one effect per update with the completed
count; different crop/timer groups remain separate. Location-based cards include
the activity type (for example, Settlement Trade or Elastic Goods).

Activity effects stay at the objective row (or below its category heading) without
moving/shrinking the viewport. Completed rows remain displayed until the queued
effects finish, then the list refreshes. Verify both compact and normal layouts.

Updated categories temporarily appear first while their effect plays. After the
card fades out, normal ordering returns without a downward slide. Enable
**Keep Active Category at Top** (on by default) to retain that order while working through a
category. Meaningful progress changes also trigger updates; countdowns and passive
farm growth percentages do not. Completed hidden categories still clear normally.

When an update promotes a category while scrolled down, the scroll and category
meet, then travel upward together while the effect plays once visible. Disable Keep Active Category at Top to restore
the original category order and scroll position after the effect fades.

Effects use Endfield-style charcoal, white and signal yellow, with a thin scan
line and restrained movement. The old green glow and scale bounce are removed.
Verify coordinated movement with the updated category both above and below the
current viewport; the category is clipped to the scrolling area during travel.

Moving categories render a single visible copy. The original keeps its layout
with nested color/alpha overrides removed inside a transparent placeholder; text
meshes refresh at handoff, and canceled/reset transitions hide the floating copy.
Verify nested colored rows during movement and interrupt an effect mid-scroll.

**Eco-Farms > Count Replanting as Daily** defaults on. Harvesting transitions
directly to Needs Planting; the daily remains pending through planting/manual
watering until no further work or harvest is due before reset. Automated Wuling
watering does not count as manual work. With the option off, planting rows are
hidden and harvesting can complete the daily without replanting.

Eco-Farm estimates waiting for cultivation, planting, or watering use the sampled
growth duration rather than a running clock. The countdown starts during actual
growth, avoiding the 12h 00m / 11h 59m oscillation on each refresh.

## Dynamic timed activities

Echoes of War has its own category with the current cycle name and native deadline.
Each fight is listed separately with its stars and counts as a weekly activity.
Its reset, deadline promotion, and completion use that deadline rather than the
Weekly Routine reset. The daily world quest appears in the Daily category;
active missions whose localized name starts with `Daily:` (or Chinese `日常：` /
`每日：`) are detected. Completed entries are restricted to the current server day
using their acceptance timestamp. Other client languages need their native prefix
added; no exposed server-selected daily mission ID was found.

Events are discovered from unlocked timed activities, without hardcoded event IDs.
Enable **Show Details** in the Events category or on individual events to display
common conditional tasks (including unclaimed rewards), the configured normal and
trimmed medal, and sold-out limited shop goods / total limited goods. Unlimited
exchanges are excluded; locked limited goods remain in the denominator. The timer
remains available for event types without these configurations. Custom event
mechanics are not inferred as complete; the native receiveAllReward flag determines event completion. Events enter daily
totals only within their configured Daily Before Deadline window (default off). A failed component shows Progress unavailable without
suppressing the other components. No rewards are claimed and no items purchased.

Daily quest links open the mission page with that mission selected; event links
open their Activity Center entry; Echoes links open its native overview. Existing
Track While Off, visibility, sampling, and Pause When Done settings still apply.
With Pause When Done enabled, newly available events are not sampled until tracking
resumes. Runtime checks: compare timers with native pages, complete and claim an
event task, check normal/trimmed medals separately, buy out a finite shop, and verify
expiry and the next Echoes cycle after a server refresh. Offline tests do not
establish live-game API or layout acceptance.

Echoes uses its own `Daily Before Cycle End` setting (`EchoesDailyDays`, default 1).
Promotion compares the current cycle deadline with server time; Weekly Routine
and Protocol Pass deadlines/settings do not affect that window.

Events use the same receiveAllReward flag as the native All Claimed banner.
Hide When Complete hides each claimed event and claimed task detail; unclaimed
rewards remain pending. Empty optional medal IDs do not produce an error.
Component errors include their source and native diagnostic. Trial task rows use
the runtime task dictionary, retaining locked and zero-progress objectives.

Event providers are selected by available configuration and runtime data, never
by event names, panel names, or individual medal IDs. Common medal associations
are merged with valid achievement IDs captured by loaded controller OnCreate /
OnShow closures (bounded, read-only inspection; nested wrapper functions included).
Controllers must be loaded by the game first. Inline constants, inaccessible
native implementations, and unexposed metadata cannot be inferred; opening the
native event page may be required. This is not a guarantee of every future schema.
Production/shop deadlines apply to every event with limited-formula configuration.
Shared task, shop, claimed-reward and deadline logic applies to new event IDs.
