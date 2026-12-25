// Host self-check of core-events/maps/native_area.h (#2363): the boss swap, the multi-level table and PD2's scaling.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target native_area_check
#include "maps/native_area.h"

#include <cstdio>
#include <string_view>

using namespace native_area;

namespace native_map {
constexpr auto IsNativeMapLevel(int32_t level) noexcept -> bool {
	return level >= 171 && level <= 223;  // native_map.h's block (it has engine types)
}
}  // namespace native_map

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	check("the Cistern's placeholder is lernaeanhydra2", SwapOf(Swaps, 171, PlaceholderA) == 1043);
	check("River of Blood's second placeholder is griswoldmap", SwapOf(Swaps, 176, PlaceholderB) == 770);
	check("Fallen Gardens drops dcloneskmage_pois", SwapOf(Swaps, 204, 908) == Drop);
	check("a placeholder elsewhere stays", SwapOf(Swaps, 109, PlaceholderA) == 0);
	check("the Imperial Boss Map's monhydra1", SwapOf(ImperialSwaps, ImperialBossRoom, PlaceholderMon) == 1181);
	check("the Cistern's Hydra is an extra boss", IsExtraBoss(1043) && IsMapBoss(1043));
	check("lernaeanhydra1 is an extra boss only", IsExtraBoss(LernaeanHydra1) && !IsMapBoss(LernaeanHydra1));
	// #3609: the boss list was read one 16-byte row off, which missed twelve tiered maps' bosses
	size_t bosses = 0;
	bool divisor = true, fortified = true;
	for (int32_t id = 0; id < 2000; ++id) {
		if (!IsMapBoss(id)) {
			continue;
		}
		++bosses;
		divisor = divisor && PrimeEvilBlowDivisor(id, 100) == 30.0 && PrimeEvilBlowDivisor(id, 50) == 30.0;
		fortified = fortified && DropRollMultiplier(1, id) == 1 && DropRollMultiplier(0, id) == 1;
	}
	check("PD2's 46 map bosses", bosses == 46);
	check("Crushing Blow's divisor is 30 on every map boss", divisor);
	check("another prime evil's divisor grows with its missing life",
	      PrimeEvilBlowDivisor(243, 100) == 70.0 && PrimeEvilBlowDivisor(243, 50) == 570.0);
	check("a fortified map boss rolls once", fortified);
	check("a fortified monster that is no boss rolls twice",
	      DropRollMultiplier(1, 247) == 2 && DropRollMultiplier(1, LernaeanHydra1) == 2 && DropRollMultiplier(0, 247) == 1);
	// #3178: exercise the drop decision against every residue in each verified PD2 roll.
	struct EssenceCase { int32_t monsterClass; uint32_t odds; };
	constexpr EssenceCase cases[] = {{763, 11}, {1043, 25}, {900, 15}, {764, 20}};
	bool essenceOdds = true;
	for (const auto& test : cases) {
		for (uint32_t roll = 0; roll < test.odds; ++roll) {
			const bool hit = RollsEssence(201, test.monsterClass, [&](uint32_t odds) {
				essenceOdds = essenceOdds && odds == test.odds;
				return roll;
			});
			essenceOdds = essenceOdds && hit == (roll == 0);
		}
	}
	check("one Pure Demonic Essence hit in 11/25/15/20 by boss set", essenceOdds);
	unsigned ineligibleRolls = 0;
	const auto rollZero = [&](uint32_t) { ++ineligibleRolls; return 0u; };
	check("essence needs both a PD2 map area and an eligible boss class",
	      !RollsEssence(169, 763, rollZero) && !RollsEssence(232, 763, rollZero) &&
	          !RollsEssence(201, 247, rollZero) && !RollsEssence(201, 760, rollZero) &&
	          !RollsEssence(201, LernaeanHydra1, rollZero) && ineligibleRolls == 0);
	// #3622: the scarab's own roll, in the same areas
	constexpr EssenceCase scarabs[] = {{817, 15}, {1043, 15}, {772, 15}, {900, 15}, {764, 6}, {1017, 6}, {1120, 6}};
	bool scarabOdds = MaterialItemLevel == 130;
	for (const auto& test : scarabs) {
		for (uint32_t roll = 0; roll < test.odds; ++roll) {
			const bool hit = RollsScarab(190, test.monsterClass, [&](uint32_t odds) {
				scarabOdds = scarabOdds && odds == test.odds;
				return roll;
			});
			scarabOdds = scarabOdds && hit == (roll == 0);
		}
	}
	check("one Horadrim Scarab hit in 15/15/6 for sets B, C and D at item level 130", scarabOdds);
	bool noScarab = !RollsScarab(169, 764, rollZero) && !RollsScarab(190, 760, rollZero) && !RollsScarab(190, 247, rollZero);
	for (const int32_t id : MaterialBossesA) {
		noScarab = noScarab && !RollsScarab(201, id, rollZero);
	}
	check("no scarab roll for set A, a mid boss, another monster or outside the maps", noScarab && ineligibleRolls == 0);

	const auto showers = [](int32_t level, int32_t id, std::string_view tc, int32_t count) {
		const Shower s = ShowerOf(level, id);
		return s.tc != nullptr && s.tc == tc && s.count == count;
	};
	check("a dungeon's final boss showers 60 items", showers(190, 764, "T4FinalMapBoss", 60) &&
	      showers(195, 1017, "T4FinalMapBoss", 60) && showers(207, 1120, "T4FinalMapBoss", 60));
	check("a dungeon's mid boss showers 30 items", showers(189, 760, "T4MidMapBoss", 30) &&
	      showers(194, 1121, "T4MidMapBoss", 30) && showers(206, 1122, "T4MidMapBoss", 30));
	check("the Djinns and the Bitter Depths boss shower 60 items of their own TC", showers(215, 1212, "Map Boss T2", 60) &&
	      showers(216, 1213, "Map Boss T2", 60) && showers(220, 1258, "Map Boss T3", 60));
	int showering = 0, ethereal = 0;
	for (int32_t id = 0; id < 2000; ++id) {
		showering += ShowerOf(201, id).tc != nullptr ? 1 : 0;
		ethereal += EtherealUniques(id);
	}
	check("no other monster showers", showering == 9 && ShowerOf(109, 764).tc == nullptr && ShowerOf(109, 760).tc == nullptr);
	check("Na-Krul alone drops three ethereal uniques", EtherealUniques(1211) == 3 && ethereal == 3);
	check("a random unique is enabled, has a rarity and is level 1-99",
	      DropsAtRandom(true, 1, 1) && DropsAtRandom(true, 1, 99) && !DropsAtRandom(false, 1, 50) &&
	          !DropsAtRandom(true, 0, 50) && !DropsAtRandom(true, 1, 0) && !DropsAtRandom(true, 1, 100));
	check("PD2's map death areas include shipped Uber areas and bonus maps",
	      IsMaterialDropLevel(170) && IsMaterialDropLevel(224) && IsMaterialDropLevel(228) &&
	          IsMaterialDropLevel(229) && IsMaterialDropLevel(230) && IsMaterialDropLevel(231));
	// #3623: PD2 0x10379990 and 0x10379e3c
	check("a fortified kill gives its experience twice", AwardsTwice(201, 50, 247, false) && AwardsTwice(201, 50, LernaeanHydra1, false));
	bool once = !AwardsTwice(201, 0, 247, false) && !AwardsTwice(201, 50, 247, true) && !AwardsTwice(169, 50, 247, false);
	bool uniqueTc = std::string_view(UniqueMapTc(201, 247)) == "Unique Map Monsters" &&
	                UniqueMapTc(169, 763) == nullptr && UniqueMapTc(232, 763) == nullptr;
	size_t setBosses = 0;
	for (int32_t id = 0; id < 2000; ++id) {
		once = once && !(IsMapBoss(id) && AwardsTwice(201, 50, id, false));
		const bool set = In(MaterialBossesA, id) || In(MaterialBossesB, id) || In(MaterialBossesC, id) || In(MaterialBossesD, id);
		setBosses += set ? 1 : 0;
		uniqueTc = uniqueTc && std::string_view(UniqueMapTc(201, id)) == (set ? "Unique Map MapBoss" : "Unique Map Monsters");
	}
	check("a plain kill, a map boss, a no-experience monster and a kill outside the maps give it once", once);
	check("only set A-D bosses roll the boss odds for a unique map", uniqueTc && setBosses == 31);
	check("Zhar's Sanctum has three more levels", OtherLevels(197) != nullptr && OtherLevels(197)[2] == 200);
	check("a one-level map has none", OtherLevels(171) == nullptr);
	check("density +50%", Scaled(1000, Plus(50)) == 1500);
	check("unique packs +100% truncate", Scaled(5, Plus(100)) == 10 && Scaled(5, Plus(30)) == 6);
	check("fortify 50% of the density", Scaled(1000, 50 / 100.0f) == 500);

	// #2414: the map opens 171, then Horazon's portal goes to 171 again in the same game; a new game starts unmarked
	{
		int32_t marks[256] = {};
		uint32_t den = 1000;
		for (int open = 0; open < 2; ++open) {
			if (FirstArea(marks[AreaDoneKey(171) & 0xff])) {
				den = Scaled(den, Plus(50));
			}
		}
		check("a level takes the area stats once per game", den == 1500);
		int32_t fresh = 0;
		check("a new game's level takes them again", FirstArea(fresh));
	}
	bool keysOwn = true;
	for (int32_t l = 171; l <= 223; ++l) {
		const uint32_t k = AreaDoneKey(l);
		keysOwn = keysOwn && k >> 8 == 0x4e4d41u && (k & 0xff) == static_cast<uint32_t>(l);
	}
	check("every native level has its own 'NMA' key", keysOwn);

	bool inBlock = true;
	for (const Swap& s : Swaps) {
		inBlock = inBlock && native_map::IsNativeMapLevel(s.level);
	}
	for (const MultiLevel& m : MultiLevels) {
		inBlock = inBlock && native_map::IsNativeMapLevel(m.entry);
		for (const int16_t l : m.more) {
			inBlock = inBlock && (l == 0 || native_map::IsNativeMapLevel(l));
		}
	}
	for (const int16_t l : ExtraDropLevels) {
		inBlock = inBlock && native_map::IsNativeMapLevel(l);
	}
	check("every level is in the native block", inBlock);

	std::printf("%s\n", fail == 0 ? "native_area_check: all passed" : "native_area_check: FAILED");
	return fail == 0 ? 0 : 1;
}
