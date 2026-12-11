# Rat’s Enhancer

Game-specific quality-of-life features and graphical improvements.

| Game guide | Addon | Development branch |
| --- | --- | --- |
| [Arknights](enhancers/arknights/) | `arknights-enhancer.addon64` | [arknights](https://github.com/ItsTheSewerRat/rats-enhancer/tree/arknights) |
| [Arknights: Endfield](enhancers/endfield/) | `endfield-enhancer.addon64` | [endfield](https://github.com/ItsTheSewerRat/rats-enhancer/tree/endfield) |
| [Silver Palace](https://github.com/ItsTheSewerRat/rats-enhancer/tree/silverpalace/enhancers/silverpalace/) | `silverpalace-enhancer.addon64` | [silverpalace](https://github.com/ItsTheSewerRat/rats-enhancer/tree/silverpalace) |
| [Wuthering Waves](enhancers/wuwa/) | `wuwa-enhancer.addon64` | [wuwa](https://github.com/ItsTheSewerRat/rats-enhancer/tree/wuwa) |

Download your game’s addon from [GitHub Releases](https://github.com/ItsTheSewerRat/rats-enhancer/releases). Install ReShade with full add-on support and place the addon beside the game’s ReShade DLL. To update, replace the old addon file (for example, `enhancer.addon64`) with the new download. Your ReShade settings carry over.

> [!WARNING]
> **Using these addons can put your account at risk.** ReShade loads the addon into the game process. Depending on the feature, it can read or change live game state or intercept game functions. Anti-cheat software may detect this, and using the addon can result in a warning or ban.
>
> Players reported that Endfield’s anti-cheat (ACE) detected the [legacy full Endfield Enhancer](https://github.com/ItsTheSewerRat/rats-enhancer/tree/endfield-legacy) and that accounts received warnings or bans for using that build.

[Developer guide](docs/development.md) · [Shared UI](docs/shared-ui.md)
