# Shared Unreal Engine CVar editor

The [shared CVar code](../shared/include/rats/cvars/) provides the editor, configuration and clipboard handling for Unreal Engine enhancers. Each enhancer supplies its native console bindings, game-thread callback and restoration logic.

## Integration

Use C++20. Include the Windows, ReShade, ImGui, standard library, [`rats/config.hpp`](development.md#settings) and `rats/cvars/hotkeys.hpp` headers outside the enhancer namespace. Include these fragments once in one translation unit, inside the enhancer namespace, with the required host declarations available before each include:

```cpp
#include <rats/cvars/settings.inl>
#include <rats/cvars/config.inl>
#include <rats/cvars/hotkey_widgets.inl>
#include <rats/cvars/share.inl>
#include <rats/cvars/editor.inl>
```

The host supplies:

- **State:** `console::Kind`, `kCVarWaitingStatus`, `graphics_controls`, `kConsoleGraphicsControlBase`, and the recursive `probe::callback_mutex` shared with the backend.
- **Identity and adapters:** `kConfigSection`, `kCVarSharePrefix`, `kCVarShareName`, the `hotkeys` alias to `rats::cvars::hotkeys`, and `i18n::Tr`, `Label` and `Items`.
- **Control callbacks** include `ApplyGraphicsControl(size_t, bool save_cvars = true)`, `ResetGraphicsControl(size_t)` and `SetControlHotkey(int, uint32_t)`. Defer `SaveCVars()` when `save_cvars` is false so a shared shortcut saves the batch once.
- **Hotkeys** use `GameHotkeys()` to return built-in action IDs, chords and labels for conflict checks. Call `PollHotkeyCapture(runtime)` while the overlay is open. Rebuild `hotkeys::Shortcuts` with `Add(chord)` for active bindings after loading settings or closing the overlay. Pass the result of `shortcuts.Pressed(runtime)` to `ToggleGraphicsHotkeys` and your own actions.
- **Presets** use `DrawCVarPresets(std::string*)` and `DrawPresetDescription(size_t)`. Preset collections and storage stay in the enhancer.

Call `LoadCVars()` during initialization under the callback mutex. Call `DrawCVarEditor(search)` from the host page callback. It returns `true` when the game thread has pending work. The host owns page registration, runtime status, resizing/scrolling and hotkey polling.

Each setup supports 4,096 custom CVars, including linked members. Reserved controls and pending restorations do not count toward this limit. A deleted override retains its binding until restoration finishes. Clipboard imports and personal presets have a separate 128 MiB limit.

Keep configuration sections and clipboard prefixes stable. Native pointers and restoration snapshots remain session-local.

## Native backend

Process queued reads and writes on the game's verified engine callback. Resolve names and types, then publish current values, descriptions and status under the same mutex.

Capture the original value and Unreal SetBy priority before taking ownership. Verify writes by native readback and restore both value and priority when disabling or removing an override. Preserve newer state written by the game instead of restoring over it. Priority flags and history handling must match the game's engine build.

Keep entries alive until restoration completes, and refresh bindings when native objects change. Reset uses the session baseline; disabling releases the override. These operations belong to the backend, not the shared menu.
