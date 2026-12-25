// Automap rows of one level (#2346, 2.5D track #2319). D2R looks a revealed tile's automap cel up by its level's type
// only: the room reveal (93847 0xd5160) calls the lookup 0x32bdf0 (levelType, tileType, style, sequence) -> cel or -1,
// which reads automap.txt's rows of that type with no level check. Level 170 (PD2's Dclone fort, the 2.5D test level)
// shares type 26 "4 Town" with the Pandemonium Fortress (103), and every wall key of 170 is also a fortress.ds1 key, so
// an automap.txt row would draw on 103 too; a level type of its own gets no automap block (36 types, phase2c-automap.md).
//
// No SDK service covers automap lookups or room reveals (LifecycleService only reports the level change, after the
// fact), so one hook on the lookup, found by signature: for type 26 while the local player stands in level 170 its wall
// keys answer from Rows; every other call goes to D2R untouched. The reveal walks the rooms around the player, so the
// player's level is the tile's level. Client only: the lookup runs in the client's automap update.
//
// Rows: MXL2012-D2R tools/automap_rows.py's "4 Town" template cels (D2R's plain wall set: wr 20, wl 21, wbl 22, wtr 23,
// wtlr 24, wbr 25), the cels it adds for a type's wall keys no row covers, for the 14 wall keys of
// pd2r25d/expansion/map/uberdiablolvl.ds1 (lower walls keep no row, as in stock maps).
// shortcut: the keys of today's DS1 of level 170; a new DS1 of the level (#2323) needs them listed again.
//
// Level types 36+ (#2370, as #212 did): D2R's automap knows 36 level types and the lookup indexes its 36-entry tables
// unchecked, so PD2's map types (lvltypes 36-47) answer here from core-ui's custom table
// data/global/excel/d2rloader/core-ui/automap.txt (PD2's AutoMap.txt rows of those types, numbers only), matched the
// way the decompiled lookup matches D2R's rows. PD2's own cels 1499-1575 draw from HD strips Default14/15 (#1601, #2564);
// the map memory rejects a cel at or past the strips' summed frames, so a cel past them would hang the next save (#212).
#include "level_automap.h"
#include "part_registry.h"

#include "level_types_v1.h"
#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <windows.h>

#include <D2RLPlugin/plugin_communication.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <new>

namespace level_automap {

namespace {

constexpr int32_t TestLevel = 170;      // levels.txt PD2R25D UberDiabloLvl
constexpr int32_t SharedLevelType = 26;  // lvltypes Act 4 - Town, also the Pandemonium Fortress's

struct Row {
	int32_t tileType;  // orientation: 1 wl, 2 wr, 3 wtlr, 5 wtr, 6 wbl, 7 wbr
	uint32_t style;
	int32_t sequence;
	int32_t cel;
};
constexpr Row Rows[] = {
	{1, 3, 0, 21}, {1, 3, 1, 21}, {1, 3, 8, 21}, {1, 3, 10, 21}, {1, 3, 12, 21}, {1, 3, 13, 21},
	{2, 3, 0, 20}, {2, 3, 3, 20}, {2, 3, 4, 20}, {2, 3, 5, 20},
	{3, 3, 1, 24}, {5, 3, 1, 23}, {6, 3, 1, 22}, {7, 3, 0, 25},
};

constexpr auto Find(int32_t tileType, uint32_t style, int32_t sequence) noexcept -> int32_t {
	for (const Row& row : Rows) {
		if (row.tileType == tileType && row.style == style && row.sequence == sequence) {
			return row.cel;
		}
	}
	return -1;
}
static_assert(Find(1, 3, 13) == 21 && Find(7, 3, 0) == 25 && Find(2, 3, 1) == -1 && Find(0, 3, 0) == -1);

constexpr int32_t BuiltInTypes = 36;  // D2R's automap blocks: level types 0-35
constexpr int32_t NoCel = -1;
constexpr uint32_t Any = 255;  // Style or StartSequence: any (AutoMap.txt's -1)

// One custom-table row, in its column order.
struct TypeRow {
	uint32_t levelType, tileType, style, start, end, celCount, cel[4];
};

// D2R's match over a type's rows: the first row with this tile, style (255: any) and sequence (start 255: any, else
// start..end) gives cels[Roll(seed) % count]; a row without cels, or no row, gives -1.
constexpr auto FindTypeCel(const TypeRow* rows, size_t count, int32_t levelType, int32_t tileType, uint32_t style,
                           int32_t sequence, uint32_t* seed) noexcept -> int32_t {
	for (size_t i = 0; i < count; ++i) {
		const TypeRow& r = rows[i];
		if (static_cast<int32_t>(r.levelType) != levelType || static_cast<int32_t>(r.tileType) != tileType ||
		    (r.style != Any && r.style != style) ||
		    (r.start != Any && (sequence < static_cast<int32_t>(r.start) || sequence > static_cast<int32_t>(r.end)))) {
			continue;
		}
		if (r.celCount == 0 || r.celCount > std::size(r.cel)) {
			return NoCel;
		}
		const uint64_t s = static_cast<uint64_t>(seed[0]) * 0x6ac690c5ULL + seed[1];  // d2r::Roll
		seed[0] = static_cast<uint32_t>(s);
		seed[1] = static_cast<uint32_t>(s >> 32);
		return static_cast<int32_t>(r.cel[seed[0] % r.celCount]);
	}
	return NoCel;
}
constexpr TypeRow CheckRows[] = {
	{36, 1, 2, 255, 255, 1, {100, 0, 0, 0}},  // any sequence
	{36, 1, 2, 255, 255, 1, {999, 0, 0, 0}},  // shadowed: the first match wins
	{36, 0, 255, 5, 7, 2, {200, 201, 0, 0}},  // any style, sequences 5-7, two cels
	{37, 0, 0, 0, 255, 0, {0, 0, 0, 0}},      // no cel
};
constexpr auto Check(int32_t type, int32_t tile, uint32_t style, int32_t sequence, uint32_t lo = 0) -> int32_t {
	uint32_t seed[2] = {lo, 0};
	return FindTypeCel(CheckRows, std::size(CheckRows), type, tile, style, sequence, seed);
}
static_assert(Check(36, 1, 2, 9) == 100 && Check(36, 1, 3, 9) == NoCel);
static_assert(Check(36, 0, 9, 5) == 200 && Check(36, 0, 9, 6, 1) == 201);  // seed {1, 0} rolls odd: the second cel
static_assert(Check(36, 0, 9, 4) == NoCel && Check(36, 0, 9, 8) == NoCel && Check(37, 0, 0, 3) == NoCel);
static_assert(Check(38, 1, 2, 9) == NoCel);

struct TypeRows {
	uint32_t count;
	TypeRow* rows;
};
std::atomic<const TypeRows*> g_typeRows {nullptr};
std::atomic<uint32_t> g_typeAsked {0}, g_typeDrawn {0}, g_notReady {0};
// shortcut: our own roll seed, not D2R's automap seed (no signature for it); only which of a row's cels shows varies
uint32_t g_seed[2] = {0x2370u, 0};
const D2RL::CustomTableService* g_tables = nullptr;
D2RL::CustomTables::TableHandle g_table = D2RL::CustomTables::InvalidHandle;

// Header only: the table still loads when no automap.txt ships (types 36+ then draw nothing).
constexpr char EmptyTable[] = "LevelType\tTileType\tStyle\tStartSequence\tEndSequence\tCelCount\tCel1\tCel2\tCel3\tCel4\n";
constexpr const char* TablePath = "data/global/excel/d2rloader/core-ui/automap.txt";

#define AUTOMAP_COLUMN(n, f) \
	D2RL::CustomTables::ColumnDefinition {.structSize = D2RL::CustomTables::ColumnDefinitionSize, .name = n, \
	                                      .type = D2RL::CustomTables::ColumnType::Dword, \
	                                      .offset = static_cast<uint32_t>(offsetof(TypeRow, f))}
const D2RL::CustomTables::ColumnDefinition Columns[] = {
	AUTOMAP_COLUMN("LevelType", levelType), AUTOMAP_COLUMN("TileType", tileType), AUTOMAP_COLUMN("Style", style),
	AUTOMAP_COLUMN("StartSequence", start), AUTOMAP_COLUMN("EndSequence", end), AUTOMAP_COLUMN("CelCount", celCount),
	AUTOMAP_COLUMN("Cel1", cel[0]), AUTOMAP_COLUMN("Cel2", cel[1]), AUTOMAP_COLUMN("Cel3", cel[2]),
	AUTOMAP_COLUMN("Cel4", cel[3]),
};
#undef AUTOMAP_COLUMN

void __cdecl OnTablesLoaded(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*,
                            void*) noexcept {
	using namespace D2RL::CustomTables;
	TableInfo info {.structSize = TableInfoSize};
	if (g_tables->getTableInfo(context, g_table, TableBank::Rotw, &info) != Result::Success ||
	    info.state != TableState::Ready || info.rowSize != sizeof(TypeRow) ||
	    info.byteCount != static_cast<uint64_t>(info.rowCount) * sizeof(TypeRow)) {
		if (plog::Sample(g_notReady)) {
			plog::Warn("level automap: table not ready (state %u, row size %u): types 36+ draw nothing",
			           static_cast<uint32_t>(info.state), info.rowSize);
		}
		return;
	}
	auto* rows = new (std::nothrow) TypeRows {info.rowCount, new (std::nothrow) TypeRow[info.rowCount > 0 ? info.rowCount : 1]};
	if (rows == nullptr || rows->rows == nullptr) {
		delete rows;
		return;
	}
	if (info.rowCount > 0 &&
	    g_tables->copyRows(context, g_table, TableBank::Rotw, info.revision, rows->rows, info.byteCount) != Result::Success) {
		delete[] rows->rows;
		delete rows;
		plog::Warn("level automap: copying the table failed");
		return;
	}
	// shortcut: the previous snapshot leaks (a few dozen KB per table reload), since a lookup may still read it
	g_typeRows.store(rows, std::memory_order_release);
	plog::Info("level automap: %u rows for level types 36+", rows->count);
}

// 93847 0x32bdf0. The pattern starts past the entry so another hook cannot hide it; one match in the known image.
constexpr const char* Pattern =
	"4c 63 f9 45 8b f1 45 8b e8 44 8b e2 85 c9 0f 84 ?? ?? ?? ?? 48 8d 0d ?? ?? ?? ?? 42 8b 3c f9 42 8b 74 f9 04";
constexpr int32_t PatternOffset = -0x24;
constexpr uint8_t Entry[] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20};

using LookupFn = int32_t (*)(int32_t levelType, int32_t tileType, uint32_t style, int32_t sequence) noexcept;
LookupFn g_lookup = nullptr;
constexpr pd2r::LevelTypesServiceV1 TypesService {.serviceSize = sizeof(pd2r::LevelTypesServiceV1),
                                                 .serviceVersion = pd2r::LevelTypesVersion};
D2RL::Reimplementations::GetLevelIdFromUnitFn g_levelOf = nullptr;
std::atomic<uint32_t> g_asked {0}, g_answered {0};

auto InTestLevel() noexcept -> bool {
	using namespace d2r::rva;
	const d2r::Unit* player =
		d2r::Engine<d2r::Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	return player != nullptr && g_levelOf(player) == TestLevel;
}

auto Lookup(int32_t levelType, int32_t tileType, uint32_t style, int32_t sequence) noexcept -> int32_t {
	if (levelType >= BuiltInTypes) {
		g_typeAsked.fetch_add(1, std::memory_order_relaxed);
		const TypeRows* rows = g_typeRows.load(std::memory_order_acquire);
		const int32_t cel =
			rows != nullptr ? FindTypeCel(rows->rows, rows->count, levelType, tileType, style, sequence, g_seed) : NoCel;
		if (cel != NoCel) {
			g_typeDrawn.fetch_add(1, std::memory_order_relaxed);
		}
		return cel;
	}
	if (levelType == SharedLevelType && InTestLevel()) {
		g_asked.fetch_add(1, std::memory_order_relaxed);
		const int32_t cel = Find(tileType, style, sequence);
		if (cel != -1) {
			g_answered.fetch_add(1, std::memory_order_relaxed);
			return cel;
		}
	}
	return g_lookup(levelType, tileType, style, sequence);
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	if (const HMODULE core = GetModuleHandleA(D2RL::CoreExports::CoreDllName)) {
		g_levelOf = reinterpret_cast<D2RL::Reimplementations::GetLevelIdFromUnitFn>(
			GetProcAddress(core, D2RL::Reimplementations::GetLevelIdFromUnitInfo.name));
	}
	if (g_levelOf == nullptr) {
		std::snprintf(report, size, "FAILED (D2RCore's GetLevelIdFromUnit is missing)");
		return;
	}
	const D2RL::ResourceService* resources = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCustomTableServiceField(g_tables, D2RL::CustomTableServiceRequiredSize) ||
	    context->QueryService(&resources) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasResourceServiceField(resources, D2RL::ResourceServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		g_tables = nullptr;  // the hook still draws level 170's walls; types 36+ answer no cel
	}
	const D2RL::Resources::ResourceRegistration empty {.structSize = D2RL::Resources::ResourceRegistrationSize,
	                                                   .path = TablePath,
	                                                   .bytes = EmptyTable,
	                                                   .byteCount = sizeof(EmptyTable) - 1};
	D2RL::Resources::RegistrationHandle resource = D2RL::Resources::InvalidHandle;
	const D2RL::CustomTables::TableRegistration table {.structSize = D2RL::CustomTables::TableRegistrationSize,
	                                                   .name = "automap",
	                                                   .banks = D2RL::CustomTables::TableBank::Rotw,
	                                                   .rowSize = sizeof(TypeRow),
	                                                   .columns = Columns,
	                                                   .columnCount = static_cast<uint32_t>(std::size(Columns)),
	                                                   .columnStride = D2RL::CustomTables::ColumnDefinitionSize};
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = OnTablesLoaded};
	D2RL::Lifecycle::ListenerHandle listening = D2RL::Lifecycle::InvalidHandle;
	const bool tableOk =
		g_tables != nullptr && resources->registerResource(context, &empty, &resource) == D2RL::Resources::Result::Success &&
		g_tables->registerTable(context, &table, &g_table) == D2RL::CustomTables::Result::Success &&
		lifecycle->registerDataTablesLoadedListener(context, &listener, &listening) == D2RL::Lifecycle::Result::Success;
	uint64_t AutoMapTileLookup = 0;
	if (sigscan::ScanUnique(context->exeBase, Pattern, PatternOffset, &AutoMapTileLookup) != 1 ||
	    std::memcmp(reinterpret_cast<const void*>(context->exeBase + AutoMapTileLookup), Entry, sizeof Entry) != 0) {
		std::snprintf(report, size, "FAILED (the automap tile lookup: signature or entry bytes differ)");
		return;
	}
	if (!context->InstallInlineHook(AutoMapTileLookup, Entry, sizeof Entry, Lookup, &g_lookup)) {
		std::snprintf(report, size, "FAILED (the automap tile lookup hook was refused)");
		return;
	}
	plog::Info("level automap: tile lookup at 0x%llx", static_cast<unsigned long long>(AutoMapTileLookup));
	// Only a live hook opens the levels on types 36+ (core-events leases this); unhooked, D2R's lookup reads past its array
	const D2RL::PluginCommunicationService* comms = nullptr;
	const D2RL::PluginCommunication::PublishServiceRequest publish {
		.structSize = D2RL::PluginCommunication::PublishServiceRequestSize,
		.name = pd2r::LevelTypesName,
		.serviceVersion = TypesService.serviceVersion,
		.tableSize = TypesService.serviceSize,
		.table = &TypesService,
	};
	const bool published =
		context->QueryService(&comms) == D2RL::ServiceQueryResult::Success &&
		D2RL::HasPluginCommunicationServiceField(comms, D2RL::PluginCommunicationServiceRequiredSize) &&
		comms->publishService(context, &publish) == D2RL::PluginCommunication::Result::Success;
	std::snprintf(report, size, "level %d draws its %zu wall keys on the minimap; level types 36+ %s%s", TestLevel,
	              std::size(Rows), tableOk ? "from " : "draw no automap: custom table not registered: ", TablePath);
	if (!published) {
		std::snprintf(report + std::strlen(report), size - std::strlen(report), "; FAILED (%s not published: map levels on "
		              "types 36+ stay closed)", pd2r::LevelTypesName);
	}
}

void Counters(char* out, size_t size) noexcept {
	const TypeRows* rows = g_typeRows.load(std::memory_order_acquire);
	std::snprintf(out, size, "level automap: level %d lookups %u, walls drawn %u; types 36+: %u rows, %u lookups, %u drawn",
	              TestLevel, g_asked.load(), g_answered.load(), rows != nullptr ? rows->count : 0, g_typeAsked.load(),
	              g_typeDrawn.load());
}

}  // namespace level_automap

namespace {

// The 2.5D test level 170 draws its walls on the minimap; the Pandemonium Fortress keeps D2R's (#2346); PD2's map
// level types 36+ draw their automap from core-ui's automap.txt (#2370).
parts::PartReg g_part(140, "automap", level_automap::Install);
parts::CountersReg g_counters(100, level_automap::Counters);

}  // namespace
