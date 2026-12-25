// Native PD2 maps, B3 (#2363): the open map's area stats, bosses and drops (docs/research/pd2-native-maps/
// phase0-runtime.md, sections 2-3; the tables are native_area.h). Recovered from old core-maps (d50c5ecd^).
//
// - Area stats (PD2 0x1038b4d0): when a map opens (native_stats.cpp's RouteMapStats) and on Horazon's second map
//   (horazon.cpp), ApplyMapArea rescales this game's monster region of the level and its other levels: density, unique
//   packs, one more group per add-monster stat, fortify. The region is per game (GameMonRegions), never the shared
//   levels row (finding 4).
// - Area level (PD2 0x102fc400): D2R's area monster level 0x508f80 (monster spawns, uniques and item levels read it),
//   hooked on the toolkit's AreaMonsterLevelFn signature, adds slot 1 in a native map level.
// - Drop flags (PD2's drop hook 0x10372180): ItemSpawn's entry is D2RCore's (maps/invaders.cpp), so the flags go on the
//   drop request instead: D2R's DropItemAt 0x444680 (the TC drop's per-item call, which fills the request and ORs its
//   last argument into the request flags) is hooked on the toolkit's signature. A unit dropping in a native map level
//   gets slot 13's chance of the ethereal flag, then the item slot 6's chance to corrupt and slot 11's to socket.
// - Bosses: map_open.cpp's OnPresetSpawn calls MapBossPreset and ExtraBossPreset (one owner per hook site).
// - Deaths: key_drops.cpp's death listener calls MapBossEssenceDrop, MapBossShower, FortifiedXp and MapDeathDrops.
// No PluginSDK service changes a level's monster region, its monster level or a drop request.
#include "require_entries.h"
#include "native_area.h"

#include "native_map.h"
#include "native_stats.h"
#include "part_registry.h"

#include "corruption_roll.h"
#include "death_steps.h"
#include "kill_owner.h"
#include "quantity_drops.h"
#include "log.h"
#include "tc_roll.h"
#include "uber_drops.h"

#include <D2RLPlugin/item.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t StatLevel = 12;
constexpr int MaxEntries = 64;  // native_stats.cpp's list size
// PD2 0x10381580's eight unique maps in its pick order: the item and its uniqueitems row
constexpr struct {
	uint32_t code;
	int32_t row;
} UniqueMaps[] = {{D2RL::Items::MakeItemCode("m33"), 469}, {D2RL::Items::MakeItemCode("m34"), 470},
                  {D2RL::Items::MakeItemCode("m35"), 473}, {D2RL::Items::MakeItemCode("m37"), 490},
                  {D2RL::Items::MakeItemCode("m36"), 489}, {D2RL::Items::MakeItemCode("m38"), 509},
                  {D2RL::Items::MakeItemCode("m39"), 515}, {D2RL::Items::MakeItemCode("m40"), 519}};
constexpr int32_t UniqueMapItemLevel = 131;
// The toolkit's AreaMonsterLevelFn entry, named for test_hook_owners.py's site
sigscan::Entry& AreaMonsterLevel = d2r::sig::AreaMonsterLevelFn;
// mov r11,rsp / push rbp / push rbx / push rsi / push rdi / push r14 / lea rbp,[rsp-0x60] (the signature's 14 bytes before)
constexpr uint8_t DropItemAtEntry[] = {0x4c, 0x8b, 0xdc, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x48, 0x8d, 0x6c, 0x24, 0xa0};

std::atomic<bool> g_on {false};
// Status counters (the game check's proof, read on the status command only)
std::atomic<uint32_t> g_areas {0}, g_areaSkips {0}, g_groups {0}, g_raised {0};
std::atomic<int32_t> g_lastLevel {0}, g_denBefore {0}, g_denAfter {0}, g_groupsBefore {0}, g_groupsAfter {0};
std::atomic<int32_t> g_uMaxBefore {0}, g_uMaxAfter {0};
std::atomic<uint32_t> g_swapped {0}, g_dropped {0}, g_extraBosses {0}, g_lastBoss {0};
std::atomic<uint32_t> g_ethereal {0}, g_corrupted {0}, g_socketed {0}, g_extraDrops {0}, g_statDrops {0}, g_showered {0};
std::atomic<uint32_t> g_uniqueMaps {0}, g_secondXp {0};

using AreaLevelFn = uint64_t (*)(Game* game, int32_t level, uint8_t difficulty, bool expansion) noexcept;
AreaLevelFn g_areaLevelOriginal = nullptr;
using DropItemAtFn = Unit* (*)(Game* game, Unit* unit, int32_t row, int32_t quality, int32_t index, uint32_t flags) noexcept;
DropItemAtFn g_dropOriginal = nullptr;

auto LevelOf(Unit* unit) noexcept -> int32_t {
	using namespace d2r::rva;
	void* room = unit != nullptr ? d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit) : nullptr;
	return room != nullptr ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : -1;
}

// An area slot's value in this game: its first entry, as PD2's getter 0x1038a9e0 reads it; 0 for none.
auto AreaSlot(Game* game, int32_t slot) noexcept -> int32_t {
	native_stats::AreaValue area[MaxEntries];
	const int n = native_stats::AreaEntries(game, area, MaxEntries);
	for (int i = 0; i < n; ++i) {
		if (area[i].slot == slot) {
			return area[i].value;
		}
	}
	return 0;
}

auto Chance(Game* game, int32_t slot) noexcept -> bool {
	const int32_t v = AreaSlot(game, slot);
	return v > 0 && RollRand() % 100 < v;
}

// PD2's 0x1038b4d0 on the level's monster region, in the map's stat order: density (0) and rarity (2) scale by 1 + v/100,
// each add-monster (3) is one more group, fortify (4) scales by v/100. Truncations are PD2's (ftol, then a byte for the
// pack counts). Its monster stats are native_stats.cpp's; area level (1) is AreaMonsterLevelHook's.
auto ApplyArea(Game* game, int32_t level, const native_stats::AreaValue* entries, int count) noexcept -> void {
	using namespace d2r::rva;
	auto* const* regions = At<uint8_t**>(game, GameMonRegions);
	uint8_t* r = regions != nullptr && native_map::IsNativeMapLevel(level) ? regions[level] : nullptr;
	if (r == nullptr) {
		plog::Warn("native map area: no monster region for level %d", level);
		return;
	}
	uint32_t key = native_area::AreaDoneKey(level);
	if (int32_t* done = d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
			reinterpret_cast<uint8_t*>(game) + GameCounters, &key);
	    done != nullptr && !native_area::FirstArea(*done)) {
		plog::Info("native map area: level %d already has the area stats this game (%u skipped)", level, ++g_areaSkips);
		return;
	}
	auto& den = *reinterpret_cast<uint32_t*>(r + RegionMonDen);
	const uint32_t denBefore = den, groupsBefore = r[RegionCount], uMaxBefore = r[RegionBossMax];
	const auto scalePacks = [r](float by) noexcept {
		r[RegionBossMin] = static_cast<uint8_t>(native_area::Scaled(r[RegionBossMin], by));
		r[RegionBossMax] = static_cast<uint8_t>(native_area::Scaled(r[RegionBossMax], by));
	};
	for (int i = 0; i < count; ++i) {
		const int32_t v = entries[i].value;
		switch (entries[i].slot) {
		case native_area::Density:
			den = native_area::Scaled(den, native_area::Plus(v));
			break;
		case native_area::Rarity:
			scalePacks(native_area::Plus(v));
			break;
		case native_area::AddMonster: {
			if (d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(d2r::DataFlag(game), v) == nullptr) {
				plog::Warn("native map area: no monstats row %d to add", v);
				break;
			}
			// PD2 overwrites the 13th group when full but still counts it; the port keeps the count at 13
			const int slot = r[RegionSpawnCount] < RegionMaxGroups ? r[RegionSpawnCount] : RegionMaxGroups - 1;
			uint8_t* g = r + RegionGroups + slot * RegionGroupSize;
			const bool replacing = r[RegionCount] >= RegionMaxGroups;
			r[RegionRarity] = static_cast<uint8_t>(r[RegionRarity] + 1 - (replacing ? g[2] : 0));
			for (int b = 0; b < RegionGroupSize; ++b) {
				g[b] = 0;
			}
			*reinterpret_cast<int16_t*>(g) = static_cast<int16_t>(v);
			g[2] = 1;  // rarity
			g[3] = 1;  // one component pick, all default (PD2's 0x101)
			r[RegionCount] = static_cast<uint8_t>(replacing ? RegionMaxGroups : r[RegionCount] + 1);
			r[RegionSpawnCount] = static_cast<uint8_t>(slot + 1);
			++g_groups;
			break;
		}
		case native_area::Fortify:
			den = native_area::Scaled(den, static_cast<float>(v) / 100.0f);
			scalePacks(static_cast<float>(v) / 100.0f);
			break;
		default:
			break;
		}
	}
	g_lastLevel = level;
	g_denBefore = static_cast<int32_t>(denBefore), g_denAfter = static_cast<int32_t>(den);
	g_groupsBefore = static_cast<int32_t>(groupsBefore), g_groupsAfter = r[RegionCount];
	g_uMaxBefore = static_cast<int32_t>(uMaxBefore), g_uMaxAfter = r[RegionBossMax];
	plog::Info("native map area: level %d density %u -> %u, unique packs %u-%u, groups %u -> %u, area level +%d (%u levels)",
	           level, denBefore, den, r[RegionBossMin], r[RegionBossMax], groupsBefore, r[RegionCount],
	           AreaSlot(game, native_area::AreaLevel), ++g_areas);
}

// PD2's 0x102fc400: a native map level's monster level gets the map's area level on top.
auto AreaMonsterLevelHook(Game* game, int32_t level, uint8_t difficulty, bool expansion) noexcept -> uint64_t {
	const uint64_t base = g_areaLevelOriginal(game, level, difficulty, expansion);
	const int32_t add = game != nullptr && native_map::IsNativeMapLevel(level) ? AreaSlot(game, native_area::AreaLevel) : 0;
	if (add == 0) {
		return base;
	}
	g_raised.fetch_add(1, std::memory_order_relaxed);
	return static_cast<uint32_t>(static_cast<int32_t>(base) + add);
}

// PD2's 0x103816c0: a socketable item that is not a throwing potion, thrown weapon or quiver (item types 38, 48, 56)
// gets 1-2 sockets, a two-handed one 2-4, clamped to what its type allows.
auto SocketDrop(Game* game, Unit* item) noexcept -> bool {
	using namespace d2r::rva;
	const uint8_t* rec = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(
		d2r::DataFlag(game), At<int32_t>(item, UnitClassId));
	const int16_t type = rec != nullptr ? At<int16_t>(rec, ItType) : -1;
	if (rec == nullptr || type == 38 || type == 48 || type == 56 ||
	    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemSocketable)(item) == 0) {
		return false;
	}
	const int32_t low = rec[It2Handed] != 0 ? 2 : 1;
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetItemSockets)(item, low + RollRand() % (low + 1));  // 1-2 or 2-4
	return true;
}

// PD2's drop hook 0x10372180, on the drop request instead of ItemSpawn (see the top)
auto DropItemAtHook(Game* game, Unit* unit, int32_t row, int32_t quality, int32_t index, uint32_t flags) noexcept -> Unit* {
	const bool map = game != nullptr && native_map::IsNativeMapLevel(LevelOf(unit));
	const bool ethereal = map && Chance(game, native_area::EtherealDrop);
	Unit* item = g_dropOriginal(game, unit, row, quality, index, flags | (ethereal ? d2r::rva::DropFlagEthereal : 0u));
	if (map && item != nullptr) {
		// not every item can be ethereal
		g_ethereal += ethereal && d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemIsEthereal)(item) != 0 ? 1 : 0;
		g_corrupted += Chance(game, native_area::CorruptDrop) && CorruptItem(game, item, false) ? 1 : 0;
		g_socketed += Chance(game, native_area::SocketDrop) && SocketDrop(game, item) ? 1 : 0;
	}
	return item;
}

void InstallNativeAreaPart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	using namespace d2r::rva;
	const bool level = context->InstallInlineHook(AreaMonsterLevel.rva, AreaMonsterLevelEntry, sizeof(AreaMonsterLevelEntry),
	                                              AreaMonsterLevelHook, &g_areaLevelOriginal);
	const bool drops = context->InstallInlineHook(d2r::sig::DropItemAt.rva, DropItemAtEntry, sizeof(DropItemAtEntry),
	                                              DropItemAtHook, &g_dropOriginal);
	g_on = true;  // the region, bosses and death drops ride other owners' calls, whichever way the hooks went
	std::snprintf(report, size, "area stats, map bosses and death drops on; area level%s, drop flags%s",
	              level ? "" : " FAILED (bytes differ)", drops ? "" : " FAILED (bytes differ)");
}

void NativeAreaCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "native map area: %u levels, %u repeats skipped (last %d: density %d -> %d, unique packs max %d -> %d, groups %d -> %d), %u "
	              "groups added, %u monster levels raised; bosses: %u swapped (last %u), %u dropped, %u extra; drops: %u "
	              "ethereal, %u corrupted, %u socketed, %u extra, %u from drop stats, %u from boss showers, %u unique maps; %u second XP awards",
	              g_areas.load(), g_areaSkips.load(), g_lastLevel.load(), g_denBefore.load(), g_denAfter.load(), g_uMaxBefore.load(),
	              g_uMaxAfter.load(), g_groupsBefore.load(), g_groupsAfter.load(), g_groups.load(), g_raised.load(),
	              g_swapped.load(), g_lastBoss.load(), g_dropped.load(), g_extraBosses.load(), g_ethereal.load(),
	              g_corrupted.load(), g_socketed.load(), g_extraDrops.load(), g_statDrops.load(), g_showered.load(),
	              g_uniqueMaps.load(), g_secondXp.load());
}

sigscan::Entry* const Uses[] = {&d2r::sig::AreaMonsterLevelFn, &d2r::sig::DropItemAt, &d2r::sig::GameCounter,
                                &d2r::sig::DataTables, &d2r::sig::TcIndexByName, &d2r::sig::TcRecord,
                                &d2r::sig::TcDrop, &d2r::sig::MonsterTcDrop, &d2r::sig::ItemRowByCode,
                                &d2r::sig::SetUnitStat, &d2r::sig::ItemQuality, &d2r::sig::ItemLevel,
                                &d2r::sig::AwardKillXp};
// Order 8: after nativestats (7), whose lists it reads
parts::PartReg r8(8, "nativearea", InstallNativeAreaPart, Uses);
parts::CountersReg c8(8, NativeAreaCounters);

}  // namespace

namespace native_map {

void ApplyMapArea(Game* game, int32_t level) noexcept {
	if (!g_on || game == nullptr) {
		return;
	}
	native_stats::AreaValue area[MaxEntries];
	const int count = native_stats::AreaEntries(game, area, MaxEntries);
	if (count == 0) {
		return;
	}
	ApplyArea(game, level, area, count);
	if (const int16_t* more = native_area::OtherLevels(level); more != nullptr) {
		for (int i = 0; i < 3 && more[i] != 0; ++i) {
			ApplyArea(game, more[i], area, count);  // the other levels of a multi-level map
		}
	}
}

}  // namespace native_map

namespace native_area {

// PD2 0x1038b990 (map_bosses.cpp): a boss placeholder becomes the map's boss before the preset spawns, so slot 5 sees
// the boss's id. The Imperial Boss Map's spawn here and get no extra boss, as 0x1038bfc0 spawns them itself.
auto MapBossPreset(Game* game, void* room, uint8_t* preset, PresetSpawnFn spawn) noexcept -> bool {
	using namespace d2r::rva;
	if (!g_on || game == nullptr || room == nullptr || preset == nullptr || At<int32_t>(preset, PresetType) != UnitMonster) {
		return false;
	}
	const int32_t level = d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room);
	if (!native_map::IsNativeMapLevel(level)) {
		return false;
	}
	const int32_t id = At<int32_t>(preset, PresetId);
	const int32_t imperial = SwapOf(ImperialSwaps, level, id);
	const int32_t boss = imperial != 0 ? imperial : SwapOf(Swaps, level, id);
	if (boss == 0) {
		return false;
	}
	if (boss == Drop) {
		++g_dropped;
		return true;
	}
	*reinterpret_cast<int32_t*>(preset + PresetId) = boss;
	g_lastBoss = static_cast<uint32_t>(boss);
	++g_swapped;
	if (imperial != 0) {
		spawn(game, room, preset);
		return true;
	}
	return false;
}

// PD2's preset wrapper 0x1038bfc0, slot 5: in a native map level with map_glob_extra_boss above 0, a monster preset
// whose id is one of the map bosses spawns a second time.
void ExtraBossPreset(Game* game, void* room, const uint8_t* preset, PresetSpawnFn spawn) noexcept {
	using namespace d2r::rva;
	if (!g_on || game == nullptr || room == nullptr || preset == nullptr || At<int32_t>(preset, PresetType) != UnitMonster ||
	    !IsExtraBoss(At<int32_t>(preset, PresetId)) ||
	    !native_map::IsNativeMapLevel(d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room)) ||
	    AreaSlot(game, ExtraBoss) <= 0) {
		return;
	}
	spawn(game, room, preset);
	++g_extraBosses;
}

// PD2 0x10379400 precedes the generic map drops and has its own class and level gates.
void MapBossEssenceDrop(const DeathContext& death) noexcept {
	using namespace d2r::rva;
	Unit* monster = death.monster;
	if (!g_on || death.game == nullptr || monster == nullptr || death.seed == nullptr) {
		return;
	}
	const int32_t level = LevelOf(monster);
	const int32_t classId = At<int32_t>(monster, UnitClassId);
	const auto roll = [&](uint32_t odds) noexcept { return d2r::RandomBelow(death.seed, odds); };
	if (RollsEssence(level, classId, roll)) {
		DropUniqueAt(death.game, monster, D2RL::Items::MakeItemCode("dcbl"), -1, MaterialItemLevel, QualityNormal);
	}
	if (RollsScarab(level, classId, roll)) {
		DropUniqueAt(death.game, monster, D2RL::Items::MakeItemCode("scrb"), -1, MaterialItemLevel, QualityNormal);
	}
}

void MapBossShower(const DeathContext& death) noexcept {
	if (!g_on || death.game == nullptr || death.monster == nullptr) {
		return;
	}
	const Shower shower = ShowerOf(LevelOf(death.monster), At<int32_t>(death.monster, d2r::rva::UnitClassId));
	if (shower.tc != nullptr) {
		g_showered += static_cast<uint32_t>(TcShower(death.game, death.monster, shower.tc, shower.count));
	}
}

// PD2 0x10379990. The no-experience flag is checked here because D2R checks it in the award's caller (0x588b00)
void FortifiedXp(const DeathContext& death) noexcept {
	using namespace d2r::rva;
	Unit* monster = death.monster;
	if (!g_on || death.game == nullptr || monster == nullptr ||
	    !AwardsTwice(LevelOf(monster), d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(monster, SkirmishStat, 0),
	                 At<int32_t>(monster, UnitClassId), (At<uint32_t>(monster, UnitMainFlags) & UnitNoExperience) != 0)) {
		return;
	}
	if (Unit* killer = pd2::lan::PlayerOwner(death.game, death.event->killer); killer != nullptr) {
		d2r::Engine<void (*)(Game*, Unit*, Unit*) noexcept>(d2r::sig::AwardKillXp)(death.game, killer, monster);
		++g_secondXp;
	}
}

void DropUniqueMap(Game* game, Unit* monster) noexcept {
	auto* seed = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(monster);
	const auto& map = UniqueMaps[d2r::RandomBelow(seed, static_cast<uint32_t>(std::size(UniqueMaps)))];
	// As PD2 does: D2R refuses a forced row whose bit in the game's dropped-uniques mask is set
	reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(game) + d2r::rva::GameUniquesDropped)[map.row >> 5] &= ~(1u << (map.row & 31));
	g_uniqueMaps += DropUniqueAt(game, monster, map.code, map.row, UniqueMapItemLevel) ? 1 : 0;
}

// The unique map roll comes first, for minions and any killer too. The rest is PD2's map block of 0x103799d0, for a
// monster that is not a minion dying in a native map level. Extra drops (the
// monster's own TC once more, 0x103843d0): fortify (skirmish on the monster) always, or 25% for a map boss; the levels
// above; map_glob_dropbonus's v%. Then each drop stat's v x 2 (fortify, not a map boss) or v % drops its TC at the
// monster's level. Rolls use the monster's seed, as PD2's 0x1036f320 does.
void MapDeathDrops(const DeathContext& death) noexcept {
	using namespace d2r::rva;
	Game* game = death.game;
	Unit* monster = death.monster;
	if (!g_on || game == nullptr || monster == nullptr || death.seed == nullptr) {
		return;
	}
	const int32_t level = LevelOf(monster);
	const int32_t classId = At<int32_t>(monster, UnitClassId);
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	const int32_t skirmish = stat(monster, SkirmishStat, 0);
	const int32_t mult = DropRollMultiplier(skirmish, classId);
	if (const char* tc = UniqueMapTc(level, classId); tc != nullptr && (At<uint32_t>(monster, UnitMainFlags) & UnitNoTreasure) == 0) {
		const int64_t odds = TcOdds(static_cast<uint8_t>(d2r::DataFlag(game)), tc, death.players);
		if (odds > 0 && d2r::RandomBelow(death.seed, static_cast<uint32_t>(odds)) < static_cast<uint32_t>(mult)) {
			DropUniqueMap(game, monster);
		}
	}
	if (!native_map::IsNativeMapLevel(level)) {
		return;
	}
	const auto* data = At<const uint8_t*>(monster, UnitData);
	if (data == nullptr || (data[MonDataTypeFlags] & MonTypeMinion) != 0) {
		return;
	}
	Unit* killer = KillerPlayer(death);
	if (killer == nullptr) {
		return;
	}
	struct {
		void* unused;
		Unit* monster;
		Unit* killer;
	} drop {nullptr, monster, killer};
	const auto again = [&]() noexcept {
		d2r::Engine<void (*)(Game*, Unit*, int32_t, void*) noexcept>(d2r::sig::MonsterTcDrop)(game, monster, 0, &drop);
		++g_extraDrops;
	};
	if (skirmish > 0 && (!IsMapBoss(classId) || d2r::RandomBelow(death.seed, 100) < 25)) {
		again();
	}
	for (const int16_t l : ExtraDropLevels) {
		if (l == level) {
			again();
		}
	}
	const int32_t bonus = stat(monster, DropBonusStat, 0);
	if (bonus > 0 && static_cast<int32_t>(d2r::RandomBelow(death.seed, 100)) < bonus) {
		again();
	}
	// shortcut: the item level is the monster's level (PD2 reads it through an import, 0x103a1b00, not traced)
	const int32_t ilvl = stat(monster, StatLevel, 0);
	for (const StatDrop& d : StatDrops) {
		const int32_t v = stat(monster, d.stat, 0);
		if (v <= 0 || static_cast<int32_t>(d2r::RandomBelow(death.seed, 100)) >= v * mult) {
			continue;
		}
		const uint8_t* tc = TcByName(static_cast<uint8_t>(d2r::DataFlag(game)), d.tc);
		if (tc == nullptr) {
			plog::Warn("native map drops: no TC \"%s\"", d.tc);
			continue;
		}
		d2r::Engine<void (*)(Game*, Unit*, Unit*, const uint8_t*, int32_t, int32_t, int32_t, void*, int32_t*, int32_t) noexcept>(
			d2r::sig::TcDrop)(game, monster, killer, tc, 0, ilvl, 0, nullptr, nullptr, 0);
		++g_statDrops;
	}
}

}  // namespace native_area
