<p align="center">
  <img src="docs/images/readme-banner.png" alt="Project Diablo II: Resurrected" width="100%">
</p>

<h3 align="center">The Project Diablo II experience, rebuilt for Resurrected.</h3>

<p align="center">
  Accurate PD2 gameplay and mechanics, HD-remastered maps and endgame encounters.
</p>

<p align="center">
  <a href="https://github.com/Project-Resurrected/pd2-resurrected/releases"><img alt="Release: alpha 0.10.0" src="https://img.shields.io/badge/release-alpha%200.10.0-B58A54?style=flat-square&amp;labelColor=252127"></a>
  <img alt="Co-op: TCP/IP" src="https://img.shields.io/badge/co--op-TCP%2FIP-8E4B43?style=flat-square&amp;labelColor=252127">
  <a href="#install"><img alt="Platforms: Windows and Linux (Wine/Proton)" src="https://img.shields.io/badge/platforms-Windows%20%C2%B7%20Linux%20%28Wine%2FProton%29-455F78?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://d2rloader.net/"><img alt="D2RLoader 1.4.0-beta" src="https://img.shields.io/badge/D2RLoader-1.4.0--beta-68636E?style=flat-square&amp;labelColor=252127"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-367C73?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://discord.com/invite/KWGqVxmpDR"><img alt="Discord" src="https://img.shields.io/badge/-Discord-5865F2?style=flat&amp;logo=discord&amp;logoColor=white&amp;labelColor=222226"></a>
</p>

<p align="center">
  <strong><a href="https://github.com/Project-Resurrected/resurrected-launcher">Get the launcher</a></strong>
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

![Rathma and Mendeln fighting together in the final Void arena, with Rathma’s blue flame walls.](https://github.com/user-attachments/assets/df987b8c-f9ab-46bb-b2e7-87f22d958b39)

## What you can play

- **Run PD2 maps in HD.** Clear dense packs, take on map events, and hunt bosses across remastered areas like Ancestral Trial.
- **Fight the endgame bosses.** Take on Diablo Clone, Rathma, Lucion, and more. Rathma and Lucion have new models and effects.
- **Build and gear up the PD2 way.** Make builds around PD2’s skill and item changes, corrupt gear in the Cube, and pick a loot filter that fits where you are, from leveling to endgame.
- **Play solo or bring a friend.** Co-op uses D2RLoader’s TCP/IP multiplayer.

| Ancestral Trial in HD | Lucion in TCP/IP co-op |
| --- | --- |
| ![Combat amid the ice cliffs of Ancestral Trial.](https://github.com/user-attachments/assets/0f9458bf-f2b3-41e5-86ad-a550782ed49e) | ![Two players face Lucion as he casts in the arena.](https://github.com/user-attachments/assets/17363a1a-94e4-4ceb-b1ba-939a486fd305) |

| Sacrifice Altar | Rolled Shadows of Westmarch map |
| --- | --- |
| [![A corrupted amulet sits in the Sacrifice Altar’s amulet slot.](https://github.com/user-attachments/assets/b4a008e0-9701-4bd3-811e-837d2b06ae17)](https://github.com/user-attachments/assets/b4a008e0-9701-4bd3-811e-837d2b06ae17) | [![A rare Shadows of Westmarch map showing its tier, immunities, and rolled modifiers.](https://github.com/user-attachments/assets/2c978305-524a-4616-bb33-92e873f8262f)](https://github.com/user-attachments/assets/2c978305-524a-4616-bb33-92e873f8262f) |

## Install

1. Install [D2RLoader 1.4.0-beta](https://d2rloader.net/download.html). PD2R currently requires that exact version.
2. [Download and run the launcher installer](https://github.com/Project-Resurrected/resurrected-launcher/releases/latest). In **Settings**, select your Diablo II: Resurrected folder.
3. Select **Project Diablo II: Resurrected**, then **Install** and **Play**. Choose **Reign of the Warlock** when creating a character to play the full PD2 gameplay port.

<details>
<summary>Game versions, disk space, and manual install</summary>

- Supported D2R versions: **3.4.0 or 3.3.0** with Reign of the Warlock. Allow about **51 GB free** for the first launcher install, including temporary files; the installed mod takes about **24.5 GB**.
- **Updating?** Back up your characters first. Alpha updates can break save compatibility. If you’re coming from an older loader, read the [loader migration notes](docs/loader-1.4.md) before opening your saves.
- **Manual installation:** Get the `PD2Resurrected-<version>.7z` archive from [PD2R Releases](https://github.com/Project-Resurrected/pd2-resurrected/releases), not the launcher’s `pack-*.7z` files. Extract it into the game’s `mods` folder, set `PD2Resurrected` as D2RLoader’s default mod, and start `D2RLoader.exe`. For updates, and for the packed `-standalone.7z`, follow the [manual install and upgrade guide](docs/manual-install.md) before replacing an existing installation.
</details>

**Linux:** [Installation guide for Wine and Proton](docs/linux.md).

## Roadmap

![2026–2027 development roadmap. The first four milestones are Core Gameplay, Core Endgame, HD Remastered PD2 Maps, and Play with Friends.](docs/roadmap-art/development-roadmap-guilds.png)

[Technical roadmap](docs/roadmap.md)

## Make it yours

- **Loot filters:** Press **Esc → Loot Filter** in HD mode to switch profiles or turn filtering off. Want your own? Try the [filter builder](https://project-resurrected.github.io/pd2r-lootfilter/).
- **Controller:** See the [controls and support notes](docs/controller.md).
- **Coming from PD2?** See the [known differences](docs/deviations/README.md). PD2R keeps D2R’s Terror Zones and Uber Ancients and doesn’t include PD2’s PvP modes.

## Help improve PD2R

[Report a bug](https://github.com/Project-Resurrected/pd2-resurrected/issues/new/choose) · [Contribute](CONTRIBUTING.md)

Our code is [MIT-licensed](LICENSE). Game assets and bundled third-party plugins have separate terms; see [NOTICE.md](NOTICE.md).
