# PD2R Buff HUD 1.3.2-pd2r.1

The MIT [Buff HUD v1.3.1+rev.3 source](https://github.com/Pyre-Flies/d2rl-buff-hud/tree/f80e2be856321630a0595f87aeda18a2b5443cb3)
by MindH1ve is vendored here for offline builds. Compare the same paths under `src` against that commit.
The subset includes the runtime sources, headers, resource and upstream timer metadata test. It omits upstream
build scripts, tools, packaging, layout validation and the old 3.3 aura relay. No upstream executable runs.

## Build and distribution

Run `plugin\build.ps1 -Tests` with the toolkit from `toolkit.version` (faa21b3ab186c131da01f9ca186861e327940406
when ported) and its PluginSDK submodule 27491caea045acb3b1715ac13a95508c665163be (0.4.0, ABI 5).
The parent project supplies the static CRT, reproducible build flags and shared image gate.
The existing local tracker keeps its fingerprint-checked stat-list observer. The LAN path adds no native hooks.

Install with `tools\install.ps1 -Game <game> -Data .`. Both sides need the same build.
Under `mods/PD2Resurrected/d2rloader/plugins` expect only `pd2r-buffhud.dll` and `pd2r-buffhud.mpq` for this HUD.
The manifest takes only the stock MPQ from the pinned archive and renames it to match the DLL.
Its SHA-256 is `b2fcaebfc0840e421bc9901d10442ed2eea2e1ca817eae912b7707a0f9037950`.
The four MIT notices ship under `licenses/pd2r-buffhud` in the mod. Keep these copies aligned with the source pins.
To disable the HUD, put `image` in `d2rloader/config/pd2r-buffhud-off.txt` and restart.
The plugin stays disabled outside D2R 3.4.0, image 0x69a774a9 and the supported loader 1.4 series.

## Player-hosted TCP/IP

The guest sends only version and subscription bytes. The new compatibility token rejects stock packets.
On scheduled game work the host checks the SDK peer and matches a carried or equipped item to one guest inventory.
An empty guest may need to walk or run before timers appear. The pass-through wrappers skip contention.
The host rechecks the peer, client and unit on every scan. A UI flush sends at most one current snapshot per peer.
Use `buff-blood-aura status` for link, bindings and traffic counts, and `buff-panel status` for the display.

Coverage follows the Excel catalog and available lifetime metadata. A packet holds up to 18 entries.
Connected polling runs every 125 ms with a one-second heartbeat. Jitter and stalls can affect short timers.
The Blood Golem opt-out was already unavailable on 3.4 and remains disabled. Dedicated servers are outside this port.
The tests simulate peers and use the committed PD2R tables. They do not verify rendering or live SDK timing.
