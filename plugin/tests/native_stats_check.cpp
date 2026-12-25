// Host self-check of core-events/maps/native_stats.h (#2361): the route table and the Cartographer-stat translation.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target native_stats_check
#include "maps/native_stats.h"
#include "maps/native_map_panel.h"

#include <cstdio>
#include <iterator>

using namespace native_stats;

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	const auto is = [](Out o, Route r, int32_t stat, int32_t layer, int32_t value) {
		return o.route == r && o.stat == stat && o.layer == layer && o.value == value;
	};

	// PD2's Divide, by port id
	check("monster life % to item_maxhp_percent", is(RouteOf(458, 0, 30), Route::Monster, 76, 0, 30));
	check("player resist to fireresist", is(RouteOf(481, 0, -20), Route::Player, 39, 0, -20));
	check("density to area slot 0", is(RouteOf(425, 0, 40), Route::Area, 0, 0, 40));
	check("area level to area slot 1", is(RouteOf(427, 0, 2), Route::Area, 1, 0, 2));
	check("phys-as-extra keeps its stat", is(RouteOf(486, 0, 15), Route::PhysAsExtra, 486, 0, 15));
	check("splash keeps its skill layer", is(RouteOf(480, 27521, 100), Route::Monster, 412, 27521, 100));
	check("ear drop routes to itself", is(RouteOf(405, 0, 5), Route::Monster, 405, 0, 5));
	check("map_force_event goes nowhere", RouteOf(553, 1, 1).route == Route::Elsewhere);
	check("corrupted goes nowhere", RouteOf(413, 0, 2).route == Route::Elsewhere);
	check("corruptor goes nowhere", RouteOf(414, 0, 1).route == Route::Elsewhere);
	check("legacy addxp to the player", is(RouteOf(85, 0, 5), Route::Player, 85, 0, 5));
	check("legacy mag% to the player", is(RouteOf(80, 0, 20), Route::Player, 80, 0, 20));
	check("legacy fire resist penalty to the player", is(RouteOf(39, 0, -10), Route::Player, 39, 0, -10));
	check("item_quantity goes nowhere", RouteOf(652, 0, 1).route == Route::Elsewhere);
	check("fixed layout goes nowhere", RouteOf(653, 0, 1).route == Route::Elsewhere);

	// Cartographer's stats on saved items
	check("564 map level as PD2's area level", is(RouteOf(564, 0, 1), Route::Area, 1, 0, 1));
	check("565 mon life as PD2's life %", is(RouteOf(565, 0, 25), Route::Monster, 76, 0, 25));
	check("567 fire res to fireresist", is(RouteOf(567, 0, 10), Route::Monster, 39, 0, 10));
	check("572 density as PD2's", is(RouteOf(572, 0, 30), Route::Area, 0, 0, 30));
	check("580 cold min as PD2's", is(RouteOf(580, 0, 5), Route::Monster, 54, 0, 5));
	check("615 fcr as PD2's", is(RouteOf(615, 0, 20), Route::Monster, 105, 0, 20));
	check("633 phys as cold as PD2's", is(RouteOf(633, 0, 10), Route::PhysAsExtra, 486, 0, 10));
	check("641 Stygian adds monstats 690", is(RouteOf(641, 0, 1), Route::Area, 3, 0, 690));
	check("650 splash level 1", is(RouteOf(650, 0, 1), Route::Monster, 412, 430 << 6 | 1, 100));
	check("651 splash level 2", is(RouteOf(651, 0, 1), Route::Monster, 412, 430 << 6 | 2, 100));
	check("624 uniques as PD2's rarity (area slot 2)", is(RouteOf(624, 0, 50), Route::Area, 2, 0, 50));
	check("625 extra groups goes nowhere", RouteOf(625, 0, 1).route == Route::Elsewhere);

	// #3623: Horazon's second map. PD2 would give each resist of 0 or less the entry before it
	{
		constexpr int32_t resists[] = {110, 0, -25, 75, -100, 1}, wanted[] = {0, 0, -25, 0, -100, 0};
		bool ok = std::size(ClearedResists) == std::size(resists);
		for (size_t i = 0; i < std::size(resists); ++i) {
			ok = ok && resists[i] + ResistOffset(resists[i]) == wanted[i];
		}
		check("positive resists go to 0, zero and negative ones stay", ok);
	}

	// The HUD groups old/new aliases and keeps the visible rewards on unidentified maps.
	using namespace native_map_panel;
	check("legacy and native Magic Find share one property", SameProperty({80, 0, 20}, {423, 0, 30}));
	check("different layered monster properties are distinct", !SameProperty({480, 1, 100}, {480, 2, 100}));
	check("unidentified reveals MF, XP and Item Quantity", ShowsRoll(DisplayRoute({423, 0, 30}), false) &&
	      ShowsRoll(DisplayRoute({426, 0, 5}), false) && ShowsRoll(DisplayRoute({652, 0, 10}), false));
	check("unidentified hides monster and player penalties", !ShowsRoll(DisplayRoute({458, 0, 30}), false) &&
	      !ShowsRoll(DisplayRoute({481, 0, -20}), false));
	check("corruption marker is not a property", !ShowsRoll(DisplayRoute({413, 0, 1}), true));

	std::string decorated = "\xEE\x81\xBE" "0Magic Find:" "\xFF" "c3";
	StripHudColors(decorated);
	check("map HUD uses widget color without embedded control bytes", decorated == "Magic Find:");

	// Table shape: each stat once, PD2 ids in their block, every translation lands on a routed stat
	bool once = true, inBlock = true, lands = true;
	for (const Routed& a : Routes) {
		inBlock = inBlock && a.stat >= Pd2First && a.stat <= Pd2Last;
		for (const Routed& b : Routes) {
			once = once && (&a == &b || a.stat != b.stat);
		}
	}
	for (const Translated& t : CartoStats) {
		inBlock = inBlock && t.from >= CartoFirst && t.from <= CartoLast;
		lands = lands && RouteOf(t.from, 0, 1).route != Route::Elsewhere;
		for (const Translated& u : CartoStats) {
			once = once && (&t == &u || t.from != u.from);
		}
	}
	check("each stat listed once", once);
	check("ids in their blocks", inBlock);
	check("every translation is applied somewhere", lands);
	check("86 of the 88 Cartographer stats translate", sizeof(CartoStats) / sizeof(CartoStats[0]) == 86);

	std::printf("%s\n", fail == 0 ? "native_stats_check: all passed" : "native_stats_check: FAILED");
	return fail == 0 ? 0 : 1;
}
