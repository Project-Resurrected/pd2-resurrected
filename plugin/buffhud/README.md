# PD2R Buff HUD 1.3.2-pd2r.1

The MIT [Buff HUD v1.3.1+rev.3 source](https://github.com/Pyre-Flies/d2rl-buff-hud/tree/f80e2be856321630a0595f87aeda18a2b5443cb3)
by MindH1ve is vendored here for offline builds. Compare the same paths under `src` against that commit.
The subset includes the runtime sources, headers, resource and upstream timer metadata test. It omits upstream
build scripts, tools, packaging, layout validation and the old 3.3 aura relay. No upstream executable runs.

## Build and distribution

Run `plugin\build.ps1 -Tests` with the toolkit from `toolkit.version` (faa21b3ab186c131da01f9ca186861e327940406
when ported) and its PluginSDK submodule 27491caea045acb3b1715ac13a95508c665163be (0.4.0, ABI 5).
The parent project supplies the static CRT, reproducible build flags and shared image gate.
The inherited HUD and local tracker find their engine functions by signature (`src/native/signatures.hpp` and the
shared entries), then still apply upstream's byte checks. The two loader bridge slots in `native_contract.hpp` are not
lookups: the slot is decoded from the live thunk and the constants only bound how far it may move.
Requalify the byte checks and structure offsets on any build change. The LAN path uses the SDK and PD2R shared signatures and adds no native hooks.

Install with `tools\install.ps1 -Game <game> -Data .`. Both sides need the same build.
Under `mods/PD2Resurrected/d2rloader/plugins` expect only `d2rl-buffhud.dll` and `d2rl-buffhud.mpq` for this HUD.
The manifest takes only the unchanged stock MPQ from the pinned archive. PluginSDK requires the upstream
`buffhud` ID for the MPQ's layout namespace and replacement of a global copy. PD2R has its own display name,
version resource and incompatible channel token. The installer writes the DLL after the old companion record
has been pruned. The release puts the built DLL in the plugins pack and leaves the MPQ in core.
Its SHA-256 is `b2fcaebfc0840e421bc9901d10442ed2eea2e1ca817eae912b7707a0f9037950`.
The mod's own `files/data/global/ui/layouts/buffhud/BuffHudhd.json` wins over the MPQ's: the stock layout with
`priority` -1 instead of 101, so panels, the popped belt and the skill picker are drawn over the buffs (#4157).
Without `-Data`, a plugin-only install upgrades the mod's existing DLL and notices only when the mod already
has this exact MPQ. A missing or different MPQ skips the HUD upgrade and leaves the mod's copy alone.
That mode does not refresh the companion record. The next full install prunes it before copying the DLL.
The four MIT notices ship under `licenses/pd2r-buffhud` in the mod. Keep these copies aligned with the source pins.
To disable the HUD, put `image` in `d2rloader/config/buffhud-off.txt` and restart.
The plugin stays disabled outside D2R 3.4.0, image 0x69a774a9 and the supported loader 1.4 series.

## Player-hosted TCP/IP

The guest sends only version and subscription bytes. The new compatibility token rejects stock packets.
On scheduled game work the host checks the SDK peer and matches a carried or equipped item to one guest inventory.
An empty guest may need to walk or run before timers appear. For walk (0x01) and run (0x03), contention
skips only the identity lookup. Both wrappers release the roster lock and call `callNext` exactly once,
even with no subscribers or no usable identity. Returning `PassThrough` then preserves the native result,
including retry (4). Without that call the loader treats movement as handled and the host never sees it.
For live verification, compare guest and host positions after walking and running away from spawn,
then cast Teleport and confirm the guest stays at the destination.
The host rechecks the peer, client and unit on every scan. A UI flush sends at most one current snapshot per peer.
On unload the loader drops queued work. The plugin closes callback admission, joins the worker and drains
in-flight scans, sends and lifecycle callbacks before releasing the channel and tracker.
Use `buff-blood-aura status` for link, bindings and traffic counts, and `buff-panel status` for the display.

Coverage follows the Excel catalog and available lifetime metadata. The shrines and the antidote, thawing and stamina
potions come from no skill: `DefaultCatalogTsv` lends each a skill's icon and `StateNameKey` gives D2R's own name (#3780). A packet holds up to 18 entries.
Connected polling runs every 125 ms with a one-second heartbeat. Jitter and stalls can affect short timers.
The Blood Golem opt-out was already unavailable on 3.4 and remains disabled. Dedicated servers are outside this port.
The tests simulate peers and use the committed PD2R tables. They do not verify rendering or live SDK timing.
