# Shared UI

The [Silver Palace branch](https://github.com/ItsTheSewerRat/rats-enhancer/tree/silverpalace/shared/) implements the overlay described here. It provides the title and version, tab styling, cross-page search and System & About. Register `rats::ui::BaseOverlay` to use it as-is. See [Silver Palace](https://github.com/ItsTheSewerRat/rats-enhancer/tree/silverpalace/enhancers/silverpalace/) for a minimal example.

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

`0x4EA8DE` sets the Controls tab's accent to a blue hue. Choose a color in `0xRRGGBB` format for each tab. The active theme supplies the saturation and brightness.

## Extend System & About

Use `SystemExtensions` to add runtime rows, components, credits, translations, search keywords or a section below the runtime tables. Use `rats::ui::CopyableRow(label, value)` for the shared wrapping, alternating row colors and click-to-copy behavior.

For a custom menu, use `rats::ui::Frame` and `rats::ui::Navigation`. Call `rats::ui::SystemPage(runtime, search, extensions)` when the system tab is active or a search is in progress. It returns whether it displayed a match.
