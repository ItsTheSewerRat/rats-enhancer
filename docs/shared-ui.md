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

## Optional game artwork

Create a `rats::ui::skin::Skin` with the panel, border and accent colors. Assign ReShade shader resource views and UV bounds to its `sprites`. Keep a `rats::ui::skin::Scope` alive around `menu.Draw` to style only that enhancer. Use the `skin` versions of `Button`, `Checkbox`, `SeparatorText` and the sliders in game pages. Use `SettingCheckbox` for a full-width setting with an optional shortcut beside it. These controls use normal ImGui rendering outside a skin scope.

For an illustrated header, supply `panorama` and `wordmark` sprites with their aspect ratios. An optional `trim` sprite decorates sections, tabs and buttons. The `backdrop` sprite stays at the bottom of the window as the controls scroll. Fade its top edge with the texture's alpha channel to preserve panel transparency. A full-size `Wallpaper` takes precedence. Missing artwork or a narrow panel restores the regular title. Set `Page::icon` to a `skin::Glyph` to add an icon beside a category name. Themed category buttons wrap into rows when space is limited.

For alternate label and heading fonts, call `skin::DisplayType::Load` once on the artwork worker. Upload its atlas as `letters` and copy the matching `faces` into the skin. Text outside the atlas falls back to ReShade’s font. The host font atlas stays unchanged.

For ReShade and other registered pages, `skin::HostPanels` in `<rats/skin_dock.hpp>` handles both floating and docked tabs. Silver Palace observes the host’s ImGui Begin and End functions, draws the header before page controls, and recolors matching palette entries in the current frame. The enhancer keeps its own header. Ignore nested windows and the OSD when selecting pages. Leave ReShade’s saved style unchanged.

For D3D12, forward ReShade’s `copy_buffer_to_texture` event to `Uploads::Copy` in `<rats/skin_textures.hpp>`. Pass a game-specific `Identify` callback to `Uploads::Configure`. It sees the resource label and dimensions before an upload is read, then the packed pixels for accepted candidates. Return an empty match to skip an asset. Give tentative matches priority 1 and exact names higher priorities. A manual `Binding` takes precedence.

Use `Binding::Region` to select a sprite from an atlas. Keep views alive through overlay submission and release them at runtime teardown. Store only texture fingerprints, dimensions and crop bounds in settings.

## UI visibility controls

Include `<rats/ui_visibility.hpp>` and call `rats::ui::DrawVisibilityMenu(controls)` from a game page. Populate `VisibilityMenu.enabled` and `.hidden` from your settings, and provide `set_enabled`, `set_hidden` and `reset` callbacks to save changes.

`draw_hotkey` supplies the game's hotkey picker; `draw_widgets` can add individual widget controls. Optional `status`, `translate` and `label` fields supply status text and localization. The shared menu handles styling and narrow layouts. Each enhancer owns input polling, widget discovery, game-thread application and restoration.

For individual controls, include `<rats/widget_menu.hpp>` and keep a `rats::ui::widgets::MenuState`. Pass group names and `MenuRow` snapshots to `DrawMenu`, followed by callbacks that publish a changed row and draw its shortcut picker. Each row has a stable ID, effective `Rule`, group, status and capability flags; only supported reveal options are displayed. The change callback's second argument identifies an inheritance toggle.

`<rats/widget_visibility.hpp>` supplies `Rule`, `Signals` and `Timer`. Keep one timer per live widget instance, feed it the game's hover/focus and notification/update signals, and reset it when the instance changes. The shared policy decides when to hide; the game backend owns original visibility/opacity, setters and restoration.

## Extend System & About

Use `SystemExtensions` to add runtime rows, components, credits, translations, search keywords or a section below the runtime tables. Use `rats::ui::CopyableRow(label, value)` for the shared wrapping, alternating row colors and click-to-copy behavior.

For a custom menu, use `rats::ui::Frame` and `rats::ui::Navigation`. Call `rats::ui::SystemPage(runtime, search, extensions)` when the system tab is active or a search is in progress. It returns whether it displayed a match.
