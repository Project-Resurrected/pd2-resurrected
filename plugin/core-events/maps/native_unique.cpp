// Native PD2 maps, B5 (#2364): the unique maps' boss deaths and the Outer Void (docs/pd2/map-system-dll.md, section 6;
// docs/research/pd2-native-maps/phase0-runtime.md). Recovered from old core-maps unique_maps.cpp (d50c5ecd^): PD2's
// death handler (0x1037a330) switches on the dead monster's class (0x10378d80); each unique map boss's entry acts only
// while the game's open map is that boss's map (native_unique.h):
// - Zhar's Sanctum: ZharTheMad (0x10376ea0) opens a gold portal to Harrogath at the body and drops a magic grand charm
//   with a skill tab prefix; each of his three mini-bosses (0x10376dc0) drops one, 1 in 2, until Zhar dies. The seals
//   are native_zhar.cpp's.
// - Warlord of Blood: WarlordOfBlood (0x10376fb0) opens the gold portal, drops 2-3 random uniques and kills the
//   `demonpillar`s in his room and the rooms next to it. His arena rooms spawn no monsters (0x1036fef0).
// - Fallen Gardens: Iskatu (0x103774f0) opens the gold portal and drops one of the eight Rainbow Facets; Rakanoth
//   (0x10377490) opens a red portal to the Diamond Gate.
// - Imperial Palace: Kamyr (0x103775b0) opens a red portal into the boss arena and drops a Puzzle Piece; the boss
//   (0x10377670) opens the gold portal and drops a Puzzle Box.
// - City of Ureh: the boss (0x10377270) opens the gold portal and drops 3 random uniques of socketable bases.
// - Na-Krul's Abyss: Na-Krul (0x10378c80) drops 3 random uniques, ethereal.
// - Outer Void: the preset rewrite (0x1038bfc0) puts a random boss of one of three lists on each of the level's three
//   placeholder monsters, at 200/175/150% max life with state `mapevent`'s list, and a red portal on each placeholder
//   object, linked to a spot deeper in the level. A death from the next list steps the level (0x10379170): twice a
//   ghostly portal deeper, then the gold portal; each step drops one of nine uber keys and parts.
//   D2R drops the DS1's placeholder objects (negative ids), so the room populate hook (map_events.cpp) places them (#2477),
//   and its ripple, water rocks and bubbles around the bosses (#2479).
// A portal to a level whose DS1 is not installed is not made (native_open::LevelBuilt): it would crash on entry.
// The trigger is the SDK's monster-death listener (key_drops.cpp); the portal, drop and kill are engine calls, as no SDK
// service makes them at a dead monster. The uniques' bases are read from DataTableService after each table load.
#include "require_entries.h"
#include "native_unique.h"

#include "native_area.h"
#include "native_map.h"
#include "native_open.h"
#include "part_registry.h"
#include "zhar_charm.h"

#include "ai_common.h"
#include "corruption_roll.h"
#include "dropped_unique.h"
#include "log.h"
#include "open_gate.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <iterator>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using namespace native_unique;

constexpr int32_t QualityUnique = 7;
constexpr uint32_t GrandCharm = D2RL::Items::MakeItemCode("cm3");
constexpr uint32_t PuzzlePiece = D2RL::Items::MakeItemCode("lpp");
constexpr uint32_t PuzzleBox = D2RL::Items::MakeItemCode("lbox");
constexpr uint32_t Jewel = D2RL::Items::MakeItemCode("jew");
constexpr int32_t FirstFacet = 392;  // uniqueitems Rainbow Facet, rows 392-399
constexpr int MaxPillars = 32;
// PD2 0x1036fef0: the Warlord's arena in the Hellcave Fortress, subtiles (PD2 182 and native 203 share OffsetX/Y)
constexpr int32_t ArenaX0 = 0x5a10, ArenaX1 = 0x5a88, ArenaY0 = 0x25c2, ArenaY1 = 0x263a;
constexpr auto Overlaps(int32_t lo, int32_t hi, int32_t start, int32_t size) noexcept -> bool {
	return lo < start + size && hi >= start;
}
static_assert(Overlaps(10, 20, 20, 5) && !Overlaps(10, 20, 21, 5) && Overlaps(10, 20, 0, 11) && !Overlaps(10, 20, 0, 10));

// The Outer Void (in act V)
constexpr int32_t OuterVoidAct = 4;
constexpr int32_t UnitObject = 2;
constexpr int32_t MapEventState = 259;  // states `mapevent` (PD2 213)
constexpr int32_t StatDamagePercent = 25, FirstMastery = 329, LastMastery = 332;  // the fire to poison masteries
using native_area::MaterialBossesA;
using native_area::MaterialBossesB;
using native_area::MaterialBossesC;
struct BossList {
	int32_t placeholder;  // lesserhydra1-3
	const int32_t* ids;
	size_t count;
	uint32_t lifePercent;
};
constexpr BossList Bosses[] = {
	{VoidPlaceholderA, MaterialBossesA, std::size(MaterialBossesA), 200},
	{VoidPlaceholderA + 1, MaterialBossesB, std::size(MaterialBossesB), 175},
	{VoidPlaceholderA + 2, MaterialBossesC, std::size(MaterialBossesC), 150}};
// Where the links lead, in subtiles from the level's origin: the three preset portals, then the two ghostly steps
constexpr int32_t Links[][2] = {{0x18 * 5, 0x43 * 5}, {0x41 * 5, 0x86 * 5}, {0xa6 * 5, 0x2c * 5}, {485, 930}, {845, 590}};
// PD2 walks 0x105debc4 in ascending packed-code order after taking CRT rand() modulo its size.
constexpr uint32_t StepDrops[] = {
	D2RL::Items::MakeItemCode("lucb"), D2RL::Items::MakeItemCode("lucc"), D2RL::Items::MakeItemCode("lucd"),
	D2RL::Items::MakeItemCode("cm2f"), D2RL::Items::MakeItemCode("dcbl"), D2RL::Items::MakeItemCode("dcho"),
	D2RL::Items::MakeItemCode("rtmo"), D2RL::Items::MakeItemCode("dcso"), D2RL::Items::MakeItemCode("rtmv")};
// The placeholder objects' spots in voideventmap.ds1 (subtiles from the level's origin), A-C. The DS1 gives them PD2's
// negative ids -310/-309/-308, which D2R drops (#2456), so each room places its own from here (#2477).
// tools/tests/test_native_unique.py checks them against the DS1.
constexpr int32_t VoidPlaceholders[][2] = {{102, 107}, {107, 642}, {634, 198}};
// The DS1's other negative-id objects (#2479), which 0x1038bfc0 leaves as they are: 1.13c reads a DS1 object at preset
// table slot 150 x act + id (D2Common +0x9e2c8), so in this act IV DS1 -436 is ripple (70), -130 water rocks (214),
// -129 water rocks girl (215) and -64 bubbles (212), around the three bosses. {objects row, x, y}, checked by the test.
constexpr int32_t VoidDecorRows[] = {70, 214, 215, 212};
constexpr int32_t VoidDecor[][3] = {
	{70, 324, 691}, {70, 293, 679}, {70, 325, 643}, {70, 351, 684}, {70, 813, 192}, {70, 843, 240}, {70, 865, 236},
	{70, 804, 204}, {70, 817, 249}, {214, 352, 675}, {214, 288, 664}, {214, 81, 327}, {214, 141, 342}, {214, 860, 215},
	{214, 798, 203}, {215, 315, 632}, {215, 114, 362}, {215, 319, 694}, {215, 825, 181}, {215, 825, 237}, {212, 298, 652},
	{212, 351, 676}, {212, 314, 633}, {212, 339, 692}, {212, 110, 366}, {212, 104, 311}, {212, 88, 325}, {212, 137, 323},
	{212, 834, 241}, {212, 864, 226}, {212, 854, 184}};
constexpr uint32_t StepKey = 0x4e4d5653;  // 'NMVS': PD2's game +0x2628 in the Outer Void, 0-3
constexpr uint32_t LinkKey = 0x4e4d6200;  // 'NMb' + link: the linked portal's unit id + 1
constexpr int MaxSpawned = 64;
constexpr int MaxNearUnits = 512;

// D2R's compiled uniqueitems row (348 bytes): 1.13c's to +0x2c, then 4 more bytes before rarity
constexpr uint32_t UniqueRowSize = 348;
constexpr int UqCode = 0x28, UqFlags = 0x2c, UqRarity = 0x34, UqLevel = 0x38;
constexpr uint32_t UqSpawnable = 1;    // PD2 tests the flags for non-zero, in 1.13c the enabled bit
constexpr uint32_t ItemRowSize = 448;  // weapons.bin, armor.bin and misc.bin rows
constexpr int ItemGemSockets = 0x148;  // uint8 gemsockets: 1.13c's +0x138, which PD2's Ureh drop tests
constexpr int MaxBases = 4096;

uint32_t g_anyBases[MaxBases];
int32_t g_anyRows[MaxBases];  // each one's uniqueitems row
uint32_t g_socketBases[MaxBases];
std::atomic<int> g_anyCount {0};
std::atomic<int> g_socketCount {0};
const D2RL::DataTableService* g_tables = nullptr;
std::atomic<bool> g_on {false};

std::atomic<uint32_t> g_deaths {0}, g_portals {0}, g_unbuilt {0}, g_drops {0}, g_pillars {0}, g_voidBosses {0},
	g_voidWarps {0}, g_arenaRooms {0};
std::atomic<uint32_t> g_voidDecor[std::size(VoidDecorRows)] {};

auto Counter(Game* game, uint32_t key) noexcept -> int32_t* {
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

// shortcut: the portal stands at the body, where PD2 first moves it to a free spot (0x10389ad0); move it if a player
// can't reach one
auto Portal(Game* game, Unit* monster, int32_t object, int32_t level) noexcept -> Unit* {
	using namespace d2r::rva;
	if (level != Harrogath && !native_open::LevelBuilt(level)) {
		plog::Warn("unique maps: no portal %d to level %d, its DS1 is not installed (%u)", object, level, ++g_unbuilt);
		return nullptr;
	}
	int32_t xy[2] = {};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(monster, xy);
	Unit* portal = OpenPortalAt(game, d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(monster), object, xy[0], xy[1],
	                            level);
	if (portal != nullptr) {
		plog::Info("unique maps: portal %d to level %d at (%d, %d) (%u)", object, level, xy[0], xy[1], ++g_portals);
	}
	return portal;
}

// shortcut: the item takes the monster's item level, where PD2 names one (99 or 130); D2R's DropItemAt takes none
auto Drop(Game* game, Unit* monster, uint32_t code, int32_t quality, int32_t uniqueRow, uint32_t flags = 0) noexcept -> void {
	using namespace d2r::rva;
	const int32_t row = d2r::Engine<int32_t (*)(uint8_t, uint32_t) noexcept>(d2r::sig::ItemRowByCode)(
		static_cast<uint8_t>(d2r::DataFlag(game)), code);
	if (row < 0) {
		plog::Warn("unique maps: no item \"%.4s\"", reinterpret_cast<const char*>(&code));
		return;
	}
	d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t, int32_t, uint32_t) noexcept>(d2r::sig::DropItemAt)(
		game, monster, row, quality, uniqueRow + 1, flags);
	plog::Info("unique maps: dropped %.4s (quality %d) (%u)", reinterpret_cast<const char*>(&code), quality, ++g_drops);
}

static_assert(offsetof(zhar_charm::ItemRequest, itemLevel) == d2r::rva::DropItemLevel &&
              offsetof(zhar_charm::ItemRequest, prefix) == d2r::rva::DropPrefix);
constexpr int GameItemWord = 0x128;  // the game's u16 that 0x444680 copies into the request

// The charm's own entries, not d2r::sig's: a missing one of those turns the whole `keys` part off (entry_uses.inc), a
// missing one here only the forced prefix. 93847, one match each:
// 0x43de10 (game, room, xy*, out xy*, 1) -> room or null: the free floor spot by a unit, as in invaders.cpp
sigscan::Entry DropSpot {"ItemDropSpot", "nativeunique", sigscan::Kind::Code, 0, 0,
                         "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 57 41 56 41 57 48 83 ec 40 83 b9 24 01 00 00 00"};
// 0x43cd50 (game, request, 0) -> item or null, d2r::sig::ItemSpawn's pattern (inside it: its entry is D2RCore's)
sigscan::Entry SpawnItem {"ItemSpawn", "nativeunique", sigscan::Kind::Code, -20, 0, "80 b9 06 01 00 00 01 41 8b d8"};
sigscan::Entry* const CharmEntries[] = {&DropSpot, &SpawnItem};
bool g_charmOn = false;

// PD2 0x10376ea0 / 0x10376dc0: a magic grand charm at `itemLevel` with a skill tab prefix (zhar_charm.h), its request
// filled and its floor spot found as DropItemAt (0x444680) does; without its entries, an ordinary one from DropItemAt
auto ZharCharm(Game* game, Unit* monster, uint32_t* seed, int32_t itemLevel) noexcept -> void {
	using namespace d2r::rva;
	if (!g_charmOn) {
		Drop(game, monster, GrandCharm, zhar_charm::QualityMagic, -1);
		return;
	}
	const int32_t row = d2r::Engine<int32_t (*)(uint8_t, uint32_t) noexcept>(d2r::sig::ItemRowByCode)(
		static_cast<uint8_t>(d2r::DataFlag(game)), GrandCharm);
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(monster);
	int32_t xy[2] = {}, spot[2] = {};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(monster, xy);
	void* spotRoom = row >= 0 && room != nullptr
	                   ? d2r::Engine<void* (*)(Game*, void*, int32_t*, int32_t*, uint8_t) noexcept>(DropSpot)(
							 game, room, xy, spot, 1)
	                   : nullptr;
	if (spotRoom == nullptr) {
		plog::Warn("unique maps: no floor spot for Zhar's charm (items row %d)", row);
		return;
	}
	const int32_t prefix =
		zhar_charm::SkillTabPrefixes[d2r::RandomBelow(seed, static_cast<uint32_t>(std::size(zhar_charm::SkillTabPrefixes)))];
	zhar_charm::ItemRequest request = zhar_charm::MagicOnFloor(row, itemLevel, prefix);
	request.dropper = monster;
	request.game = game;
	request.x = spot[0];
	request.y = spot[1];
	request.room = spotRoom;
	request.gameWord = At<uint16_t>(game, GameItemWord);
	const Unit* item = d2r::Engine<Unit* (*)(Game*, void*, int32_t) noexcept>(SpawnItem)(game, &request, 0);
	plog::Info("unique maps: Zhar's charm, item level %d, prefix id %d%s (%u)", itemLevel, prefix,
	           item != nullptr ? "" : " FAILED", ++g_drops);
}

// PD2 draws rows at random until one passes (20 tries for the Warlord, 40 for Ureh); here the draw is over the passing
// rows only
auto RandomUniques(Game* game, Unit* monster, uint32_t* seed, uint32_t count, bool socketed) noexcept -> void {
	const uint32_t* bases = socketed ? g_socketBases : g_anyBases;
	const int n = (socketed ? g_socketCount : g_anyCount).load(std::memory_order_acquire);
	if (n <= 0) {
		plog::Warn("unique maps: no random unique bases read");
		return;
	}
	for (uint32_t i = 0; i < count; ++i) {
		Drop(game, monster, bases[d2r::RandomBelow(seed, static_cast<uint32_t>(n))], QualityUnique, -1);
	}
}

// PD2 0x10378c80: the drawn row itself, so its bit in the game's dropped-uniques mask is cleared first, as PD2 does (D2R's
// unique roll refuses a forced row whose bit is set)
auto RandomEtherealUniques(Game* game, Unit* monster, uint32_t* seed, int32_t count) noexcept -> void {
	const int n = g_anyCount.load(std::memory_order_acquire);
	if (n <= 0) {
		plog::Warn("unique maps: no random unique rows read");
		return;
	}
	for (int32_t i = 0; i < count; ++i) {
		const uint32_t pick = d2r::RandomBelow(seed, static_cast<uint32_t>(n));
		const int32_t row = g_anyRows[pick];
		reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(game) + d2r::rva::GameUniquesDropped)[row >> 5] &= ~(1u << (row & 31));
		Drop(game, monster, g_anyBases[pick], QualityUnique, row, d2r::rva::DropFlagEthereal);
	}
}

// PD2 0x10376fb0: the pillars in the Warlord's room and its neighbours, picked first so no kill runs during the walk
auto KillPillars(Game* game, Unit* warlord) noexcept -> void {
	using namespace d2r::rva;
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(warlord);
	void** rooms = nullptr;
	uint32_t count = 0;
	if (room != nullptr) {
		d2r::Engine<void (*)(void*, void***, uint32_t*) noexcept>(d2r::sig::NearRooms)(room, &rooms, &count);
	}
	Unit* found[MaxPillars] = {};
	int n = 0;
	for (uint32_t r = 0; rooms != nullptr && r < count; ++r) {
		for (auto* unit = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::RoomFirstUnit)(rooms[r]); unit != nullptr && n < MaxPillars;
		     unit = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::NextUnitInRoom)(unit)) {
			if (At<int32_t>(unit, UnitType) == UnitMonster && At<int32_t>(unit, UnitClassId) == DemonPillar &&
			    !ai_common::Dead(unit)) {
				found[n++] = unit;
			}
		}
	}
	for (int i = 0; i < n; ++i) {
		ai_common::KillQuietly(game, found[i]);
	}
	g_pillars.fetch_add(static_cast<uint32_t>(n), std::memory_order_relaxed);
	plog::Info("unique maps: %d demon pillars killed in %u rooms", n, count);
}

// PD2 links each Outer Void portal to an `empty` marker (0x1038a510) at the level's origin plus Links[link]; here the
// portal's operate (OuterVoidWarp) moves the player there. The link holds the portal's unit id.
auto Link(Game* game, Unit* portal, int link) noexcept -> void {
	if (int32_t* c = portal != nullptr ? Counter(game, LinkKey + static_cast<uint32_t>(link)) : nullptr; c != nullptr) {
		*c = static_cast<int32_t>(At<uint32_t>(portal, d2r::rva::UnitIdField)) + 1;
	}
}

// The room holding the level's origin plus (dx, dy), its rooms built if needed; x/y get the spot
auto OuterVoidRoom(Game* game, int32_t dx, int32_t dy, int32_t* x, int32_t* y) noexcept -> void* {
	using namespace d2r::rva;
	const auto dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	auto* const* acts = At<void**>(game, GameActs);
	if (acts == nullptr || At<uint64_t>(game, GameActCount) <= OuterVoidAct || acts[OuterVoidAct] == nullptr) {
		return nullptr;
	}
	auto* level = d2r::Engine<uint8_t* (*)(uint8_t, void*, int32_t) noexcept>(d2r::sig::LevelGet)(
		dataFlag, At<void*>(acts[OuterVoidAct], ActDrlg), OuterVoid);
	if (level == nullptr) {
		return nullptr;
	}
	if (At<void*>(level, LevelFirstRoomEx) == nullptr) {
		d2r::Engine<void (*)(uint8_t, void*) noexcept>(d2r::sig::LevelBuild)(dataFlag, level);
	}
	*x = At<int32_t>(level, LevelTileX) * 5 + dx;
	*y = At<int32_t>(level, LevelTileY) * 5 + dy;
	void* roomEx = d2r::Engine<void* (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::LevelRoomExAt)(level, *x / 5, *y / 5);
	return roomEx != nullptr ? d2r::Engine<void* (*)(uint8_t, void*) noexcept>(d2r::sig::RoomExRoom)(dataFlag, roomEx) : nullptr;
}

auto NearUnits(void* room, Unit** out, int max) noexcept -> int {
	using namespace d2r::rva;
	void** rooms = nullptr;
	uint32_t count = 0;
	d2r::Engine<void (*)(void*, void***, uint32_t*) noexcept>(d2r::sig::NearRooms)(room, &rooms, &count);
	int n = 0;
	for (uint32_t r = 0; rooms != nullptr && r < count; ++r) {
		for (auto* unit = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::RoomFirstUnit)(rooms[r]); unit != nullptr && n < max;
		     unit = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::NextUnitInRoom)(unit)) {
			out[n++] = unit;
		}
	}
	return n;
}

// PD2 0x1038bfc0's boss: max life times the list's percent, then state `mapevent` with its list
auto EmpowerBoss(Game* game, Unit* monster, uint32_t lifePercent) noexcept -> void {
	using namespace d2r::rva;
	const auto maxhp = static_cast<uint32_t>(
		d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(monster, StatMaxLife, 0));
	const uint64_t scaled = std::min<uint64_t>(static_cast<uint64_t>(maxhp / 100) * lifePercent, 0x7fffffff);
	// as PD2: only max life rises, life stays as spawned
	d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(monster, StatMaxLife,
	                                                                           static_cast<int32_t>(scaled), 0);
	const int32_t id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(monster, __FILE__, __LINE__);
	void* list = d2r::Engine<void* (*)(int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::NewStatList)(0, 0, UnitMonster, id);
	if (list == nullptr) {
		return;
	}
	d2r::Engine<void (*)(void*, int32_t) noexcept>(d2r::sig::SetListState)(list, MapEventState);
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto set = d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat);
	set(dataFlag, list, StatDamagePercent, 5, 0);
	for (int32_t stat = FirstMastery; stat <= LastMastery; ++stat) {
		set(dataFlag, list, stat, 10, 0);
	}
	d2r::Engine<void (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::AttachStatList)(monster, list, 1);
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateBit)(monster, MapEventState, 1);  // AttachStatList does not (#630)
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateGfxFlag)(monster, MapEventState, 1);
}

// PD2 0x10379170: a death from the list of the level's step makes the next step. False when it does not.
auto OuterVoidStep(Game* game, Unit* monster, int32_t monsterClass) noexcept -> bool {
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(monster);
	if (room == nullptr || !native_area::IsMaterialDropLevel(
		    d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room))) {
		return false;
	}
	int32_t* step = Counter(game, StepKey);
	if (step == nullptr || *step < 0 || *step > 2) {
		return false;
	}
	const BossList& list = Bosses[*step];
	if (std::find(list.ids, list.ids + list.count, monsterClass) == list.ids + list.count) {
		return false;
	}
	const int done = (*step)++;
	plog::Info("unique maps: Outer Void step %d by monster %d", done + 1, monsterClass);
	// shortcut: the monster's item level, where PD2 drops at 130; these keys and parts roll no stats
	Drop(game, monster, StepDrops[static_cast<size_t>(RollRand()) % std::size(StepDrops)], d2r::rva::QualityNormal, -1);
	if (done < 2) {
		Link(game, Portal(game, monster, GhostlyPortal, OuterVoid), 3 + done);
	} else {
		Portal(game, monster, GoldPortal, Harrogath);
	}
	return true;
}

auto OuterVoidPreset(Game* game, void* room, uint8_t* preset, PresetSpawnFn spawn) noexcept -> bool {
	using namespace d2r::rva;
	const int32_t type = At<int32_t>(preset, PresetType);
	const int32_t id = At<int32_t>(preset, PresetId);
	if (type == UnitObject) {
		if (id < PlaceholderObjA || id > PlaceholderObjA + 2) {
			return false;
		}
		const int32_t x = At<int32_t>(room, RoomX) + At<int32_t>(preset, PresetX);
		const int32_t y = At<int32_t>(room, RoomY) + At<int32_t>(preset, PresetY);
		const int link = id - PlaceholderObjA;
		Unit* portal = OpenPortalAt(game, room, RedPortal, x, y, OuterVoid);
		Link(game, portal, link);
		plog::Info("unique maps: Outer Void portal %d at (%d, %d)%s", link, x, y, portal != nullptr ? "" : " FAILED");
		return false;  // the placeholder itself still spawns, as in PD2
	}
	const BossList* list = nullptr;
	for (const BossList& b : Bosses) {
		list = type == UnitMonster && b.placeholder == id ? &b : list;
	}
	if (list == nullptr) {
		return false;
	}
	// The boss spawns as the preset would (with its minions), then the units that spawn added get the boss's stats
	Unit* before[MaxNearUnits];
	const int had = NearUnits(room, before, MaxNearUnits);
	const int32_t boss = list->ids[static_cast<size_t>(RollRand()) % list->count];  // PD2's rand()
	auto* presetId = reinterpret_cast<int32_t*>(preset + PresetId);
	*presetId = boss;
	spawn(game, room, preset);
	*presetId = id;
	Unit* after[MaxNearUnits];
	const int has = NearUnits(room, after, MaxNearUnits);
	int empowered = 0;
	for (int i = 0; i < has && empowered < MaxSpawned; ++i) {
		if (At<int32_t>(after[i], UnitType) == UnitMonster && std::find(before, before + had, after[i]) == before + had) {
			EmpowerBoss(game, after[i], list->lifePercent);
			++empowered;
		}
	}
	plog::Info("unique maps: Outer Void preset %d became boss %d, %d monsters at %u%% life (%u)", id, boss, empowered,
	           list->lifePercent, ++g_voidBosses);
	return true;
}

void __cdecl ReadUniqueBases(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*,
                             void*) noexcept {
	using namespace D2RL::DataTables;
	g_anyCount.store(0, std::memory_order_release);
	g_socketCount.store(0, std::memory_order_release);
	TableView view {.structSize = TableViewSize};
	// shortcut: the RotW bank's rows only; a base the game's bank lacks drops nothing (Drop's "no item")
	if (g_tables->getTable(context, Bank::Rotw, TableId::UniqueItems, &view) != Result::Success ||
	    view.rowSize != UniqueRowSize || view.rows == nullptr) {
		plog::Warn("unique maps: no uniqueitems rows (row size %u), no random uniques", view.rowSize);
		return;
	}
	int any = 0, socketed = 0;
	for (uint32_t i = 0; i < view.rowCount && any < MaxBases; ++i) {
		const auto* row = static_cast<const uint8_t*>(view.rows) + static_cast<size_t>(i) * UniqueRowSize;
		if (!native_area::DropsAtRandom((At<uint32_t>(row, UqFlags) & UqSpawnable) != 0, At<uint32_t>(row, UqRarity),
		                                At<uint16_t>(row, UqLevel))) {
			continue;
		}
		const uint32_t code = At<uint32_t>(row, UqCode);
		g_anyRows[any] = static_cast<int32_t>(i);
		g_anyBases[any++] = code;
		RowView item {.structSize = RowViewSize};
		if (g_tables->findRowByCode(context, Bank::Rotw, TableId::Items, code, &item) == Result::Success &&
		    item.rowSize == ItemRowSize && item.row != nullptr && At<uint8_t>(item.row, ItemGemSockets) != 0) {
			g_socketBases[socketed++] = code;
		}
	}
	g_anyCount.store(any, std::memory_order_release);
	g_socketCount.store(socketed, std::memory_order_release);
	plog::Info("unique maps: %d of %u uniques can drop at random, %d of them socketable", any, view.rowCount, socketed);
}

void InstallNativeUniquePart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::LifecycleService* lifecycle = nullptr;
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = ReadUniqueBases};
	const bool bases = context->QueryService(&g_tables) == D2RL::ServiceQueryResult::Success &&
	                   D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize) &&
	                   context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	                   D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) &&
	                   lifecycle->registerDataTablesLoadedListener(context, &listener, &handle) ==
	                       D2RL::Lifecycle::Result::Success;
	sigscan::Resolve(CharmEntries, std::size(CharmEntries), context->exeBase, nullptr, 0);
	g_charmOn = true;
	for (const sigscan::Entry* entry : CharmEntries) {
		if (entry->state != sigscan::State::Ok) {
			g_charmOn = false;
			plog::Warn("unique maps: Zhar's charms roll their prefix, %s %s", entry->name, sigscan::StateText(entry->state));
		}
	}
	char zhar[120] = "";
	const bool seals = InstallZhar(context, zhar, sizeof(zhar));
	g_on = true;  // the deaths and presets ride key_drops.cpp's listener and map_open.cpp's preset hook
	std::snprintf(report, size, "unique map deaths and the Outer Void on; random uniques%s; %s%s",
	              bases ? "" : " FAILED (no table or lifecycle service)", zhar, seals ? "" : " FAILED");
}

void NativeUniqueCounters(char* out, size_t size) noexcept {
	char zhar[160] = "";
	ZharCounters(zhar, sizeof(zhar));
	std::snprintf(out, size,
	              "unique maps: %u boss deaths, %u portals (%u to unbuilt levels refused), %u drops, %u pillars killed, %d "
	              "random unique bases, %u Outer Void bosses, %u warps, decor ripple/rocks/rocks girl/bubbles %u/%u/%u/%u, "
	              "%u Warlord arena rooms; %s",
	              g_deaths.load(), g_portals.load(), g_unbuilt.load(), g_drops.load(), g_pillars.load(), g_anyCount.load(),
	              g_voidBosses.load(), g_voidWarps.load(), g_voidDecor[0].load(), g_voidDecor[1].load(),
	              g_voidDecor[2].load(), g_voidDecor[3].load(), g_arenaRooms.load(), zhar);
}

// every engine entry this file and native_zhar.cpp call
sigscan::Entry* const Uses[] = {&d2r::sig::ActSpawnSpot, &d2r::sig::AddUnitEvent, &d2r::sig::AttachStatList,
                                &d2r::sig::ClientMessage, &d2r::sig::DropItemAt, &d2r::sig::GameCounter,
                                &d2r::sig::ItemRowByCode, &d2r::sig::LevelBuild, &d2r::sig::LevelGet,
                                &d2r::sig::LevelRoomExAt, &d2r::sig::NearRooms, &d2r::sig::NewStatList,
                                &d2r::sig::NextUnitInRoom, &d2r::sig::ObjectRecord, &d2r::sig::PortalLevel,
                                &d2r::sig::RoomAtXY, &d2r::sig::RoomExRoom, &d2r::sig::RoomFirstUnit,
                                &d2r::sig::RoomLevelId, &d2r::sig::RoomPortalMark, &d2r::sig::SetListStat,
                                &d2r::sig::SetListState, &d2r::sig::SetObjectMode, &d2r::sig::SetPortalLevel,
                                &d2r::sig::SetStateBit, &d2r::sig::SetStateGfxFlag, &d2r::sig::SetUnitStat,
                                &d2r::sig::SpawnUnit, &d2r::sig::TeleportUnit, &d2r::sig::UnitCoords,
                                &d2r::sig::UnitId, &d2r::sig::UnitRoom, &d2r::sig::UnitSeed, &d2r::sig::UnitStat,
                                &d2r::sig::WarpToLevel, &d2r::sig::UnitDead, &d2r::sig::AiIdle, &d2r::sig::AiUseSkill, &d2r::sig::AiSetDelay, &d2r::sig::SetUnitFlags, &d2r::sig::ModeCmdInit, &d2r::sig::MissileOwner, &d2r::sig::ModeCmdRun, &d2r::sig::ClientUnit,
                                &d2r::sig::RemoveUnit, &d2r::sig::RoomUnitRemoved, &d2r::sig::SoundPacket};
// Order 9: after nativearea (8)
parts::PartReg r9(9, "nativeunique", InstallNativeUniquePart, Uses);
parts::CountersReg c9(9, NativeUniqueCounters);

}  // namespace

namespace native_unique {

auto OpenMap(Game* game) noexcept -> Map {
	return g_on && game != nullptr ? MapOf(native_map::NativeMapLevel(game)) : Map::None;
}

void UniqueMapDeath(Game* game, Unit* monster) noexcept {
	using namespace d2r::rva;
	if (!g_on || game == nullptr || monster == nullptr) {
		return;
	}
	const int32_t monsterClass = At<int32_t>(monster, UnitClassId);
	auto* seed = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(monster);
	if (const int32_t uniques = native_area::EtherealUniques(monsterClass); uniques > 0) {  // PD2 asks for no open map
		++g_deaths;
		RandomEtherealUniques(game, monster, seed, uniques);
		return;
	}
	const Map map = OpenMap(game);
	if (map == Map::None) {
		return;
	}
	const bool miniBoss = monsterClass == ZharBigHead || monsterClass == ZharBaboon || monsterClass == ZharCantor;
	if (map == Map::Zhar && (monsterClass == Zhar || miniBoss)) {
		int32_t* progress = Counter(game, ZharProgressKey);
		if (progress == nullptr || *progress >= 4) {
			return;
		}
		++g_deaths;
		if (monsterClass == Zhar) {
			*progress = 4;
			Portal(game, monster, GoldPortal, Harrogath);
			ZharCharm(game, monster, seed, zhar_charm::ZharLevel);
		} else if (d2r::RandomBelow(seed, 2) == 0) {
			ZharCharm(game, monster, seed, zhar_charm::MiniBossLevel);
		}
	} else if ((map == Map::Warlord && monsterClass == Warlord) || (map == Map::Ureh && monsterClass == UrehBoss) ||
	           (map == Map::Imperial && monsterClass == ImperialBoss) || (map == Map::Gardens && monsterClass == Iskatu)) {
		++g_deaths;
		Portal(game, monster, GoldPortal, Harrogath);
		if (monsterClass == Iskatu) {
			const int32_t facet = FirstFacet + static_cast<int32_t>(d2r::RandomBelow(seed, 8));
			const DroppedUniqueHold hold {game, facet};  // PD2 makes it with 0x103841d0 too
			Drop(game, monster, Jewel, QualityUnique, facet);
		} else if (monsterClass == ImperialBoss) {
			Drop(game, monster, PuzzleBox, QualityUnique, -1);
		} else if (monsterClass == Warlord) {
			RandomUniques(game, monster, seed, 2 + d2r::RandomBelow(seed, 2), false);
			KillPillars(game, monster);
		} else {
			RandomUniques(game, monster, seed, 3, true);
		}
	} else if (map == Map::Gardens && monsterClass == Rakanoth) {
		++g_deaths;
		Portal(game, monster, RedPortal, DiamondGate);
	} else if (map == Map::Imperial && monsterClass == Kamyr) {
		++g_deaths;
		// shortcut: PD2 links this portal to an `empty` marker in the arena (0x1038a1f0); here it leads to the arena
		// level's own arrival spot
		Portal(game, monster, RedPortal, ImperialArena);
		Drop(game, monster, PuzzlePiece, QualityUnique, -1);
	} else if (map == Map::OuterVoid && OuterVoidStep(game, monster, monsterClass)) {
		++g_deaths;
	} else {
		return;
	}
	plog::Info("unique maps: monster %d died in unique map %d (%u boss deaths)", monsterClass, static_cast<int>(map),
	           g_deaths.load());
}

auto UniquePreset(Game* game, void* room, uint8_t* preset, PresetSpawnFn spawn) noexcept -> bool {
	const Map map = OpenMap(game);
	if (map == Map::None || room == nullptr || preset == nullptr) {
		return false;
	}
	const int32_t level = d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room);
	if (map == Map::OuterVoid && level == OuterVoid) {
		return OuterVoidPreset(game, room, preset, spawn);
	}
	return map == Map::Zhar && ZharPreset(game, room, preset);
}

auto VoidRoom(Game* game, void* room, int32_t level) noexcept -> void {
	using namespace d2r::rva;
	if (level != OuterVoid || room == nullptr || OpenMap(game) != Map::OuterVoid) {
		return;
	}
	void* drlgRoom = At<void*>(room, RoomDrlg);
	void* drlgLevel = drlgRoom != nullptr ? At<void*>(drlgRoom, DrlgRoomLevel) : nullptr;
	if (drlgLevel == nullptr) {
		return;
	}
	for (int i = 0; i < static_cast<int>(std::size(VoidPlaceholders)); ++i) {
		const int32_t dx = At<int32_t>(drlgLevel, LevelTileX) * 5 + VoidPlaceholders[i][0] - At<int32_t>(room, RoomX);
		const int32_t dy = At<int32_t>(drlgLevel, LevelTileY) * 5 + VoidPlaceholders[i][1] - At<int32_t>(room, RoomY);
		if (dx < 0 || dy < 0 || dx >= At<int32_t>(room, RoomWidth) || dy >= At<int32_t>(room, RoomHeight)) {
			continue;
		}
		// The preset the DS1 would have given the room: only the fields OuterVoidPreset's object branch reads
		alignas(int32_t) uint8_t preset[PresetY + sizeof(int32_t)] = {};
		*reinterpret_cast<int32_t*>(preset + PresetType) = UnitObject;
		*reinterpret_cast<int32_t*>(preset + PresetId) = PlaceholderObjA + i;
		*reinterpret_cast<int32_t*>(preset + PresetX) = dx;
		*reinterpret_cast<int32_t*>(preset + PresetY) = dy;
		OuterVoidPreset(game, room, preset, nullptr);  // the object branch never spawns
	}
	using SpawnFn = Unit* (*)(int32_t, int32_t, int32_t, int32_t, Game*, void*, int32_t, int32_t, int32_t, int32_t) noexcept;
	for (const auto& d : VoidDecor) {
		const int32_t x = At<int32_t>(drlgLevel, LevelTileX) * 5 + d[1], y = At<int32_t>(drlgLevel, LevelTileY) * 5 + d[2];
		if (x < At<int32_t>(room, RoomX) || y < At<int32_t>(room, RoomY) ||
		    x >= At<int32_t>(room, RoomX) + At<int32_t>(room, RoomWidth) ||
		    y >= At<int32_t>(room, RoomY) + At<int32_t>(room, RoomHeight)) {
			continue;
		}
		// a preset object in mode 0, as SpawnObjectAt (map_events.cpp) spawns one
		if (d2r::Engine<SpawnFn>(d2r::sig::SpawnUnit)(UnitObject, d[0], x, y, game, room, 1, 0, 0, 0) != nullptr) {
			const auto* kind = std::find(std::begin(VoidDecorRows), std::end(VoidDecorRows), d[0]);
			++g_voidDecor[kind - std::begin(VoidDecorRows)];
		}
	}
}

auto OuterVoidWarp(Game* game, Unit* player, Unit* portal) noexcept -> bool {
	using namespace d2r::rva;
	if (OpenMap(game) != Map::OuterVoid || player == nullptr || portal == nullptr ||
	    d2r::Engine<uint16_t (*)(Unit*) noexcept>(d2r::sig::PortalLevel)(portal) != OuterVoid) {
		return false;
	}
	const auto id = static_cast<int32_t>(At<uint32_t>(portal, UnitIdField)) + 1;
	for (int link = 0; link < static_cast<int>(std::size(Links)); ++link) {
		const int32_t* c = Counter(game, LinkKey + static_cast<uint32_t>(link));
		if (c == nullptr || *c != id) {
			continue;
		}
		int32_t x = 0, y = 0;
		void* room = OuterVoidRoom(game, Links[link][0], Links[link][1], &x, &y);
		if (room == nullptr) {
			plog::Warn("unique maps: no Outer Void room at link %d", link);
			return false;
		}
		d2r::Engine<void (*)(Game*, Unit*, void*, int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::TeleportUnit)(
			game, player, room, x, y, 0, 0);
		plog::Info("unique maps: Outer Void link %d to (%d, %d) (%u)", link, x, y, ++g_voidWarps);
		return true;
	}
	return false;
}

auto WarlordArenaRoom(Game* game, void* room, int32_t level) noexcept -> bool {
	using namespace d2r::rva;
	if (level != Fortress || room == nullptr || OpenMap(game) != Map::Warlord ||
	    !Overlaps(ArenaX0, ArenaX1, At<int32_t>(room, RoomX), At<int32_t>(room, RoomWidth)) ||
	    !Overlaps(ArenaY0, ArenaY1, At<int32_t>(room, RoomY), At<int32_t>(room, RoomHeight))) {
		return false;
	}
	++g_arenaRooms;
	return true;
}

}  // namespace native_unique
