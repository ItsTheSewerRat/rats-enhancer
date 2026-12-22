# Silver Palace Enhancer

Customize the HUD, switch to first person and adjust audio and graphics from the ReShade overlay.

## Features

**ReShade theme**

- Apply the Silver Palace theme to ReShade and other addons.
- Choose header artwork for all tabs or customize each tab separately.
- Preview artwork and controls in the asset browser or use them in another addon through the [theme API](../../docs/shared-ui.md#using-the-theme-from-another-reshade-addon).

**HUD and menus**

- Hide the entire UI or adjust individual elements like the UID, minimap and quest log.
- To hide floating combat numbers, open **UI → Combat HUD → Damage counter (floating numbers)**, enable **Override group settings**, then select **Hide**. This affects the shared number layer, including other numbers the game draws there. Health bars and combat prompts have separate widgets.
- Under **UI → Game fonts (Beta)**, turn off **Enabled** to use the game's original fonts and styles while keeping your choices. Turn it back on to reapply them. **Reset** clears all five overrides. Search the dropdowns by typeface or asset name, or hover a label for examples.
  - **Default** uses Inter 18pt in English for HUD prompts, menu buttons and quest descriptions.
  - **Serif** uses EB Garamond in English for headings, notifications and some inventory counts.
  - **Art** uses Mirra Auriolic for decorative lettering.
  - **Numeric** uses Trajan Pro 3 Bold for the menu clock and some prices.
  - **SPUISerif Regular** is the Martian typeface. You can select it in any of the four dropdowns.
- You can also choose an installed Windows font or put .ttf or .otf files in the Fonts folder beside the add-on and click **Refresh**. **Enhancer** lists Segoe UI and Georgia when installed. **Refresh** rebuilds the active replacement fonts so the game can cache their glyphs as it draws text. Other game fonts keep their existing cache entries.
- Use **Aa** beside a font to adjust the text in the open menu. Each label keeps its own starting values. **Letter spacing** adds to the original spacing in thousandths of an em. **Reset style** restores the original styling and keeps the selected font.
- **Match original size** is on by default in each **Aa** popup. The add-on compares the original and selected fonts once per pair. For Latin text in Default and Serif, it uses both capital and lowercase heights. Changing fonts or clicking **Refresh** recalculates visible labels from their original sizes. Where supported, the add-on estimates line breaks from the original font and controls wrapping separately to avoid shrinking the replacement twice. UID, ping and version numbers keep their native sizing. The **Size** slider still applies to all of them.
- **Size** scales each label after matching. If a widget hides its fitted size, the game keeps fitting the text. Wider letters or larger text can still wrap or overflow fixed boxes. Right-click **Size** to restore **100%** and keep other style settings.
- **Line spacing** adjusts the distance between lines within a text block. At 100%, the add-on uses the original font's line spacing when it can measure both fonts. Otherwise it keeps the game's line height setting. Wider letters can still change where a line wraps. The gap between separate HUD rows stays under game control.
- **Thickness** ranges from **−100%** to **+100%**. Positive values add a stroke. Negative values reduce outlines and thin letters in a temporary copy of a supported font. The original stays untouched. Game fonts can use data already loaded by the game, a matching local font or a lighter family weight. If no lighter face is available, add a matching .ttf or .otf to **Fonts** and click **Refresh**. Right-click to restore **0%**.
- Set transparency and auto-hide delays per group or element.
- Reveal elements on hover, focus, quest updates, notifications or combat.

**Camera**

- Use first person indoors, outdoors, in combat and on horseback.
- Adjust field of view, zoom range, height, shoulder offset and view tilt.
- **Camera → Dynamic camera** has its own toggle and hotkey. Pick **Walking**, **Jogging**, **Running** or **Combat**, then choose **Use default**, **Game camera**, **Third person** or **First person**. Walking uses Walk, jogging uses Run and running uses Sprint. Combat takes priority. Manual first person pauses dynamic switching.
- **Third person** opens an independent profile for the selected activity, even when the regular third-person toggle is off. Each saves its own FOV, sprint zoom, zoom range, framing and tilt. **Copy from** copies a profile once. **Reset profile** only affects the selected activity. Changing camera modes retains the saved profile.
- **Use default** follows the regular camera settings. The default view also applies until fresh movement data arrives. **Game camera** skips third-person overrides for that activity. **First person** shares the regular first-person settings.
- Under **Cutscenes**, enable **Remove side black bars** for in-engine shots with a constrained camera narrower than your display. This leaves pre-rendered video and UI masks alone. Framing outside the intended shot may show unfinished scenery.
- Unlock the vertical camera angle to look almost straight up or down.
- Disable sprint zoom and close-up fading for your character and NPCs.
- Adjust character outline strength or turn outlines off.

**Dialogue**

- Add up to 2 seconds between lines during autoplay.
- Set **Extra time before Auto selects a reply** to add up to 30 seconds to the next regular choice countdown. The extended timer pauses while Auto is off, including when a choice first appears. Turn Auto back on to resume at the same progress. Zero keeps the game’s timer. The delay between spoken lines is independent.
- Turn on **Wait for my dialogue choice** to keep Auto advancing spoken lines while you pick replies manually. Quick-time events keep their original rules.

If the camera or dialogue panel asks for a connection, open the game's Graphics settings once after entering the world.

**Display and HDR**

- In the game’s Graphics settings, select **Windowed** to see sizes that fit the current monitor. Choose **Custom**, type a size such as `1600x900` and press Enter to apply or Esc to cancel.
- **UI → Game menus → D-pad menu navigation (Beta)** uses the D-pad as the left stick in menus on Xbox and XInput controllers. In City Property, tap or hold Left to navigate and press **LT + D-pad Left** for Milestone. Other detected shortcuts keep their original directions. Other controllers can use missing focus directions where the game exposes them. Open the game's Graphics settings once to connect, then close the overlay to navigate.
- Pause frame generation in game menus while keeping upscaling active (on by default).
- Include speech bubbles, world icons and wall text in HDR UI composition.
- Choose which files to keep in HDR photo mode (SDR PNG, HDR PNG, original EXR). SDR brightness follows the selected RenoDX UE Extended preset.

**Sound**

- Use the native Wwise audio mixer to clear up muffled sounds and balance volume levels.
- Browse sounds by category and adjust volume, EQ, dynamics, effects and filters for groups or individual sounds.
- Set **Center %** beside Volume for a sound or group. Move fully left to inherit the game or group setting. Sounds marked **shared** use the same positioning as their parent. You can save this on stereo, but only compatible sounds on outputs with a center speaker will change. Enable the mixer before sounds load or restart to include already loaded sounds.
- Open **Audio channel routing** to see the active Wwise speaker layout and live peaks. Enable the mixer to adjust individual speaker levels. On surround outputs you can steer 2D dialogue and cinematic voices toward the center independently. Positional voices keep their direction.
- Customize audio HDR, low health and focus effects. Changes require a restart.
- Choose Vanilla or Improved, or save your own mix.

**Live CVar editor**

- Browse registered CVars missing from your menu and add them by category.
- Read and edit Unreal Engine graphics CVars individually or in batches.
- Link multiple CVars to a single slider, toggle or dropdown.
- Save presets and share setups through the clipboard.
- Load Nub's graphics preset.
- AlteriaX controls use short names. Hover a label to see the full CVar name. The left checkbox enables the override. For on/off settings the second checkbox sets the value. The editor uses dropdowns for discrete choices, sliders for ranges and numeric fields for exact values such as memory budgets. When the panel is narrow, labels move above the controls together.
- Open **AlteriaX presets** and choose **Download presets** to fetch all five [SP-Configs tiers by AlteriaX](https://github.com/AlteriaX/SP-Configs). Pick a tier and optionally a texture-streaming profile for your GPU's VRAM. Choose **Review AlteriaX preset** to inspect changes before applying. Append updates matching values by default and keeps your switches, hotkeys and unrelated controls. Replace removes controls outside the new tier. **Keep current streaming settings** protects existing streaming controls and their linked groups during Replace.
- **Update presets automatically at startup** checks GitHub once per launch when enabled. **Check and update** refreshes on demand and retries failed cache writes. The library and applied preset show separate commit IDs. If the cached and applied revisions differ, a successful check is required before switching tiers. Updates never change active settings automatically.
- The last complete library is cached under `%LOCALAPPDATA%/RatsEnhancer/SilverPalace`. The add-on imports numeric SystemSettings and the selected DeviceProfile into the live editor. It leaves the game's INI files and the three installation-specific frame generation load switches untouched. Read-only and startup-only settings may have no live effect.

## Installation

1. Install ReShade with full add-on support for `SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe`. Select **DirectX 10/11/12**.
2. In that same `Win64` folder, rename the ReShade DLL from `dxgi.dll` to `d3d12.dll`.
3. Place `silverpalace-enhancer.addon64` beside `d3d12.dll` and start the game.

The addon saves its settings in `enhancer.ini` beside `ReShade.ini`.

## Build

Run `./scripts/build.ps1 -Game silverpalace -Test` from the repository root. The release binary is written to `build/Release/silverpalace-enhancer.addon64`.
