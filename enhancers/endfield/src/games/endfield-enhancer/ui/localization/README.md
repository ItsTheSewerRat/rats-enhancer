# Enhancer translations

Open the **System** page and use **Language / EN / ZH**, above **Runtime
Information**, to select English or Simplified Chinese. Clear the search box to
show the page controls. The selection is saved as `Language` under
`[endfield-enhancer]` in ReShade.ini (`0` English, `1` Simplified Chinese).

The catalog covers Enhancer settings, tooltips, shortcuts, runtime and compatibility
messages, Activity Tracker controls and diagnostics, the native Activity Record HUD
and its animations, and utility wheel labels. Open native HUD and wheel text updates
on the next refresh. Switching languages preserves settings, bindings, widget IDs,
and tracking observations; old-language transient animations are cleared without
replaying progress. Search accepts English and translated text and original keys.
Game-provided names, external error details, and the game's own menus retain their
original text. Chinese wording is a first pass for native-speaker review.

## Fonts

ReShade owns the overlay font atlas. Use a Chinese-capable **Global font** in
ReShade Settings, such as `C:\Windows\Fonts\msyh.ttc` when installed. The Enhancer
shows an English hint if the current font lacks a representative Chinese glyph.
The selector retains its English label for recovery. The native HUD and wheel
inherit the game's fonts and fallbacks. Verify both surfaces in the game; the
addon does not replace either font system.

## Review or add a language

1. Edit `zh-CN.json` as UTF-8. English source text is the key; its value is the
   translation. `en.json` lists extracted source messages and
   `sources.generated.json` gives file and line references for review context.
2. Preserve printf placeholders (`%s`, `%d`, `%.0f`, etc.) in their original order
   and types. Numbered fields (`{0}`, `{1}`) may be reordered but must all remain.
   Preserve rich-text tags, product names, paths, and hashes. Empty or missing
   translations fall back to English.
3. To start another language, run `source_catalog.py --template <language-code>.json`
   and append its code and native name to `languages.json`. The output path is
   relative to the working directory. English is always index 0. Never reorder or
   remove existing registry entries: indices are persisted in settings.
4. Run `source_catalog.py` after source changes, then `generate.py` from this
   directory (or pass their full repository-relative paths). Commit the JSON,
   source references, and `catalogs.generated.hpp` together. The coverage check
   requires every extracted source message to have a Chinese translation.
5. Build `cmake --build build --config Release --target endfield-enhancer` in the
   configured x64 Visual Studio/Clang shell. The catalog is embedded in
   `build/Release/renodx-endfield-enhancer.addon64`; no separate language files
   need to be installed. Translation edits require rebuilding the addon.

The generator rejects duplicate keys, invalid format fields, changed rich-text
markup, embedded NULs, and ImGui identity markers. Generated C++ encodes UTF-8 bytes
explicitly. Native Lua receives inert hex-encoded text, never executable catalog
content. Catalog lookup does not access files while rendering.

## Developer integration

Ordinary setting labels, tooltips, and options translate at draw time. For custom
UI use `localization::Translate` for text and `localization::Label` for widget
labels; the latter preserves canonical ImGui identities. Use `Printf` for dynamic
printf messages and `Format` for reorderable numbered fields. `Message` translates
registered canonical diagnostic shapes from `messages.json` at presentation time.
Never translate setting keys, tracking identifiers, serialized observations,
compatibility decisions, or control-flow comparisons in place.

Use `"%s"` when displaying plain text. Translate null-separated combo choices
individually through the array overload. In native HUD or wheel Lua, use
`tr('English source', ...)`; the generator extracts these keys for the bridge.
Extend `source_catalog.py` for a new dynamic text producer that its static scan
cannot recognize. The scan is a maintenance check alongside reviewing actual UI.

## Validation

From the repository root:

```powershell
python -B src/games/endfield-enhancer/ui/localization/source_catalog.py --check
python -B src/games/endfield-enhancer/ui/localization/generate.py --check
python -B src/games/endfield-enhancer/tests/ui/localization_catalog_test.py
clang-cl /nologo /EHsc /std:c++20 /MT /Fobuild/endfield-tests/localization.obj /Febuild/endfield-tests/localization.exe src/games/endfield-enhancer/tests/ui/localization_test.cpp
./build/endfield-tests/localization.exe
python -B src/games/endfield-enhancer/tests/ui/localization_lua_test.py
```

The Lua tests require `lupa` and the compiled localization test executable. They
exercise the actual C++ catalog bridge, HUD animation text, compact mode, saved HUD
state, and live HUD/wheel language switching with stable observations and actions.

Manual acceptance: choose Chinese on System, confirm glyphs and long tooltips,
search for `相机`, `Camera`, and `CameraFOV`, and switch with collapsed sections.
Inspect runtime and compatibility reports, Activity Tracker details, HUD summaries,
animations, links, and the open utility wheel. Confirm settings, bindings, navigation,
and progress remain intact. Restart to check language persistence. Repeat with an
English-only overlay font to verify the recovery hint. Offline tests and a Release
build do not establish these in-game results.
