# Upstream validation fixtures

From a clean checkout, use Python 3.13 and the public toolkit checkout pinned in [toolkit.version](../../toolkit.version).
Set `D2R_TOOLKIT` to that checkout. The gates and the following unit cases work with an empty game environment and
without internet access. The validation command uses modkit's regular build to copy the committed data, then runs its
table validator against the stock fixture.

```powershell
py -3 tools/upstream_reference.py verify
py -3 tools/pd2_diff.py --scope alpha
py -3 tools/pd2_validate.py .
$env:PYTHONPATH = 'tools/tests'
py -3 -m unittest test_layout test_upstream_reference test_dclone_ring_hd test_hd_unit_copies test_invader_dress test_invaders_hd test_panels test_pd2_25d_automap test_sequence_states_hd test_pd2_25d_art.KeepRimTests
```

The alpha report identifies each mismatching table, row and column. It shows a reference digest for the upstream
value, alongside the current mod value. Use `pd2_diff.py --scope alpha --live` to see upstream values from a local
extract when investigating a difference. A missing row in a one-column parity table is identified by its position
or by a digest of its pairing key. The stock validator uses the line number for fallback rows whose display label
was dropped where the fixture retains line information. An unresolved stock `wanderingmon` link shows its
case-normalized lookup digest. `pd2_validate.py` writes the modkit
validation report into the build output folder.

## Source pins and contents

PD2's source is the mirror's S14P2M2 release, `Season14Patch2Maint2.zip`
(SHA-256 `1d0ab3d38476a6cff094bcf2d05d001dd309670aacb27615f7f5121b861ae2a5`).
The recipe checks the ZIP and all four internal MPQs against [pd2-baseline.json](../../pd2-baseline.json).
It reads the 93 Excel table names from the verified `pd2data.mpq` listfile. That independent inventory is recorded
in the fixture manifest and checked before comparing the mod. [Mirror release](https://github.com/Khazra89/Unofficial-PD2-Client-Mirror/releases/tag/S14P2M2)

D2R's source is a stock 3.3.93847 installation. The recipe reads its build number from CASC and checks for 93847.
The payloads record SHA-256 for the input tables apart from WanderingMon, the DataGuide, localization indexes and
files used by the asset checks. Legacy DCC presence comes from the CASC name inventory. The repaint facts originate
in the project's SHA-addressed art registration records and bind the exact tile groups in the committed registration
manifest.

The [fixture manifest](../../tools/reference/manifest.json) gives each compressed size and SHA-256, plus the
uncompressed JSON checksum for cross-platform reproduction. The loader verifies both checksums. Stock validation
also requires both banks and checks each bank's exact 91-table inventory against a pin in the validator.

| Fixture | Compressed bytes | Coverage and retained facts |
| --- | ---: | --- |
| `parity.json.gz` | 2,706,485 | 93-table inventory, normalized cell digests, projected pairing fields for multi-column tables, row positions or key digests for single-column tables, and stock row counts and fallback findings. The compiler applies the toolkit's spell, rename, numeric reference, property, skill, level and missile remaps before hashing. The gate applies the current deviation ledger and whole-table rules to each candidate. |
| `stock.json.gz` | 1,333,826 | Both banks' schema types, limits and enum codes, reference and engine lookup column slices, stock function maxima, stock exception digests, and per-file string key digests and IDs. Colors, CompCode, ElemTypes, HitClass, MonPlace and StorePage use unordered code membership. WanderingMon uses unordered case-normalized link digests. |
| `checks.json.gz` | 137,358 | The seven CASC-based and four stock-cache cases detailed below. |
| `art.json.gz` | 219,301 | The set of registration record hashes, a digest for the sorted tile membership of each, and any piece tiles that fail the keep-rim rule. |

The fixtures are designed for redistribution as validation metadata. They retain SHA-256 digests, counts, technical
schemas and the row keys or narrow field slices needed for specific lookup and pairing rules. Generation and
offline verification audit ordered slices together across parity and both stock banks. The audit joins by column
name and row position, including complementary headers of different widths and common row prefixes. It checks
the resulting TSVs against 273 published table hashes. Generation also checks ordered reconstructions against
the two local WanderingMon file hashes. MonPreset keeps its Place references and drops its Act column. Panel and HD
generator outputs use digests, and art registration contributes membership digests and keep-rim results.

Parity cells, stock code memberships and WanderingMon links use HMAC-SHA-256 with separately named purposes and
key material from the project's PD2 baseline manifest. This keeps fixture-only lookup digests from acting as a
dictionary join between payloads. WanderingMon retains which normalized IDs a candidate must resolve. The fixture
omits the stock spelling, row number, order and raw file hash in each bank. The audit tests whether a published
WanderingMon file hash can select a row using the retained schema and stock monster IDs. The project context
is public. Given that context and a dictionary, someone can test guessed lookup values. An upstream SHA-256
obtained separately can confirm a guessed small table.
[Repository notice](../../NOTICE.md) · [Blizzard EULA](https://www.blizzard.com/en-us/legal/simple/2c72a35c-bf1b-4ae6-99ec-80624e1b429c/blizzard-end-user-license-agreement)

## Former trusted-only cases

| Cases | Reference and live candidate |
| --- | --- |
| 2 Dclone HD | D2R Diablo's relevant skill and missile links and HD entry digests. The test traverses the real mod missile chains. Ground fire compares stock entity and property digests and the expected copied pillar component digest after the skill-name edit. |
| 2 HD unit copies | Unit digest after changing the machine path, and per-state and per-transition digests outside the intended skill-index edits. |
| 1 Invader legacy dress | Stock COF layers for the current base weapon classes, and DCC name digests for those class, mode and layer tuples. The test traverses current mod token lists and fallback selection. |
| 2 Invader HD | Output digests from running the Invader generator on stock inputs and the mod's attachment tokens, plus D2R player clip membership. The test checks the committed unit, item-machine and state-machine output. |
| 2 panel rebuilds | The two files the altar generator actually writes and the four it writes for controller inventory. The pre-existing synthetic panel tests still exercise the image and DC6 transforms. |
| 1 map tile lookup | Pinned stock level-type DT1 name digests and the two extra paths verified against CASC. The candidate uses committed level types and shipped DT1s. |
| 1 sequence rebuild | Output digests of the configured units and both stock Navi bow machines after running the sequence generator. |
| 1 keep-rim provenance | SHA-addressed registration metadata proves the referenced record contains each tile and marks whether piece art kept its rim. |

Generator checks bind the source generator and any committed inputs used for its output digests. The generation step
reads the actual stock inputs, runs the generator and computes digests of its outputs. The existing synthetic tests
cover isolated behavior. Optional extract and art-build tests already skipped by both tiers in
[the audit](https://github.com/Project-Resurrected/pd2-resurrected/issues/3243#issuecomment-7637908673)
are outside the 12-case migration.

## Maintainer refresh

On a maintainer machine with CascLib, download the pinned ZIP once from the mirror and point the tool at the
existing stock installation and art store. The tool writes an extract in a temporary directory and reads the
original installation and art objects in place. The usual test dependencies are needed for the generator
recipes.

```powershell
py -3 tools/upstream_reference.py generate --pd2-mirror <zip> --d2r-game <install> --art-store <store>
py -3 tools/upstream_reference.py reproduce --pd2-mirror <zip> --d2r-game <install> --art-store <store>
```

`reproduce` regenerates in a temporary directory and checks the uncompressed fixture hashes without changing the
checkout. Both commands compare the original and fixture-based reports in every parity scope and compare all
findings from stock validation. On the original S14 baseline, alpha covers 93 tables with zero open differences
and 15,266 listed differences. Stock validation covers 79 mod tables with zero errors, 324 plugin findings and
204 warnings. The offline tests edit Fire Bolt's mana and a base monster string link in temporary copies. They
also require failure when a bank or its table inventory is incomplete with refreshed checksums, when a fixture
is missing or damaged, and when its compressed checksum is valid but its content checksum is stale.

Refresh on an upstream re-baseline, a change to a comparison input pinned in the fixture, or a change to the art
inputs and registration groups shown above. The gate requests a refresh when row pairing, table ownership or a
mapped column layout changes, or when a previously unmapped property column starts driving an ID remap.
Ordinary table-cell edits and deviation updates compare against the existing fixture. Review manifest changes
and run the offline tests on the resulting checkout. Include the live versus
fixture results in the PR. The fixture supports the one PD2 baseline and one stock build that the project targets.
