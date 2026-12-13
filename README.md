<p align="center">
  <img src="docs/images/readme-banner.svg" alt="Project Diablo II: Resurrected" width="100%">
</p>

<h3 align="center">The Project Diablo II experience, rebuilt for Resurrected.</h3>

<p align="center">
  Accurate PD2 gameplay and mechanics, HD-remastered maps and endgame encounters,<br>
  with single-player and TCP/IP co-op.
</p>

<p align="center">
  <a href="https://github.com/synpoox/pd2-resurrected/releases"><img alt="Release: alpha 0.6.0" src="https://img.shields.io/badge/release-alpha%200.6.0-B58A54?style=flat-square&amp;labelColor=252127"></a>
  <img alt="Co-op: TCP/IP" src="https://img.shields.io/badge/co--op-TCP%2FIP-8E4B43?style=flat-square&amp;labelColor=252127">
  <a href="https://d2rloader.net/"><img alt="D2RLoader 1.4.0-beta" src="https://img.shields.io/badge/D2RLoader-1.4.0--beta-68636E?style=flat-square&amp;labelColor=252127"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-B58A54?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://discord.com/invite/KWGqVxmpDR"><img alt="Discord: Join" src="https://img.shields.io/badge/Discord-Join-5865F2?style=flat-square&amp;labelColor=252127&amp;logo=discord&amp;logoColor=white"></a>
</p>

<p align="center">
  <strong><a href="https://github.com/synpoox/resurrected-launcher">Get the launcher</a></strong>
  &nbsp;·&nbsp; <a href="https://discord.com/invite/KWGqVxmpDR">Join Discord</a>
</p>

<p align="center">
  <a href="#install">Installation</a> ·
  <a href="#roadmap">Roadmap</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="docs/deviations.md">Known differences</a>
</p>

---

> [!IMPORTANT]
> **Alpha software.** Back up characters before updating; save compatibility is not guaranteed. Bugs and incomplete functionality may remain.

## Requirements

- Windows and Diablo II: Resurrected 3.4.0 or 3.3.0 with Reign of the Warlock. One
  release runs on both: D2RLoader runs its own 3.3 engine image with the installed game's data.
- [D2RLoader](https://d2rloader.net/) **1.4.0-beta** exactly; 1.4.1-beta and 1.3.1 are not supported.
  Update the loader yourself before updating the mod, and read [docs/loader-1.4.md](docs/loader-1.4.md) first: saves are one-way.
- Disk space: the mod takes about 24.5 GB, and a launcher install needs about 26 GB more free during the first install.

Classic and Lord of Destruction characters use the mod's inventory layout with their native class and act rules.
Choose Reign of the Warlock at character creation for the PD2 gameplay port.

## Install

### Launcher
1. Download and install the latest launcher: https://github.com/synpoox/resurrected-launcher
2. Go to `Settings` and select your D2R directory.
3. Click `Install` from the main screen. 

<details>
<summary>Manual installation and updates</summary>

1. Unpack `PD2Resurrected-<version>.7z` (from the release's assets; the `pack-*.7z` files are the launcher's) into `<D2R folder>\mods\`, so that
   `mods\PD2Resurrected\PD2Resurrected.mpq\modinfo.json` exists.
2. Make `PD2Resurrected` D2RLoader's default mod (once): in D2RLoader's settings, or with
   `default_mod = "PD2Resurrected"` in `<D2R folder>\d2rloader\config\d2rloader.toml`.
3. Start `D2RLoader.exe`. Characters are saved in `Saved Games\Diablo II Resurrected\mods\PD2Resurrected\`.

To update, delete `mods\PD2Resurrected\PD2Resurrected.mpq\data` first, also delete `core-maps.dll` (the old name of `core-events.dll`) and `cartographer.dll` (retired in 0.3.0) from `mods\PD2Resurrected\d2rloader\plugins\` if they are there (either would hook the game twice), then unpack the new release the same way.

</details>

### Linux

Runs under Wine/Proton with the manual install: [docs/linux.md](docs/linux.md).

## Roadmap

![2026–2027 roadmap. Core Gameplay, Play with Friends (TCP/IP co-op), Core Endgame and HD Remastered PD2 Maps are marked done in 2026. Warlock Rework and Core Improvements are also listed under 2026. The 2027 roadmap includes TCP/IP Co-op Improvements, Hosted Multiplayer exploration, Guilds and Leagues.](docs/roadmap-art/development-roadmap-guilds.png)

<details>
<summary>Ongoing polish and known differences</summary>

- Stability, save safety, skill and item accuracy, HD effects, animations, replacement artwork and controller usability remain ongoing priorities.
- The HD remaster of the original PD2 maps is done. Terror Zones replace corrupted zones; D2R's Uber Ancients remain. Dedicated PvP content is not in scope.
- Hosted multiplayer, three new Warlock skills, guilds and cosmetics are not guaranteed commitments.

</details>

No fixed release dates have been announced. Features can progress in parallel and plans may change as testing progresses.

[Technical roadmap](docs/roadmap.md) Â· [Detailed differences from PD2](docs/deviations.md)

## Loot Filters

The mod ships [Pyre Loot Filter](https://github.com/Pyre-Flies/D2R-Mods/blob/main/plugins/pyre-lootfilter/README.md) with seven profiles, from Starter (default) to Endgame.

- Switch profiles or disable filtering in **Esc > Loot Filter**, for Classic, Expansion and RotW characters alike (HD graphics; D2R has no legacy loot filter screen). Changes apply immediately and persist across updates.
- Create or edit a filter in the [PD2R loot filter builder](https://synpoox.github.io/pd2r-lootfilter/). Chrome and Edge can save directly to the game folder.
- Save custom filters under a new name in `<D2R folder>\mods\PD2Resurrected\d2rloader\config\filter\`. Set `selected_filter` in `pyre-lootfilter.toml` to use your custom filter.
- Updates replace shipped `pd2r-*.json` files, not custom filters. Native D2R `.fltr` filters are unavailable while Pyre is installed.

## Controller Support

The included Controller QOL Updates plugin (PyreFly) adds the following controls:

- **RT / RB:** change main menu page / skill tab (reversed from D2R). Use `qol menu on/off` in the console to toggle.
- **LB + X / A / Y:** pick up labeled ground items. Potions go to the belt.
- **Right stick:** aim cursor with nearby enemy snapping.

[Full controller controls and status](docs/controller.md)

## Cut features

These PD2 features are left out on purpose. Every deviation from PD2, cut or not, is listed in
[docs/deviations.md](docs/deviations.md).

- PD2's stash pages: D2R's stash stays for now.
- PvP: the PvP maps, the BR Arena and every PvP rule, including the arenas' life regen cap.
- Corrupted zones: D2R's Terror Zones stand in.
- PD2's Uber Ancients: D2R's own Uber Ancients stays.

## Bug reports

Found a bug, or something missing from PD2? [Open an issue](https://github.com/synpoox/pd2-resurrected/issues/new/choose), pick a form and say what happened. Only the first box is required.

First check the [deviation list](docs/deviations.md): what is on it is known and not a bug yet.

## Contributing

Want to help? See [CONTRIBUTING.md](CONTRIBUTING.md), or pick a [good first issue](https://github.com/synpoox/pd2-resurrected/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22) or [help wanted](https://github.com/synpoox/pd2-resurrected/issues?q=is%3Aissue+is%3Aopen+label%3A%22help+wanted%22) task.

## License

MIT for our own work: see [LICENSE](LICENSE). It does not cover Blizzard's game data, Project Diablo 2's content or the bundled companion plugins; see [NOTICE.md](NOTICE.md).
