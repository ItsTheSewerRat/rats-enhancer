# Native menu framework

`../native_menu.hpp` is a C++20 menu model with no game, Unity, Windows or ReShade
dependency. `endfield.hpp` is its Endfield Lua/Unity renderer, and
`endfield_wheel.hpp` is the standalone native tool-wheel extension framework.
Both are opt-in: neither installs a menu, adds wheel entries, nor changes the
Enhancer's existing settings UI. Photo Tools is an inert usage example.

The backend deliberately retains the existing fullscreen native settings layout.
It requires Endfield's `GameSetting` prefab, `TemporaryEmptyFreezeWorld`, UIManager,
UIUtils, input APIs, TMP and Lua update loop. Another game needs its own renderer
and transport adapter; including this backend does not add support for other games.

## Define a menu

See [examples/photo_menu.hpp](examples/photo_menu.hpp) and
[examples/photo_menu.lua](examples/photo_menu.lua). A minimal model is:

```cpp
renodx::mods::native_menu::Menu menu({"Photo", "About"});
photo_menu_example::Settings values;
photo_menu_example::Build(&menu, &values);
```

The Lua definition supplies a unique instance ID, title and matching page IDs.
Execute `renodx::mods::native_menu::endfield::kScript` in the game's Lua environment
once, then execute the definition. Multiple instances have independent state;
the Endfield backend allows only one to own the native modal host at a time.

`BeginRows()` starts a complete snapshot and removes old callbacks. `Add(Row)`
registers controls for the selected page, creates section headers, applies search,
and serializes display data. Rebuild from live settings so visibility, enabled
state and values stay current. Stable row IDs must be unique within their page;
duplicate IDs and invalid schemas throw `std::invalid_argument`.

| Row kind | Purpose | Callback |
| --- | --- | --- |
| `text` | Label and optional value/information card | None |
| `toggle` | Boolean switch | `set(double)`, zero or one |
| `number` | Slider and editable numeric field | `set(double)` |
| `choice` | Dropdown using `options` | `set(double)`, integer option index |
| `action` | Action button | `OnAction(id, callback)`, receives `"1"` |
| `key` | Key capture button | `OnAction`, receives `"capture"`; host owns capture |
| Custom name | Extension-owned action button | Lua `s.actions[kind]` |

Numeric rows specify `min`, `max`, `step`, `value` and formatted `display`.
Set `reset=true` and `default_value` to enable reset, or register `OnReset` after
`Add` for a custom reset action. Section names create collapsible groups;
`initially_expanded` applies only when first encountered. `auxiliary=true` marks
rows consumed by an extension popup rather than the main list. They bypass search
and section collapse. Optional `tip` is transported for backend use; the current
Endfield renderer does not display tooltips.

Callback captures must remain valid until the next `BeginRows()` or model
destruction. Setters own persistence and side effects. Callbacks run on the C++
adapter's dispatch thread, never directly from Lua. Do not mutate the menu's
registries from a callback; change application state and rebuild afterward.
`Menu` is not thread-safe: keep it on one thread and transport immutable strings
across thread boundaries.

## Transport contract

1. Send `menu.Rows()` as a Lua table in `instance.apply({rows=..., toggle=..., ack=...})`.
2. `apply` returns `(true, error, payload)`. The payload begins with `1`/`0` for
   visibility, followed by sequenced edit lines. Pass it to `menu.Dispatch(payload)`.
3. Rebuild rows after events or application changes and send
   `menu.acknowledged_edit` as `ack`. Replays are ignored. Lua retains pending edits
   until acknowledgement so stale snapshots cannot overwrite in-flight input.
4. Increment `toggle` to open/close. Optional incrementing `back` handles Back;
   `capturing=true` prevents Escape from closing during host-side key capture.
5. Send `apply` at least once every three seconds while the integration is alive.
   A missed heartbeat closes the owned modal and restores input ownership.
6. Call `instance.destroy()` on the game/Lua thread to remove its update callback,
   close the modal, release assets and unregister the instance. Recreate/reset the
   C++ model too when recreating Lua so edit sequence numbers begin together.

Rows use hex-encoded UTF-8 text and IDs; the C++ serializer handles this. Callers
use plain IDs with `OnAction`/`OnReset`; extensions use the already encoded
`row.id` with `ui.emit`. Numeric formatting is locale-independent. Invalid values,
unknown pages, replayed events and callbacks from removed/disabled controls cannot
mutate settings. Reset All operates on the selected page's registered resetters,
including rows hidden by search or collapsed sections.

## Customize the Endfield renderer

`Create(config)` accepts `id`, `title`, `pages` and these optional fields:

- Each page can specify a native `settingTabTable` key in `nativeIcon`, or a
  `sprite(instance)` callback. Pages without icons still render.
- `logo` selects an optional image from the instance's texture array.
- `loadAssets(instance)` builds sprites after optional base64 PNG `spec.assets`
  load. `releaseAssets(instance)` releases those sprites during destruction.
  Plain controls work without an asset package.
- `install(instance, ui)` attaches custom controls and game integration. It runs
  once before the update callback is registered. `ui` provides `rect`, `image`,
  `text`, `button`, `menuSurface`, `menuButton`, and `emit` primitives.

Extensions can assign `s.actions[kind](control)`, `s.beforeRender()`,
`s.afterRender()`, `s.closePopup()` (returns whether Back was consumed),
`s.onTick()` and `s.onSuspend()`. `closePopup` must be idempotent; it is also used
for rebuild and close. `onSuspend` restores any input or native UI ownership when
the heartbeat expires, an update fails, or the instance is destroyed.

The Enhancer-specific Regions popup, branding atlas, custom settings definition,
and menu launcher are intentionally excluded. Consumers provide their own
extensions and assets.

## Standalone Endfield wheel

Execute `renodx::mods::native_menu::endfield_wheel::kScript`, then explicitly
create one controller for the game's native wheel:

```lua
local wheel = RenoDXEndfieldWheel.Create({
    id = '__MyWheel',
    arrowSprite = myArrowSprite,
    suspended = function() return myMenu and myMenu.open end,
    pages = {
        {id = 'tools', label = 'Select Tool', native = true},
        {id = 'actions', label = 'Select Action', entries = {
            {id = 'example', slot = 1, label = 'Example action',
             icon = function() return myActionSprite end,
             action = function() enqueueMyAction() end},
        }},
    },
})
```

When `arrowSprite` is omitted, navigation uses geometric chevrons with the same
hover and press feedback; a supplied sprite is used unchanged.

At most one page may be native, in any position; custom pages reuse native slots numbered clockwise
from the top. Entries accept an optional `available()` predicate. Actions are
called only after the selector closes. `suspended()` restores native ownership
while another UI needs it. Call `wheel.keepAlive()` at least once every three
seconds from the host, and `wheel.destroy()` before detaching the integration.
The watchdog and cleanup restore borrowed icons, rings, bindings and native ticks.
Only one controller should own a game's native wheel at a time. Read `wheel.error`
for callback/discovery failures. Callers own and release supplied sprites after
controller destruction. This module does not depend on a custom settings menu,
tracker, branded assets, or the menu model.

Entries may provide `enabled()` independently of `available()`: unavailable entries
are omitted, while disabled entries stay visible and dimmed but cannot execute.
`label` may be a function for live native names/status. Action callbacks must still
recheck their own preconditions after the selector's closing animation.

While a custom page borrows selector widgets, reversible HyperLua method wrappers
defer only that panel's native selector refresh, hover, and temporary-slot effects.
Native ability data/events continue normally. Returning to Tools rebuilds cells and
decorations from the latest native data, including changes received while away.
Temporary-slot loops are stopped and custom icon groups use the normal tint.
Foreground and shadow images retain their separate authored colors. Water/gas
refill badges are hidden on custom pages, including after native proximity
updates; the same native refresh still updates the regular HUD tool.
Wrappers are released on wheel teardown and are never restored over another owner.
Test native tool unlock/use/temporary-ability changes on a custom page, including
unused slots, then return to Tools and verify its icons and gold effects are current.

`unity.hpp` supplies the shared UI primitives and button feedback used by both
native renderers. The composed C++ `kScript` strings include that dependency;
raw Lua consumers must execute the Unity helpers first.

## Validation

Run the existing Lua suite (requires its installed `lupa` dependency):

```powershell
C:/Python313/python.exe src/games/endfield-enhancer/tests/native_menu/backend.py
C:/Python313/python.exe src/games/endfield-enhancer/tests/native_menu/wheel.py
```

Compile and run `../../tests/native_menu/model.cpp` with a C++20 compiler, with assertions enabled.
It exercises the actual Photo Tools definition, multiple instances, replay
handling, validation, search, sections, resets, disabled/removed controls and
safe text serialization. The Lua suite covers independent menus, custom controls,
modal ownership and cleanup. The standalone wheel suite covers navigation, hover,
release/cancel, animation ownership, ring/icon restoration, watchdog and teardown.

The standalone C++ model test also compiles the composed renderer headers. Build
the tracker integration with the existing `endfield-enhancer` Release target.
In-game acceptance remains necessary for prefab rendering, scroll clipping,
slider/numeric input, dropdowns, tool-wheel input, close/reopen and
restoration after a missed heartbeat. Tests use a Unity facade and do not prove
those visual behaviors.
