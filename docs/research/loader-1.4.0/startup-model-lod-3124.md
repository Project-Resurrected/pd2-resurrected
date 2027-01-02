# STARTING GRAPHICS stall in D2RLoader 1.4

The stall reproduced on D2R 3.4/95032, image timestamp 0x69a774a9, with the 2.5D assets and LOD table from next at b5976920. The report measured 85.87 seconds from HD entity-pool initialization to removal of 27,502 shipped LOD records. The same interval reached 109.57 seconds in Slot5 with 28,501 records. [#3124](https://github.com/synpoox/pd2-resurrected/issues/3124)

## Where the time goes

D2RCore revalidates saved model LODs on every launch, including when core-rules reports that every shipped entry is current. Its reconciliation routine builds each saved LOD's filename, resolves it through the game's file overlay, opens the model, checks its size and 48-byte header against the saved size and checksum, then closes the file. It also probes replacement paths to decide which shipped table entries to remove. The loader prints the remove and add totals after these checks. In the slow and warm junction runs, removal and insertion both logged in the same millisecond.

D2RCore 1.4.0-beta, SHA-256 prefix ee2ad5b74b4c, started at the same build as the analyzed image. DbgHelp stack samples from the startup thread and Ghidra's function boundaries give this call chain. The D2RLoader addresses are return PCs inside the game's file overlay.

~~~text
GameGraphics → Initializing runtime render context
  D2RCore!0x22ba60  LOD table initialization callback
    D2RCore!0x2263d0  Reconcile saved records and the shipped table
      D2RCore!0x5dd5f0  Open each saved LOD through the file overlay
        D2RLoader+0xa00e34 → +0x115139c → +0x115ebf0 → +0x11c8c31
          KERNELBASE!CreateFileW → ntdll!NtCreateFile
      D2RCore!0x22e0f0 → 0x22e950 → 0x22f3d0  Probe replacement paths
        D2RCore+0x5b5a6a → +0x1302f → KERNELBASE!GetFileAttributesW
~~~

| Slow launch sample window | 1.4.0 junctions, current cache | 1.4.0 ordinary files, fresh cache | 1.4.1 newly copied model files, current cache |
| --- | ---: | ---: | ---: |
| CreateFileW / GetFileAttributesW / other samples | 43 / 6 / 1 | 167 / 11 / 2 | 172 / 5 / 3 |
| Elapsed wall time | 6.114 s | 22.328 s | 22.441 s |
| Startup-thread CPU time | 0.750 s | 2.062 s | 2.703 s |
| Added read operations / bytes | 1,753 / 84,144 | 6,056 / 290,688 | 7,050 / 338,400 |

The I/O counters average exactly 48 bytes per read in each window. The startup thread used 9–12% of one core and spent most samples waiting for serial file opens. On 1.4.1-beta, the captured return PCs through D2RCore were 0x22bef9, 0x226b03 and 0x5f51d4, followed by the same game file-overlay frames and CreateFileW. The comparison measures Windows open latency. The contribution of individual filesystem filters and storage is unresolved.

## Startup measurements

Reconcile is the interval from HD entity-pool initialization to the message that shipped records were removed. Startup ends at the loader's startup-complete message. The tested ordinary-file layout copied 28,498 models and 1,519 textures into real directories. It reused the same installed slot and matching mod data. OS cache state was not forced or flushed.

| D2RLoader / layout | Saved cache before launch | Reconcile | GameGraphics | Startup |
| --- | --- | ---: | ---: | ---: |
| 1.4.0 / junctions, initial launch | current | 109.57 s | 110.85 s | 122.46 s |
| 1.4.0 / junctions, immediate restart | current | 12.85 s | 13.39 s | 23.62 s |
| 1.4.0 / ordinary files, first launch | absent, seeded at plugin load | 105.42 s | 109.11 s | 119.18 s |
| 1.4.0 / ordinary files, warm restart | current | 8.99 s | 13.61 s | 23.76 s |
| 1.4.0 / ordinary files, warm restart | stale secondary LOD, refreshed at plugin load | 9.09 s | 13.17 s | 23.51 s |
| 1.4.1 / ordinary files, loader update | current | 8.90 s | 13.34 s | 26.31 s |
| 1.4.1 / ordinary files, warm restart | current | 8.92 s | 13.01 s | 24.12 s |
| 1.4.1 / newly copied model files | current | 91.23 s | 94.62 s | 106.87 s |

The 1.4.1 retest changed the on-disk model copies while keeping the same path, bytes, textures and saved records. The slow open path returned despite the current saved cache. The unmodified 1.4.0 and 1.4.1 rows are the baseline for a future fix. [D2RLoader 1.4.1-beta](https://github.com/D2RLoader/D2RLoader/releases/tag/v1.4.1-beta)

The fresh launch seeded 28,501 records. The update test changed one secondary LOD's saved size and CRC ahead of launch. Core-rules reported one replacement and the resulting cache entry matched the shipped record. Both reached the menu with no bulk preparation or Streamer assertions in the captured logs. Fall of Caldeum (185) and the Canyon of Sescheron (188) rendered their HD floors, scenery and lighting on Hell after the stale-cache launch. The 46 focused model-record and 2.5D installer tests passed.

## 1.3.1-beta baseline

The migration audit measured 10 seconds to the menu with plugins disabled. A saved test-slot run on D2R 3.4/95032 measured 10.34 seconds from the loader start line to `D2R startup complete`. That run rejected several current `next` plugins because they require a newer loader. Both numbers are loader controls with limited comparison to the full 1.4 build. [Migration runtime audit](lanes/r-runtime.md#smoke-differential)

## Parallel prewarm

Three separate file trees contained the same 28,498 ordinary 2.5D models. Each tree was installed in the same Slot5 path before its first launch. Textures, the loader and the saved records stayed the same. For the prewarm trials, 16 workers opened and read the first 48 bytes of each 2.5D model before starting D2RLoader. The elapsed times include enumerating and opening the files. The workload uses ordinary file reads and leaves D2RCore to perform its usual model validation.

| 1.4.0-beta trial | Prewarm | Reconcile | Loader startup | Total |
| --- | ---: | ---: | ---: | ---: |
| Newly copied files, control | 0 s | 109.02 s | 129.82 s | 129.82 s |
| Newly copied files, prewarm A | 8.98 s | 8.43 s | 21.92 s | 30.90 s |
| Newly copied files, prewarm B | 9.32 s | 8.41 s | 21.76 s | 31.08 s |
| Warm restart, direct control | 0 s | 8.71 s | 23.10 s | 23.10 s |

The loader removed and added 28,501 records in each trial. The checked-in tool also passed on a fourth set of newly copied models with the root records file absent. The tool read the model headers in 8.99 seconds. The loader seeded, validated and added all 28,501 shipped records and reached startup complete in a further 21.18 seconds without a Streamer assertion. Pass [the opt-in prewarm tool](../../../tools/prewarm_model_lod.py) the installed folder-style MPQ's `data` directory and launch the mod immediately afterward.

```powershell
py -3 tools/prewarm_model_lod.py 'D:/Games/Diablo II Resurrected/mods/PD2Resurrected/PD2Resurrected.mpq/data'
```

The launcher can use bounded prewarm once it knows the active mod and the install transaction is idle. Measure click-to-menu time and warm-launch overhead before making it a blanket default. A one-time installer pass only helps while the OS still has the relevant file state warm. The existing launcher already keeps live files when their installed hash matches the new release, so replacing fewer files is already part of its update path.

## Model deduplication

Full-file SHA-256 found 21,377 unique files among the 28,498 generated 2.5D models. The 7,121 duplicate paths are candidates for a generator change that rewrites scene references to the canonical model and regenerates both LOD data files. Deduplicating bytes on disk with hard links would still leave every model path for the loader to open. Canonical references need a map rebuild, reference checks and HD rendering tests to establish their startup benefit and asset parity.

## Packed MPQ trial

The loader supports packed mods. A 12.63 GB StormLib MPQ containing the same 32,167 files was recognized as packed by 1.4.0-beta. GameGraphics took 3.56 seconds on the second attempt, with neither of the usual model LOD reconciliation counts. The core-rules seed hook also failed to find shipped records because the plugin context identified the archive file as its mod directory. With the existing root cache still in place, both launches subsequently asserted in `Fog/Excel.cpp:180` on `data/global/excel/d2rloader/core-ui/automap.txt` and crashed before the menu. The tested packed layout did not meet the validation or startup criteria. [D2RLoader packaging documentation](https://d2rloader.net/docs.html#mod-author-tools)

## Independently verified 2.5D LOD table

The folder-style mod can render from its existing `model_lod_desc.bin` for the 2.5D assets installed through a directory junction. The prototype checked every file path, size, Granny header checksum, model type, LOD slot, and mesh description against the shipped metadata before launch. The stronger repeat also calculated every model's payload CRC. A deliberately changed header failed validation before launch.

After validation, the prototype removed only the already checked 2.5D paths from the two saved-record inputs. It kept the three other PD2R entries in the usual D2RCore path. The normal loader and plugin binaries started each trial. The fresh run also began without a game-root records file. Fall of Caldeum and the Canyon of Sescheron rendered in HD on Hell, and the captured runs showed no model preparation step or Streamer assertions.

| D2RLoader 1.4.0-beta trial | Validation and staging | Loader startup | Total |
| --- | ---: | ---: | ---: |
| Existing 2.5D junction, header validation | 1.78 s | 15.07 s | 16.85 s |
| Existing 2.5D junction, full payload CRC | 2.30 s | 11.93 s | 14.23 s |
| Newly copied 2.5D models, full payload CRC and fresh cache | 8.93 s | 11.67 s | 20.60 s |

A supported version needs an installer-managed junction, verification against the installed release manifest, and a transactional handoff to the active mod. A launcher could start validation during readiness and reuse it for Play only while the validated directory and metadata are unchanged. That requires a change-invalidation test and a fallback to the existing loader path. These experiments used the exact `next` LOD table for the installed build and restored the normal layout after testing.

## Plugin signature scans

An x64 SSE2 prefilter checks two fixed bytes at sixteen candidate offsets at a time and passes each match to the existing full-pattern check. On the 1.4 game image it produced the same match counts and first offsets as the original scanner for 317 PD2R pattern literals, including patterns with wildcards. Standalone scan time fell from 2.54–2.67 seconds to 0.31–0.32 seconds.

The original-scanner rebuild matched the four installed PD2R DLLs byte for byte. The comparison used the same build inputs with the candidate scanner in those four DLLs. All 15 mod plugins loaded, and core-rules installed 142 of 142 skills in each run.

| Scanner with full 2.5D verification before launch | GameServices | Loader startup | Total including validation and staging |
| --- | ---: | ---: | ---: |
| Original, matched rebuild | 8.37 s | 14.07 s | 16.74 s |
| SSE2 prefilter | 6.87 s | 12.25 s | 14.84 s |
| SSE2 prefilter, repeat | 6.25 s | 11.65 s | 14.09 s |

The earlier unpaired warm run with stock plugins took 11.93 seconds in the loader and 14.23 seconds total. The same-build comparison shows a reduction in GameServices. Startup outside that phase varied between runs.

## Validation during startup

A Slot5 prototype combined the faster scanner with the independently verified 2.5D table. A worker began validation alongside the launcher. At the end of core-ui initialization, the plugin let the worker finish updating the game-root records before D2RCore read them. The shipped records and LOD table remained intact. The worker removed only the verified namespace and kept the other three records on D2RCore's regular validation path. The timings use the loader's startup-complete marker and include validation running during startup.

| Trial | Worker finished validation | Records handoff | Startup |
| --- | ---: | ---: | ---: |
| Warm junction, full payload CRC | ~2.4 s | ~6.0 s | 11.48 s |
| Newly copied model files and absent root cache, full payload CRC | 10.82 s | 11.75 s | 17.93 s |
| Separate newly copied files and absent root cache, header and size checks | 9.34 s | 12.82 s | 18.64 s |
| Warm junction, process priority control | 2.51 s | 6.11 s | 13.06 s |
| Warm junction, temporary high process priority | 2.38 s | 5.81 s | 11.37 s |
| Warm junction, temporary high process priority repeat | 2.58 s | 6.28 s | 12.21 s |

The first overlap run encountered an older root inventory with 1,110 extra entries in the owned namespace. It fell back to standard validation and started in 26.11 seconds. The subsequent experiment matched all active 2.5D records against the shipped inventory and allowed obsolete entries in the same namespace to be discarded. The full validation warm and fresh runs reached startup complete without a Streamer assertion. The process priority change stayed within the normal warm-run variance on repeat. The earliest warm and fresh startup times remain above ten seconds.

## Remaining startup cost

In the 11.48-second warm run, GameServices took 6.42 seconds. The loader spent 6.13 seconds of that phase loading plugins and installing mutations. The startup-thread stacks repeatedly entered D2RCore at +0xa2125 and +0xa1b83 during this interval. On the matching image, the first path enables one inline hook at a time, and the second calls `CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD)`, `SuspendThread` and `GetThreadContext`. After applying the hook, the first routine resumes the threads. The warm core-rules log shows repeated 30–40 ms steps around individual hook installs.

The supported MutationService transaction queues its inline hooks and applies them after one process-thread snapshot. Replacing four immediate loot-rule installs with one transaction, then retrieving the three original trampolines, preserved the nine loot rules and the 142 installed skills in both runs. The test sequence was control 12.07 s, batch 11.92 s, batch 11.70 s, control 11.87 s. The average difference was 0.16 s. This measures one group under the same warm overlap path. Additional groups need a dependency audit before they can be batched, especially where later installation checks depend on earlier hooks.

GameGraphics took 2.64 seconds in the same warm run. After removing redundant model I/O, 12 of 18 captured samples before the LOD removal message were in NVIDIA's driver via `_nvngx.dll` and `D2RCore_InitializeNgxD3D12`. Early NVAPI and CUDA initialization returned success in about 15–16 ms but left the actual graphics phase at 2.56 seconds versus 2.75 on the paired control. End-to-end startup was 12.56 versus 12.31 seconds. Adding process-local lazy CUDA library loading took 12.00 seconds with 2.65 seconds in GameGraphics. Compiling all 193 Excel BINs in advance also failed to improve startup. That pair took 12.40 and 13.70 seconds. The test kept the player's graphics settings.

A production validation handoff needs to bind the verified directory and metadata to the active install snapshot, detect edits and interrupted updates, and reliably fall back before D2RCore reads the cache. The test used a closed slot with exclusive access. The faster scanner was a local build override of the pinned toolkit. Shipping it requires a maintained source integration with the same guarded signature checks.

## Regression context and runtime work

The earlier fixes covered the bulk model preparation hang on real files, stale-record refresh, and keeping the installed LOD table in sync with changed map geometry. The slow launches here reached startup complete with the shipped model records accepted and no bulk model preparation. [#2732](https://github.com/synpoox/pd2-resurrected/issues/2732) · [#2735](https://github.com/synpoox/pd2-resurrected/pull/2735) · [#2747](https://github.com/synpoox/pd2-resurrected/pull/2747) · [#3043](https://github.com/synpoox/pd2-resurrected/issues/3043) · [#3067](https://github.com/synpoox/pd2-resurrected/issues/3067)

A change to D2RCore's reconciliation loop would need loader source. The public loader repository distributes binaries. PD2R can use the read-only prewarm tool today. The stronger prototype shows that PD2R can verify its own installed models in parallel and avoid redundant serial reads while retaining the validated shipped descriptions. The installer and launcher would need to own validation, cache invalidation and fallback before using that approach on player installations. [D2RLoader repository](https://github.com/D2RLoader/D2RLoader)

For each production candidate, repeat the junction and ordinary-file runs with current records, no root cache, and an older install's records. Check the removal and addition counts, verify that an updated secondary LOD is detected, scan the loader and Blizzard logs for the historical Streamer assertions, and inspect representative 2.5D maps in HD on Hell.
