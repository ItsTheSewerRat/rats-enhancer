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

## Using the theme from another ReShade addon

Use the Windows and ReShade headers already in your addon. No enhancer files or import library are required. Resolve the exports inside your registered overlay callback before drawing anything. The example uses Silver Palace's standard addon filename.

```cpp
void DrawPage(reshade::api::effect_runtime* runtime) {
    using Runtime = reshade::api::effect_runtime*;
    using Texture = uint64_t (*)(Runtime, const char*, float*);
    using Override = bool (*)(Runtime, uint32_t);
    if (auto provider = GetModuleHandleW(L"silverpalace-enhancer.addon64")) {
        auto texture = reinterpret_cast<Texture>(GetProcAddress(provider, "RatsTextureV1"));
        auto claim = reinterpret_cast<Override>(GetProcAddress(provider, "RatsOverrideV1"));
        float uv[5]{};
        const auto logo = texture ? texture(runtime, "wordmark", uv) : 0;
        if (logo && claim && claim(runtime, 1 | 2 | 4)) {
            const float h = ImGui::GetFontSize() * 2;
            ImGui::Image(ImTextureRef(logo), {h * uv[4], h},
                         {uv[0], uv[1]}, {uv[2], uv[3]});
            return;
        }
    }
    ImGui::TextUnformatted("My addon");
}
```

`RatsTextureV1` returns a borrowed ImGui texture ID or zero if unavailable. Pass a buffer of five floats for u0, v0, u1, v1 and aspect ratio, or null to skip the region. Use the supplied UVs for atlas regions. Names are case-sensitive.

### Controls and icons

Open **UI → Overlay appearance → Asset browser** with the theme enabled. Click a name to copy its identifier. The controls in the browser use local example values. **Artwork** previews each available region independently.

Use `RatsDrawV1` for the same widgets and icons as the enhancer, including when there is no corresponding texture. Resolve it from the same provider as above.

```cpp
using Draw = int (*)(Runtime, const char*, const char*, float, float*, float, float);
auto draw = reinterpret_cast<Draw>(GetProcAddress(provider, "RatsDrawV1"));
int result = draw ? draw(runtime, "slider_track", "Exposure", 220.f, &exposure, -5.f, 5.f) : -1;
if (result < 0)
    result = ImGui::SliderFloat("Exposure", &exposure, -5.f, 5.f);
```

Arguments are runtime, identifier, ImGui label, width in pixels (zero uses available width), optional pointer to a float, minimum and maximum. Supply a unique label or use `PushID` for repeated controls. The return value is 1 for a click or change, 0 for an unchanged widget or decoration, and −1 when no item was drawn. Successful calls preserve the page's own control colors. Header, background and tooltip overrides remain independent.

| Identifier | Behavior |
|---|---|
| `button`, `tab`, `selected_tab` | Clickable button or category tab with automatic hover |
| `hover_button`, `hover_tab` | Explicit hover variants |
| `checkbox`, `checked`, `toggle` | Use a float for state (0 off, 1 on). Null draws the default state. |
| `slider_track` | Interactive float slider. Pass a value and increasing limits. |
| `number` | Float input with caller-owned storage. The slider limits are ignored. |
| `label` | Themed setting label at the cursor |
| `reset`, `configure`, `delete` | Clickable square action icons. The label is the ImGui ID. Your addon handles clicks. |
| `section` | Section heading using the supplied label |
| `row`, `hover_row`, `banner` | Decorative background occupying one frame height |
| `halo`, `arrow`, `compass`, `eye`, `camera`, `dialogue`, `sound`, `sliders`, `input` | Square icon occupying one frame height |

### Building your own layout

The API supplies individual pieces. Use your own ImGui tables, children, groups, IDs, positioning and event handling. The enhancer never changes your CVars, saves your settings or assigns shortcuts. A Bind control is a `button` with your own label and click handler.

- `RatsPushColorsV1` pushes the panel palette for ordinary ImGui widgets such as text fields, double inputs and tables. Pop the returned count before leaving the callback. You choose padding, rounding, borders and any local color overrides.
- `RatsPaintV1` draws a decoration in screen coordinates without advancing the cursor or creating an interactive item. Use `row`, `hover_row`, `section`, `banner`, tab or button backgrounds, `slider_track`, or any icon including the three action icons. Pass a positive width and height. Icons are centered in the rectangle. Check the boolean result for support.
- `RatsComboV1` draws the browser's `dropdown` with your own strings. Use a zero-based index or −1 for no selection. Pass an ImGui ID such as `"##quality"`. Return values follow `RatsDrawV1`.

The following example works inside a registered overlay callback. It uses standard ImGui controls when the theme or individual functions are unavailable.

```cpp
using Runtime = reshade::api::effect_runtime*;
using Colors = int (*)(Runtime);
using Paint = bool (*)(Runtime, const char*, float, float, float, float);
using Combo = int (*)(Runtime, const char*, float, int*, const char* const*, int);
using Draw = int (*)(Runtime, const char*, const char*, float, float*, float, float);
auto module = GetModuleHandleW(L"silverpalace-enhancer.addon64");
auto resolve = [module](const char* name) -> FARPROC {
    return module ? GetProcAddress(module, name) : nullptr;
};
auto colors = reinterpret_cast<Colors>(resolve("RatsPushColorsV1"));
auto paint = reinterpret_cast<Paint>(resolve("RatsPaintV1"));
auto combo = reinterpret_cast<Combo>(resolve("RatsComboV1"));
auto draw = reinterpret_cast<Draw>(resolve("RatsDrawV1"));
const int pushed = colors ? colors(runtime) : 0;
static int quality = 1;
const char* options[] = {"Low", "Medium", "High"};
const auto p = ImGui::GetCursorScreenPos();
const float width = ImGui::GetContentRegionAvail().x;
const float h = ImGui::GetFrameHeight();
if (paint) paint(runtime, "row", p.x, p.y, width, h);
ImGui::SetNextItemWidth(width * .65f);
if (!combo || combo(runtime, "##quality", width * .65f, &quality, options, 3) < 0)
    ImGui::Combo("##quality", &quality, options, 3);
ImGui::SameLine();
const int reset = draw ? draw(runtime, "reset", "Reset quality", h, nullptr, 0, 0) : -1;
if (reset == 1 || (reset < 0 && ImGui::Button("Reset"))) quality = 1;
if (pushed) ImGui::PopStyleColor(pushed);
```

### Texture identifiers

Pass the exact name to `RatsTextureV1`. These are supported slots. A theme can leave individual slots empty or draw the corresponding control procedurally. Check for a nonzero handle before drawing.

| Identifier | Artwork or control |
|---|---|
| `wordmark` | Silver Palace title logo |
| `panorama` | Current tab's selected header artwork |
| `original_panorama` | Original panorama, regardless of tab settings |
| `munin_hugin` | Munin & Hugin |
| `munin` | Munin |
| `hugin` | Hugin |
| `cinderella` | Cinderella |
| `red_rose` | Red Rose |
| `gratia` | Gratia |
| `feys` | Feys |
| `alf` | Alf |
| `tinsley` | Red Rose & Tinsley |
| `tinsley_focus` | Tinsley |
| `emblem` | Square emblem icon |
| `banner` | Fallback header background |
| `trim` | Decorative texture used behind the logo and along section edges |
| `backdrop` | Panel background |
| `tab` | Inactive category tab |
| `selected_tab` | Active category tab |
| `hover_tab` | Hovered category tab |
| `button` | Action button |
| `hover_button` | Hovered action button |
| `section` | Section heading background |
| `row` | Settings row |
| `hover_row` | Hovered settings row |
| `checkbox` | Unchecked box |
| `checked` | Checked box |
| `slider_track` | Slider track |
| `rail` | Decorative rail |
| `halo` | Selection halo |
| `arrow` | Dropdown arrow |

The named headers share a texture built from the cached panorama or the launcher artwork. Use the `RatsTextureV1` export and the returned UVs to select each region. The optional C++ V1 record keeps its existing layout. The `backdrop` slot follows the active menu’s background. For **Moonlit Sky** it returns the sky texture once available. The theme draws the clouds and ornaments separately.

### Silver Palace asset browser

Click a name or an illustrated tile to copy its identifier. Hover over it to see which API function to call. The browser and the API share the same texture lookup and drawing code.

| Browser item | API |
|---|---|
| Game textures, banners, portraits, category crops, ornaments, font atlas and loaded interface textures | `RatsTextureV1` with the copied name and UVs. Category crops use a 5:1 aspect ratio. |
| Moonlit Sky | `RatsPaintV1` with `moonlit_sky` draws the sky, clouds, ornaments and stars. |
| Drawn icons | `RatsPaintV1` with `icon_compass`, `icon_eye`, `icon_camera`, `icon_dialogue`, `icon_sound`, `icon_sliders`, `icon_display`, `icon_fonts` or `icon_commands`. |
| Navigation rail | `RatsPaintV1` with `rail`. |
| Interactive controls | `RatsDrawV1` with the copied name. Use `RatsComboV1` for `dropdown` and supply your own ImGui ID and options. |

**Interface textures** shows loaded sprites. **Controls and icons** also works when the game supplies no separate texture for a button or tab. Compositions and drawn icons use the paint API. A texture lookup for an individual layer can return zero while the game is still loading it. Request it again on a later frame.

Under **UI → Appearance → Artwork by menu**, set global defaults or override either image for an Enhancer menu or a ReShade tab. Enhancer menus inherit from **All menus**, which inherits from **Defaults**. Open a ReShade tab once to add it to the list. Each override is saved in enhancer.ini. An addon that claims its own header still takes precedence.

### Colors and overrides

`uint32_t RatsColorV1(Runtime, const char*)` returns the packed ImGui color for `accent`, `rim` or `panel`, or zero if unavailable.

Reading assets preserves the automatic theme. Call `RatsOverrideV1` to take priority for specific parts of your page. Requests accumulate until the page ends. Invalid flags and unavailable pages return false.

| Mask | Effect |
|---|---|
| 0 | Check availability without changing styling |
| 1 | Preserve widget and child window colors |
| 2 | Leave tooltip rendering alone |
| 4 | Suppress the automatic banner and restore the cursor position |
| 8 | Suppress the decorative backdrop while retaining the host window fill |
| 15 | Apply all overrides. The shared ReShade tab bar remains themed |

Use these exports only during the current registered page callback with the theme enabled. Resolve again each draw to handle late loading and unloading. Never cache or release the textures. The [optional C++ header](../shared/include/rats/overlay_assets.hpp) also supports direct access through ReShade runtime private data.

## UI visibility controls

Include `<rats/ui_visibility.hpp>` and call `rats::ui::DrawVisibilityMenu(controls)` from a game page. Populate `VisibilityMenu.enabled` and `.hidden` from your settings, and provide `set_enabled`, `set_hidden` and `reset` callbacks to save changes.

`draw_hotkey` supplies the game's hotkey picker; `draw_widgets` can add individual widget controls. Optional `status`, `translate` and `label` fields supply status text and localization. The shared menu handles styling and narrow layouts. Each enhancer owns input polling, widget discovery, game-thread application and restoration.

For individual controls, include `<rats/widget_menu.hpp>` and keep a `rats::ui::widgets::MenuState`. Pass group names and `MenuRow` snapshots to `DrawMenu`, followed by callbacks that publish a changed row and draw its shortcut picker. Each row has a stable ID, effective `Rule`, group, status and capability flags; only supported reveal options are displayed. The change callback's second argument identifies an inheritance toggle.

`<rats/widget_visibility.hpp>` supplies `Rule`, `Signals` and `Timer`. Keep one timer per live widget instance, feed it the game's hover/focus and notification/update signals, and reset it when the instance changes. The shared policy decides when to hide; the game backend owns original visibility/opacity, setters and restoration.

## Extend System & About

Use `SystemExtensions` to add runtime rows, components, credits, translations, search keywords or a section below the runtime tables. Use `rats::ui::CopyableRow(label, value)` for the shared wrapping, alternating row colors and click-to-copy behavior.

A themed page can supply `overview` to draw the runtime and version information in its own layout. The strings in `RuntimeOverview` are valid only during that call. The vendor driver can be null. Call `rats::ui::CopyOnClick` after drawing a value to keep clipboard support. The optional `credits` and `notice` callbacks style the byline and account warning. Leave these callbacks unset for the standard layout.

For a custom menu, use `rats::ui::Frame` and `rats::ui::Navigation`. Call `rats::ui::SystemPage(runtime, search, extensions)` when the system tab is active or a search is in progress. It returns whether it displayed a match.
