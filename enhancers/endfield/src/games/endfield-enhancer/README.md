# Endfield Enhancer

Standalone ReShade addon for Endfield 1.7. This is the maintained successor to
Enhancer Mini; the previous full implementation is archived separately as
the `endfield-legacy` branch. All feature switches default to off.

Version 1.7.1 uses colored navigation,
compact controls, circular resets, inline bindings and a unified HUD rule editor.
Pages are System & About, UI, Graphics, Entities and Patches. The HUD editor puts
Transparency, Hide, Auto-hide, delay and relevant reveal controls together.
Endfield-specific context hiding remains in an expandable section.

Every supported HUD group and element has an inline hotkey. Graphics, Entities
and Patches also have inline bindings for all ten binary feature options,
including Vanilla/Full DoF. Feature hotkeys use the normal settings path and
availability checks, even when the overlay is closed. Group defaults are
inherited until an element enables Override group settings; enabling it copies
the current group preferences, including transparency. HUD hotkeys temporarily
show/hide the selected widget using observed visibility, without overwriting its
saved rules. A group hotkey clears child hotkey overrides; an individual hotkey
can override the group. Resume configured rules or edit a rule to clear the
corresponding temporary overrides. The game's own visibility remains authoritative.

Transparency is 0 for original opacity and 100 for invisible. It remains active
while a widget is shown by hover, an event or a hotkey. Group and independent
opacity settings remain separate. These controls use Endfield's existing alpha
restoration path, including its supported minimap transparency.

The persisted `endfield-enhancer-mini` section, original binding keys and Lua
controller identifiers are retained. Older independent UID/ping/latency/utility
Hide switches migrate to explicit editable element rules. New bindings default
to unbound. Temporary hotkey overrides are not saved across restarts.

## Features

| Feature | Integration |
| --- | --- |
| Full-resolution GTAO | Temporarily doubles GTAO input dimensions and restores them after rendering. |
| DoF resolution | Selects vanilla/full resolution while preserving native enable, focus and blur settings. |
| Full-resolution SSR | Selects full-resolution inputs, rebuilds temporal history on changes, supplies full-depth render-graph dependencies, and corrects the Vulkan resolve sampling offset. |
| Improved SSR override | Corrects blur/blend mip encoding when the separate RenoDX Endfield renderer's Improved SSR replacement is enabled at full resolution. |
| HUD visibility | Restoring Lua controller with group defaults, individual element rules, transparency and auto-hide. |
| Shared facilities | Hides selected shared travel poles, battle facilities, signs and stash; includes combat filtering for hidden battle facilities. |
| LOD override | Reasserts maximumLODLevel=0 and EnableForceLOD0 on the one-second LuaManager tick; disabling restores the captured native level. |
| Uncensor | Suppresses camera-driven character fading and clears character dither; character assets are unchanged. |

The regular RenoDX Endfield renderer can run alongside this addon. DevKit and a
Vulkan loader bridge are not required. The retired enhancer's FPS, camera, audio,
tracking, HDR and frame-generation systems are not included.

## Shared allocator compatibility

The private utility headers preserve the shared allocation ABI used by the
RenoDX renderer. Over-aligned allocations retain their original heap pointer;
freeing the aligned address directly can corrupt the heap across addon boundaries.
Keep the allocator and pipeline contracts consistent when updating these headers.

## Building and testing

See the module-root README for the standalone CMake target and dependencies.
The optional CMake regression tests require no game installation. Lua HUD tests
use Python with lupa and the included mock fixture. Native SSR signature rationale
is documented in graphics/ssr/native_contracts.md.

Renderer detection uses the loaded addon's exported ReShade identity rather than
its filename. Renamed renderer files work with Improved SSR Override and runtime
version reporting; detection refreshes once per second for late loading.

The development branch adds an optional mouse smoothing control.
