# Manual install and upgrade (standalone package)

This is for `PD2Resurrected-<version>-standalone.7z`. It needs no launcher. The mod's content is one file,
`PD2Resurrected.mpq`. Keep the adjacent `data` folder too. The loot filter reads its item tables, drop sounds
and beam/glow effect files there. Settings and plugins stay in `d2rloader`.

**Needs:** Diablo II: Resurrected 3.4.0 or 3.3.0 with Reign of the Warlock, and
[D2RLoader 1.4.0-beta](https://github.com/D2RLoader/D2RLoader/releases/tag/v1.4.0-beta) (download the official `D2RLoader-1.4.0-beta.zip`; use that exact version). Alpha updates can break saves.

**Launcher users:** do not unpack this over a launcher install. Keep updating with the launcher, or uninstall in the
launcher first and then follow the upgrade steps below.

Below, `<D2R>` is the game folder and `<mod>` is `<D2R>\mods\PD2Resurrected`.

## Fresh install

1. Close the game and D2RLoader.
2. Extract the archive into `<D2R>\mods\`. You should have the **file** `<mod>\PD2Resurrected.mpq` and the folder
   `<mod>\d2rloader\`. Check that `<mod>\data\global\excel\itemtypes.txt` is present. If there is a second
   `PD2Resurrected` folder inside the first, move its content up one level.
3. Keep only `loot-filter.dll` in the mod for filtering. Move any game-wide loot filter outside the game first.
4. Set `default_mod = "PD2Resurrected"` in `<D2R>\d2rloader\config\d2rloader.toml`, then start `D2RLoader.exe`.

## Ground labels

Mouse and keyboard default to 64 ground labels. Controller mode shows up to 32 at once.
In the mod's `d2rloader/config/d2rloader.toml`, keep your preferred `floor_item_display_limit` under
`[d2rcore.items]` (32 through 128). When transferring an older file without that key, add
`floor_item_display_limit = 64` under the same heading to use the new default.

## Custom loot filters

Put your JSON profile in `<mod>\d2rloader\config\filter\` under its own filename, then select it in the Loot Filter
settings. Leave the bundled profiles intact. Custom profiles use the same item names, types, stats and drop sounds
as the bundled profiles. You can keep your own plugins in `<mod>\d2rloader\plugins\`.

### Beams and glows

In **Esc > Loot Filter**, **Light Beams** controls the vertical shafts and **Light Glows** controls the circular
auras. Both start on. You can switch either effect off for all drops without editing your rules. The settings
are `light_beams` and `light_glows` under `[loot-filter]` in `loot-filter.toml`.

Inside a `show` rule, put `lightGlow` alongside `lightBeam`. You can also use it alone. This rule gives a Zod rune
a blue glow without a shaft.

```json
{
  "show": {
    "ruleName": "Blue Zod glow",
    "conditions": { "code": ["r33"] },
    "lightGlow": { "enabled": true, "color": "RGBA(35, 100, 255, 1)" }
  }
}
```

For a beam without an aura, add `"lightGlow": {"enabled": false}` to the same `show` block as the beam.
Omitting `lightGlow` keeps the usual warm glow on drops with a configured beam.

## Upgrade from 0.7.0 or earlier (and every later update)

Do not extract over the old install. Older installs have a **folder** named `PD2Resurrected.mpq` where this package has
a file, and old plugin DLLs would stay behind. A safe clean moves the whole old mod folder away.

1. Close the game and D2RLoader.
2. Back up your saves: copy the whole folder
   `%USERPROFILE%\Saved Games\Diablo II Resurrected\mods\PD2Resurrected\` somewhere else. It holds characters, the
   shared stash and the player database (`pd2r-player.sqlite3` and its backup). The upgrade never needs you to move or
   delete it.
3. **Move** `<mod>` out of `<D2R>\mods\`, for example to `<D2R>\PD2Resurrected-old`. Do not delete it yet, and do not
   leave the copy inside `mods\`.
4. Extract the new archive into `<D2R>\mods\`. Keep its `data` folder with the matching MPQ. Never copy the old
   filter tables, sounds or effect files over the new ones.
5. Copy your settings and overrides from the old folder into the new one. Keep the new defaults for settings you never changed.

   | From the old folder | What it is |
   |---|---|
   | `d2rloader\config\d2rloader.toml` and `loot-filter.toml` | Keep your loader and filter settings |
   | Other TOML files | Transfer only your own edits to new defaults |
   | `d2rloader\config\bind-and-summon\`, `controller-qol-skills\` | Per-character binds, if present |
   | `d2rloader\config\*.locked` | Inventory locks |
   | `d2rloader\config\*-off.txt` | Parts you switched off |
   | `d2rloader\config\aa-settings-host-choices.txt` | Your controller choices from Options > Gameplay, if present |
   | your own files in `d2rloader\config\filter\` | Include edited bundled profiles and any separate `d2rloader\config\filter.json` |
   | plugins you added to `d2rloader\plugins\` | Only your own. Never PD2 Resurrected's or its bundled DLLs |
   | `pd2r-lan-host.txt` | TCP/IP host pipe name; it goes beside `PD2Resurrected.mpq` |

   In `d2rloader.toml`, keep `mode = "extended"` under `[d2rcore.save_format]`. If you never edited a file, leave the
   new one in place.
   If your old folder has only `pyre-lootfilter.toml`, copy it as `loot-filter.toml` and change only
   the section header from `[pyre-lootfilter]` to `[loot-filter]`. Keep your selection, sound switches and
   `enabled` setting. Never bring the old filter DLL into the new folder.

6. Do **not** copy the old `PD2Resurrected.mpq` folder back. Loose edits you made inside it (your own data overrides)
   do not load with the packed file: the loader reads either a folder or one MPQ, never both. Keep them in your backup.
7. Start `D2RLoader.exe` and check the version and your characters. Then delete the old folder when you are happy.

**To go back:** close the game, move the new `<mod>` away and the old one back. Keep a separate copy of any newer progress.
Restore the entire matching Saved Games backup, including the player database.

## Uninstall

Delete `<mod>` and remove the `default_mod` line. Your saves in `Saved Games` stay.

Releases before 0.4.0 also need the [loader 1.4 migration notes](https://github.com/Project-Resurrected/pd2-resurrected/blob/next/docs/loader-1.4.md). Linux: [Wine and Proton](https://github.com/Project-Resurrected/pd2-resurrected/blob/next/docs/linux.md).
