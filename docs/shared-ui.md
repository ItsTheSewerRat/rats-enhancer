# Shared UI

The shared overlay provides the title and version, tab styling, cross-page search and System & About. Register `rats::ui::BaseOverlay` to use it as-is.

## Update notices

`rats::ui::Frame` checks GitHub in the background the first time the menu opens. CMake supplies the game folder name and installed version. A newer stable release tagged `<game>-v<major.minor.patch>` with an uploaded `<game>-enhancer.addon64` adds **Download** and **Release notes** buttons to the header.

## Add a page

Pass game pages to `rats::ui::PageMenu`. Each draw callback receives the search text and returns whether it displayed a match.

```cpp
#include <rats/page_menu.hpp>

// DrawControls renders matching controls and returns whether it displayed any.
void DrawOverlay(reshade::api::effect_runtime* runtime) {
    static rats::ui::PageMenu menu;
    static constexpr std::array<rats::ui::GamePage, 1> pages = {{
        {{"Controls", 0x4EA8DE}, DrawControls},
    }};
    menu.Draw(runtime, pages);
}
```

`0x4EA8DE` sets the Controls tab and its controls to a blue hue. Choose a color in `0xRRGGBB` format for each game page. Set the optional third field (`balance_fills`) to `true` for bright hues that wash out light labels. Use `ImGui::SeparatorText` for headings in the theme’s normal text color.

## UI visibility controls

Include `<rats/ui_visibility.hpp>` and call `rats::ui::DrawVisibilityMenu(controls)` from a game page. Populate `VisibilityMenu.enabled` and `.hidden` from your settings, and provide `set_enabled`, `set_hidden` and `reset` callbacks to save changes.

`draw_hotkey` supplies the game's hotkey picker; `draw_widgets` can add individual widget controls. Optional `status`, `translate` and `label` fields supply status text and localization. The shared menu handles styling and narrow layouts. Each enhancer owns input polling, widget discovery, game-thread application and restoration.

For individual controls, include `<rats/widget_menu.hpp>` and keep a `rats::ui::widgets::MenuState`. Pass group names and `MenuRow` snapshots to `DrawMenu`, followed by callbacks that publish a changed row and draw its shortcut picker. Each row has a stable ID, effective `Rule`, group, status and capability flags; only supported reveal options are displayed. The change callback's second argument identifies an inheritance toggle.

`<rats/widget_visibility.hpp>` supplies `Rule`, `Signals` and `Timer`. Keep one timer per live widget instance, feed it the game's hover/focus and notification/update signals, and reset it when the instance changes. The shared policy decides when to hide; the game backend owns original visibility/opacity, setters and restoration.

## Extend System & About

Use `SystemExtensions` to add runtime rows, components, credits, translations, search keywords or a section below the runtime tables. Use `rats::ui::CopyableRow(label, value)` for the shared wrapping, alternating row colors and click-to-copy behavior.

For a custom menu, use `rats::ui::Frame` and `rats::ui::Navigation`. Call `rats::ui::SystemPage(runtime, search, extensions)` when the system tab is active or a search is in progress. It returns whether it displayed a match.
