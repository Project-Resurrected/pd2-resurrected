// Native PD2 maps, B3 (#2363): the open map's area stats, its bosses and its drops (docs/research/pd2-native-maps/
// phase0-runtime.md, sections 2-3). The tables here have no engine types, so the host check
// (plugin/tests/native_area_check.cpp) runs them; native_area.cpp applies them.
//
// Recovered from old core-maps (d50c5ecd^): map_stats.cpp's ApplyArea, AreaMonsterLevel, OnItemSpawn, the slot 5 extra
// boss and MapDeathDrops (#280, #382, #496), and map_bosses.cpp's swap table (#614). Levels are re-keyed from the
// old port's 138-201 to the native block 171-223 by PD2 level name (files/data levels.txt); monster ids are the
// port's monstats rows, unchanged since. PD2's ids are in the comments.
#pragma once

#include "boss_sets.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace native_area {

// PD2's area slots (itemstatcost `Divide` - 2000), as native_stats.h's Route::Area entries carry them
enum Slot : int32_t {
	Density = 0,      // monster region MonDen x (1 + v/100)
	AreaLevel = 1,    // + v to the level's monster level
	Rarity = 2,       // unique packs (MonUMin/MonUMax) x (1 + v/100); Cartographer's 624 "Uniques" is the same rule
	AddMonster = 3,   // one more monster group, the monstats row v
	Fortify = 4,      // density and unique packs x v/100, plus monster stats (native_stats.cpp)
	ExtraBoss = 5,    // a map boss preset spawns twice
	CorruptDrop = 6,  // v% of the drops corrupted
	SocketDrop = 11,  // v% of the drops socketed
	DropBonus = 12,   // monster stat 399 (native_stats.cpp)
	EtherealDrop = 13,  // v% of the drops ethereal
	Treacherous = 14,   // monster stats (native_stats.cpp)
	NoResists = 100,    // v: Horazon's second map (native_stats.cpp). PD2 writes slot 10, which stat 561 also routes to
};

// PD2's 0x1038b4d0 scaling: (int)(x * by) through ftol, then the region's own width
constexpr auto Scaled(uint32_t x, float by) noexcept -> uint32_t {
	const float f = static_cast<float>(x) * by;
	return f <= 0.0f ? 0u : static_cast<uint32_t>(static_cast<int32_t>(f));
}
constexpr auto Plus(int32_t v) noexcept -> float {
	return static_cast<float>(v) / 100.0f + 1.0f;
}

// A level's monster region takes the map's area stats once per game (#2414): a second map, or Horazon's portal, to a
// level that already has them would stack density, packs and groups. 'NMA' and the level is the game counter that marks
// it (native_stats.cpp's lists use 'NM' + m/p/r/M/P/R, native_map.h 'NMLV'/'NMTR'/'NMOW'). A second, different map
// on the same level in one game keeps the first map's area stats.
constexpr auto AreaDoneKey(int32_t level) noexcept -> uint32_t {
	return 0x4e4d4100u | static_cast<uint32_t>(level & 0xff);
}
// True the first time, and marks the counter
constexpr auto FirstArea(int32_t& mark) noexcept -> bool {
	const bool first = mark == 0;
	mark = 1;
	return first;
}

// --- The boss swap (map_bosses.cpp, PD2 0x1038b990 and 0x1038bfc0's own branches) -----------------------------------

inline constexpr int32_t PlaceholderA = 755, PlaceholderB = 756, PlaceholderC = 757;  // lesserhydra1-3 (PD2 0x2e2-0x2e4)
inline constexpr int32_t PlaceholderMon = 803;  // monhydra1 (PD2 0x312)
inline constexpr int32_t Drop = -1;             // the preset does not spawn (0x1038b990 returns 0)

struct Swap {
	int16_t level, placeholder, boss;  // boss: a monstats row or Drop
};
// Row ids count monstats rows without the `Expansion` divider, as the game does (tools/tests/test_native_map_bosses.py).
// Native level (PD2 level): PD2 monster. PD2's maps cut from the native block (Monastery 152/153) are not listed.
inline constexpr Swap Swaps[] = {
	{171, PlaceholderA, 1043},  // 174 Ruined Cistern: 1026 lernaeanhydra2
	{172, PlaceholderA, 900},   // 139 Siege Map: 883 SiegeBoss
	{173, PlaceholderA, 901},   // 141 Sewers: 884 SewerBoss
	{174, PlaceholderA, 817},   // 142 Arcane: 800 ArcaneBoss
	{175, PlaceholderA, 767},   // 143 Kurast: 750 unravelerboss
	{176, PlaceholderA, 772},   // 144 River Of Blood: 755 baalminionboss
	{176, PlaceholderB, 770},   //   and 753 griswoldmap
	{177, PlaceholderA, 763},   // 145 Lava: 746 megademonboss
	{178, PlaceholderA, 878},   // 146 Ice Map: 861 IceBoss
	{179, PlaceholderA, 981},   // 147 Desert Map: 964 MarketBoss
	{180, PlaceholderA, 896},   // 148 Jungle Map: 879 torajanBoss
	{181, PlaceholderA, 826},   // 149 Fortress Map: 809 BastionBoss
	{182, PlaceholderA, 899},   // 150 Throne Map: 882 ThroneBoss
	{183, PlaceholderA, 887},   // 151 Tomb Map: 870 TombBoss
	{184, PlaceholderA, 843},   // 154 Graveyard Map: 826 CowBoss
	{185, PlaceholderA, 910},   // 155 Caldeum Map: 893 act2hireTraitorBoss
	{186, PlaceholderA, 911},   // 156 Pandemonium Map: 894 archerBoss
	{187, PlaceholderA, 932},   // 158 Spider Map: 915 spiderboss
	{188, PlaceholderA, 980},   // 160 Frozen Forest Map: 963 CanyonBoss
	{190, PlaceholderA, 764},   // 165 Hole of Terror: 747 fingermageboss
	{191, PlaceholderA, 1014},  // 167 Library Map: 997 doomknight3LibraryBoss
	{192, PlaceholderA, 1013},  // 169 Westmarch Map: 996 westmarchMapBoss
	{193, PlaceholderA, 1015},  // 170 Crypts Map: 998 leoricMapBoss
	{195, PlaceholderA, 1017},  // 172 Black Abyss Map: 1000 siegebeastMapBoss
	{196, PlaceholderA, 1042},  // 175 Ashen Plains Map: 1025 AshenBoss
	{197, PlaceholderA, 1075},  // 176 Zhar Library: 1058 ZharTheMad
	{198, PlaceholderA, 1079},  // 177 Zhar Rivers: 1062 ZharMiniBossBaboon
	{199, PlaceholderA, 1080},  // 178 Zhar Ice: 1063 ZharMiniBossCantor
	{200, PlaceholderA, 1078},  // 179 Zhar Kurast: 1061 ZharMiniBossBigHead
	{202, PlaceholderA, 1109},  // 181 Hellcaves: 1092 WarlordMiniBossShaman
	{203, PlaceholderA, 1077},  // 182 Hellcave Fortress: 1060 WarlordOfBlood
	{203, PlaceholderB, 1074},  //   1057 demonpillar
	{203, PlaceholderC, 1110},  //   1093 WarlordMiniBossDefiler
	{204, PlaceholderA, 1113},  // 183 Fallen Gardens: 1096 Rakanoth
	{204, 908, Drop},           //   891 dcloneskmage_pois does not spawn
	{205, PlaceholderA, 1111},  // 184 Diamond Gate: 1094 Iskatu
	{207, PlaceholderA, 1120},  // 187 Kanemith Dungeon: 1103 KanemithBoss
	// 192 Imperial Palace Map: 1148 ImperialPalaceMiniBoss. 0x1038bfc0 spawns him on a free spot (0x1038a0d0) itself.
	// shortcut: here the preset spawns him
	{210, PlaceholderA, 1165},
	{211, PlaceholderA, 1166},  // 193 Halls of Torture Map: 1149 TortureHallsBoss
	{213, PlaceholderA, 1188},  // 195 Ureh City Map (0x1038bfc0): 1171 UrehHydra
	{213, PlaceholderB, 1189},  //   1172 UrehRanger
	{213, PlaceholderC, 1192},  //   1175 CityofUrehMiniBoss
	{214, PlaceholderA, 1191},  // 196 Nemyr Monastery Map (0x1038bfc0): 1174 CityofUrehBoss
	{215, PlaceholderA, 1212},  // 197 Djinns Domain Map: 1195 DjinnLightBoss
	{216, PlaceholderA, 1213},  // 198 Djinns Domain Red Map: 1196 DjinnDarkBoss
	{217, PlaceholderA, 1212},  // 199 Djinns Domain Boss Map: 1195 DjinnLightBoss
	{218, PlaceholderA, 1211},  // 200 Na-Krul's Abyss Map: 1194 NaKrulBoss
	{219, PlaceholderA, 1209},  // 201 Kyovoshad Map: 1192 KyovoshadBoss
	{220, PlaceholderA, 1258},  // 207 Tomb Event Map: 1241 TombEventBoss
	{221, PlaceholderA, 1259},  // 208 Poisoned Well Map: 1242 PoisonedWellBoss
	{222, PlaceholderA, 1257},  // 209 Dark Temple Map: 1240 DarkTempleBoss
	{223, PlaceholderA, 1260},  // 210 Descent Map: 1243 DescentBoss
};
// 194 Imperial Boss Map: 0x1038bfc0 spawns these itself and returns 0, so they get no extra boss
inline constexpr int32_t ImperialBossRoom = 212;
inline constexpr Swap ImperialSwaps[] = {
	{ImperialBossRoom, PlaceholderA, 1185},    // 1168 ImperialPalaceBossJerhyn
	{ImperialBossRoom, PlaceholderB, 1183},    // 1166 ImperialPalaceBoss
	{ImperialBossRoom, PlaceholderC, 1181},    // 1164 ImperialPalaceBossMinion
	{ImperialBossRoom, PlaceholderMon, 1181},  // 1164 ImperialPalaceBossMinion
};

// The boss a level's preset becomes, Drop, or 0 when it is no placeholder there
template <size_t N>
constexpr auto SwapOf(const Swap (&swaps)[N], int32_t level, int32_t id) noexcept -> int32_t {
	for (const Swap& s : swaps) {
		if (s.level == level && s.placeholder == id) {
			return s.boss;
		}
	}
	return 0;
}

// --- Multi-level maps (PD2's use handler 0x383060 by entry level): the area stats go on every level ----------------

struct MultiLevel {
	int16_t entry, more[3];
};
inline constexpr MultiLevel MultiLevels[] = {
	{189, {190}},            // Realm of Terror (164-165)
	{194, {195}},            // Sanctuary of Sin (171-172)
	{206, {207}},            // Steppes of Daken-Shar (186-187)
	{197, {198, 199, 200}},  // Zhar's Sanctum (176-179)
	{202, {203}},            // Warlord of Blood (181-182)
	{204, {205}},            // Fallen Gardens (183-184)
	{210, {212}},            // Imperial Palace (192, 194)
	{213, {214}},            // City of Ureh (195-196)
	{215, {216, 217}},       // Djinn's Domain (197-199)
};
constexpr auto OtherLevels(int32_t entry) noexcept -> const int16_t* {
	for (const MultiLevel& m : MultiLevels) {
		if (m.entry == entry) {
			return m.more;
		}
	}
	return nullptr;
}

// --- The death drops (PD2 0x103799d0); the boss sets are common/boss_sets.h ------------------------------------------

// 0x10379400 takes the first matching set and rolls once from the dead monster's seed.
constexpr auto EssenceDropOdds(int32_t monsterClass) noexcept -> uint32_t {
	constexpr struct {
		std::span<const int32_t> ids;
		uint32_t odds;
	} groups[] = {{MaterialBossesA, 11}, {MaterialBossesB, 25}, {MaterialBossesC, 15}, {MaterialBossesD, 20}};
	for (const auto& group : groups) {
		if (std::find(group.ids.begin(), group.ids.end(), monsterClass) != group.ids.end()) {
			return group.odds;
		}
	}
	return 0;
}

// PD2's map death classifier includes the bonus maps and Uber areas.
// Its shipped levels translate by name to the contiguous block 170–231 in merge/ids-levels.tsv.
constexpr auto IsMaterialDropLevel(int32_t level) noexcept -> bool {
	return level >= 170 && level <= 231;
}

constexpr auto RollsEssence(int32_t level, int32_t monsterClass, auto rollBelow) noexcept -> bool {
	const uint32_t odds = IsMaterialDropLevel(level) ? EssenceDropOdds(monsterClass) : 0;
	return odds != 0 && rollBelow(odds) == 0;
}

// The same handler's own roll for the Horadrim Scarab (`scrb`): sets B, C and D, none for A
constexpr auto ScarabDropOdds(int32_t monsterClass) noexcept -> uint32_t {
	return In(MaterialBossesB, monsterClass) || In(MaterialBossesC, monsterClass) ? 15 : IsDungeonBoss(monsterClass) ? 6 : 0;
}
constexpr auto RollsScarab(int32_t level, int32_t monsterClass, auto rollBelow) noexcept -> bool {
	const uint32_t odds = IsMaterialDropLevel(level) ? ScarabDropOdds(monsterClass) : 0;
	return odds != 0 && rollBelow(odds) == 0;
}
inline constexpr int32_t MaterialItemLevel = 130;  // both rolls' item level

// A boss death's loot shower on top of its own drop (tc_roll.h's TcShower)
struct Shower {
	const char* tc;
	int32_t count;
};
inline constexpr int32_t DjinnBosses[] = {1212, 1213};  // DjinnLightBoss, DjinnDarkBoss
inline constexpr int32_t TombEventBoss = 1258;          // the Bitter Depths
// The dungeons' from 0x10379470 (TCs 1036 and 1035), in its map areas; the others from 0x10378c30, anywhere, by the boss's
// own Hell TC (tools/tests/test_native_map_bosses.py checks it against monstats)
constexpr auto ShowerOf(int32_t level, int32_t monsterClass) noexcept -> Shower {
	if (IsMaterialDropLevel(level) && IsDungeonBoss(monsterClass)) {
		return {"T4FinalMapBoss", 60};
	}
	if (IsMaterialDropLevel(level) && In(DungeonMidBosses, monsterClass)) {
		return {"T4MidMapBoss", 30};
	}
	if (In(DjinnBosses, monsterClass)) {
		return {"Map Boss T2", 60};
	}
	return monsterClass == TombEventBoss ? Shower {"Map Boss T3", 60} : Shower {nullptr, 0};
}

// PD2 0x10379990: a fortified monster that is no map boss gives its kill experience once more, unless it gives none
constexpr auto AwardsTwice(int32_t level, int32_t skirmish, int32_t monsterClass, bool noExperience) noexcept -> bool {
	return IsMaterialDropLevel(level) && DropRollMultiplier(skirmish, monsterClass) == 2 && !noExperience;
}

// PD2 0x10379e3c: the odds-only TC of the unique map roll, for every kill in its map areas, minions included
constexpr auto UniqueMapTc(int32_t level, int32_t monsterClass) noexcept -> const char* {
	return !IsMaterialDropLevel(level)                               ? nullptr
	       : IsTierBoss(monsterClass) || IsDungeonBoss(monsterClass) ? "Unique Map MapBoss"
	                                                                 : "Unique Map Monsters";
}

// PD2 0x10378c80: Na-Krul drops three random uniques, each ethereal where its base can be
inline constexpr int32_t NaKrul = 1211;  // NaKrulBoss
constexpr auto EtherealUniques(int32_t monsterClass) noexcept -> int32_t {
	return monsterClass == NaKrul ? 3 : 0;
}
// The rows PD2's random unique draws keep (its flags test is non-zero)
constexpr auto DropsAtRandom(bool enabled, uint32_t rarity, int32_t level) noexcept -> bool {
	return enabled && rarity > 0 && level >= 1 && level <= 99;
}

// PD2's level set 0x105dea8c (0x10199570: the dungeons 152, 153, 164, 165, 171, 172, 186, 187) and its Djinn's Domain
// test (197-199): each kill there drops once more. Not listed: 153 is cut, and no map item opens 152 (231 here), which
// is outside the native map block MapDeathDrops runs in.
inline constexpr int16_t ExtraDropLevels[] = {189, 190, 194, 195, 206, 207, 215, 216, 217};

// PD2's map-stat drops: a monster stat (port id) and the TC its v% chance drops from
struct StatDrop {
	int16_t stat;
	const char* tc;
};
inline constexpr StatDrop StatDrops[] = {
	{547, "MapStat DropJewelry"},   // map_mon_dropjewelry (494)
	{548, "MapStat DropWeapons"},   // map_mon_dropweapons (495)
	{549, "MapStat DropArmor"},     // map_mon_droparmor (496)
	{550, "MapStat DropCrafting"},  // map_mon_dropcrafting (497)
	{405, "Amazon Ear Drop"},       // zon_ear_drops (279)
	{406, "Assassin Ear Drop"},     // sin_ear_drops (280)
	{407, "Barb Ear Drop"},         // barb_ear_drops (281)
	{411, "Druid Ear Drop"},        // map_mon_dropclassitems (285), as PD2's list pairs them
	{408, "Necro Ear Drop"},        // necro_ear_drops (282)
	{409, "Paladin Ear Drop"},      // paladin_ear_drops (283)
	{410, "Sorc Ear Drop"},         // sorc_ear_drops (284)
	{555, "MapStat DropCharms"},    // map_mon_dropcharms (502)
	{559, "MapStat DropJewels"},    // map_mon_dropjewels (506)
};
inline constexpr int32_t SkirmishStat = 546;   // map_glob_skirmish_mode: fortify's mark on the monster
inline constexpr int32_t DropBonusStat = 399;  // map_glob_dropbonus

// The map stats only a death step reads. PD2 wraps the monster's death start (0x1037a3a0) and reads them before anything
// else runs. D2R's death start (0x444f50) first frees every stat list whose state does not stay on death (0x448a30), state
// `map` among them, then drops and only then calls the death listener. So native_stats.cpp keeps these on the monster
// itself. Making the state stay on death would fortify a monster a Necromancer revives.
constexpr auto ReadAtDeath(int32_t stat) noexcept -> bool {
	return stat == SkirmishStat || stat == DropBonusStat ||
	       std::ranges::any_of(StatDrops, [stat](const StatDrop& d) noexcept { return d.stat == stat; });
}

}  // namespace native_area

namespace d2r {
struct Game;
struct Unit;
}  // namespace d2r
struct DeathContext;

namespace native_area {

using PresetSpawnFn = void (*)(d2r::Game* game, void* room, const uint8_t* preset) noexcept;

// Defined in native_area.cpp.
// map_open.cpp's OnPresetSpawn, before the spawn: a native map's boss placeholder becomes its boss. True when the
// preset is done (dropped, or spawned here).
auto MapBossPreset(d2r::Game* game, void* room, uint8_t* preset, PresetSpawnFn spawn) noexcept -> bool;
// map_open.cpp's OnPresetSpawn, after the spawn: area slot 5 spawns a map boss preset once more
void ExtraBossPreset(d2r::Game* game, void* room, const uint8_t* preset, PresetSpawnFn spawn) noexcept;
// key_drops.cpp's death listener: the map-area extra drops and the drop stats
void MapDeathDrops(const DeathContext& death) noexcept;
// The independent Pure Demonic Essence and Horadrim Scarab rolls, after Outer Void progression.
void MapBossEssenceDrop(const DeathContext& death) noexcept;
// The dungeon, Djinn and Bitter Depths bosses' loot showers
void MapBossShower(const DeathContext& death) noexcept;
// A fortified monster's second experience award
void FortifiedXp(const DeathContext& death) noexcept;
// One of the eight unique maps at the monster, picked by its seed: the kill roll's hit and Horazon's 10%
void DropUniqueMap(d2r::Game* game, d2r::Unit* monster) noexcept;

}  // namespace native_area
