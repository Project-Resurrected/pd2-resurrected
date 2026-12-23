# Alpha League local staging (#3473)

`tools/alpha_stage.py` derives the Alpha League profile, `mods/PD2RLeague`, from a published Standard release, on the
maintainer's machine only. It is the input for the launcher's integrated check
([resurrected-launcher#330](https://github.com/Project-Resurrected/resurrected-launcher/issues/330); the profile rules are the
launcher's Alpha profile spec, #326). It does not publish, tag, update the feed, install into a game or
change the Standard release, its workflows or `release.toml`.

## What it checks and writes

Inputs are read only. The run stops, and leaves no output, when any check fails:

- **Manifest:** the Standard `release-manifest.json` must hash to `--manifest-sha256` (the feed's `manifest_sha256`
  or the release's `SHA256SUMS`), pass the toolkit's `catalog_problems`, be product `pd2r` in `mods/PD2Resurrected`
  with saves in `PD2Resurrected`, and pin exactly the official D2RLoader 1.4.0-beta.
- **Loader:** `--loader` must be the official 1.4.0-beta `D2RLoader.exe`: 22,834,520 bytes, SHA-256 `ebca4731...12a5`
  (`LOADER` in the tool).
- **Tree:** `--tree` must hold exactly the manifest's files, sizes and hashes. Any extra file or folder, missing
  file, changed byte, player edit, link or junction refuses.
- **Mod info:** after their hashes match, both `modinfo.json` files must parse as JSON that is exactly
  `{"name": "PD2Resurrected", "savepath": "PD2Resurrected/"}`. Line endings and spacing do not matter (the published
  0.8.1 files are CRLF). A duplicate or extra key, another type or another path refuses.
- **Loader config:** the mod's `d2rloader/config/d2rloader.toml` must parse as TOML and must set the manifest's
  required settings (`d2rcore.save_format.mode = "extended"`). Its only tables are `d2rcore.*` and
  `d2rloader.advanced.entity_pool_mb`. No key or value may name debug, console, cheat, trust or `allow_*`.
- **Output folder:** `--out` must be new or empty, outside the repository, outside `--tree`, and not inside a folder
  that holds `D2R.exe` or `D2RLoader.exe`.

The tool writes three things to `--out`:

- `PD2RLeague/`: the same files. `PD2Resurrected.mpq/` becomes `PD2RLeague.mpq/`, and both `modinfo.json` files
  name `PD2RLeague` with `savepath` `PD2RLeague/`. Every other byte is copied unchanged: game data, plugin DLLs,
  patches and configs. No DLL is rebuilt.
- `PD2RLeague-<version>.7z`: the folder, packed by the toolkit's `write_7z`.
- `release-manifest.json`: schema 3, product `pd2r-alpha`, release `pd2r-alpha-<version>`, with the same version,
  date, game builds and loader pin. `d2rloader.toml` is `managed`, so the launcher restores its bytes. It needs no
  player setting (`required_settings` is empty). Standard's save-break warning is not carried over: the new
  profile has no earlier saves, so `save_breaking` is false. The manifest is compact JSON, and the tool refuses one
  over the launcher's schema 3 limit (8 MiB). The archive URL is on the reserved `.invalid` domain: the launcher's
  local fixture server must serve the 7z instead. No feed is written, so no catalog product appears.

Before writing the manifest, the tool checks the result three ways. The staged tree must match the new manifest
exactly. Against Standard, only the two `modinfo.json` files and the TOML ownership may differ. The toolkit's
`catalog_problems` must pass on the manifest and the 7z listing.

## Run it

Use a scratch folder with room for the unpacked release plus its 7z. Use an untouched copy of the release: an
unpacked complete archive (`PD2Resurrected-<version>.7z`) or the toolkit stager's mod folder. A played install has
player-edited defaults and is refused.

```bash
v=0.8.1-alpha
gh release download v$v -R Project-Resurrected/pd2-resurrected -p release-manifest.json -p "PD2Resurrected-$v.7z" -p SHA256SUMS -D <scratch>/in
grep release-manifest.json <scratch>/in/SHA256SUMS            # the hash to pass
7z x <scratch>/in/PD2Resurrected-$v.7z -o<scratch>/in          # -> <scratch>/in/PD2Resurrected
py -3 tools/alpha_stage.py --manifest <scratch>/in/release-manifest.json --manifest-sha256 <hash> \
    --tree <scratch>/in/PD2Resurrected --loader <official D2RLoader-1.4.0-beta>/D2RLoader.exe --out <scratch>/alpha
```

It prints the release id, file count, archive size and the Alpha manifest's SHA-256. Give the launcher check
`<scratch>/alpha/release-manifest.json` and its 7z. Delete `<scratch>` afterwards. None of it goes into Git.

## Evidence gaps

- **Fixtures only.** The unit tests (`tools/tests/test_alpha_stage.py`) run on disposable fixtures. The real 0.8.1
  manifest passes the manifest checks. No full-size release has been staged yet, so its run time and disk use are
  unmeasured.
- **No game run.** Nobody has checked in a game that the loader loads PD2RLeague, that saves land in
  `Saved Games\Diablo II Resurrected\mods\PD2RLeague`, or that `allow_global_extensions = false` keeps global plugins
  out. Those are launcher #330 and owner gates.
- **Standard folder in plugin text.** Two core-ui notices still name `mods/PD2Resurrected/...` in their text. This
  only affects the message, because the DLL is unchanged. Plugins find their save folder from `modinfo.json`.
- **Global settings.** The tool cannot see the player's global `d2rloader.toml`, global plugins or trust settings.
  The launcher preflight checks them before launch.
- **Alpha is a manifest, not a release.** The `.invalid` URL keeps it local. Publishing Alpha needs its own owner
  decision, feed entry and release process.
