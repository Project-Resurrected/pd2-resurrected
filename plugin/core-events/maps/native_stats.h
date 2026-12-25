// Native PD2 maps, B2 (#2361): the stat route table (docs/research/pd2-native-maps/phase0-runtime.md, section 3, stat
// contract). No engine types, so the host check (plugin/tests/native_stats_check.cpp) runs it.
//
// Routes is old core-maps' table (map_stats.cpp at d50c5ecd^, #382) verbatim: PD2 routes each map stat by its
// itemstatcost `Divide` (1-999 monster as that stat, 1000s player as `Divide - 1000`, 2000s area slot `Divide - 2000`,
// 3000 phys-as-extra, 0 nowhere, the default 1024 monster as itself). D2R has no `Divide`, so the table holds PD2's
// values in the port's stat ids. CartoStats translates the Cartographer stats (564-651) existing saves carry into the
// PD2 stat each one replaced (the #1305/#1331 affix pairing, reversed: the same affix row's mods before and after #2374),
// or the D2R stat Cartographer gave it when PD2 has none.
#pragma once

#include <cstdint>

namespace native_stats {

enum class Route : uint8_t { Monster, Player, Area, Elsewhere, PhysAsExtra };

struct Routed {
	int16_t stat;  // the map stat (port id)
	Route route;
	int16_t target;  // the stat it becomes (port id) for Monster and Player; the area slot (`Divide - 2000`) for Area
};

// Every PD2 stat whose `Divide` is not the default 1024, by port id (merge/ids-itemstatcost.tsv). Area: `map_glob_*`,
// `treacherous` and `phasing`; Elsewhere: `map_force_event` (map_events.cpp's catalyst marker) and, added here, the
// item-only `corrupted` and `corruptor`.
inline constexpr Routed Routes[] = {
	// PD2 stat 211 routes to area slot 9. Outer Void rewards read the event and step (#3178).
	{371, Route::Area, 7},          {372, Route::Area, 8},          {387, Route::Area, 9},
	{388, Route::Area, 9},          {398, Route::Area, 11},         {399, Route::Area, 12},
	{400, Route::Area, 13},         {401, Route::Area, 15},         {402, Route::Area, 14},
	{403, Route::Monster, 119},     {404, Route::Area, 14},         {413, Route::Elsewhere, 0},
	{414, Route::Elsewhere, 0},     {423, Route::Player, 80},       {424, Route::Player, 79},
	{425, Route::Area, 0},          {426, Route::Player, 85},       {427, Route::Area, 1},
	{428, Route::Area, 2},          {429, Route::Monster, 48},      {430, Route::Monster, 49},
	{431, Route::Monster, 50},      {432, Route::Monster, 51},      {433, Route::Monster, 52},
	{434, Route::Monster, 53},      {435, Route::Monster, 54},      {436, Route::Monster, 55},
	{437, Route::Monster, 56},      {438, Route::Monster, 57},      {439, Route::Monster, 58},
	{440, Route::Monster, 59},      {441, Route::Monster, 329},     {442, Route::Monster, 330},
	{443, Route::Monster, 331},     {444, Route::Monster, 332},     {445, Route::Monster, 93},
	{446, Route::Monster, 105},     {447, Route::Monster, 119},     {448, Route::Monster, 16},
	{449, Route::Monster, 148},     {450, Route::Monster, 146},     {451, Route::Monster, 144},
	{452, Route::Monster, 142},     {453, Route::Monster, 34},      {454, Route::Monster, 67},
	{455, Route::Monster, 74},      {456, Route::Monster, 60},      {457, Route::Monster, 99},
	{458, Route::Monster, 76},      {459, Route::Monster, 156},     {460, Route::Monster, 135},
	{461, Route::Monster, 136},     {462, Route::Monster, 109},     {463, Route::Player, 16},
	{464, Route::Player, 99},       {465, Route::Player, 20},       {466, Route::Player, 74},
	{467, Route::Monster, 333},     {468, Route::Monster, 334},     {469, Route::Monster, 335},
	{470, Route::Monster, 336},     {471, Route::Player, 40},       {472, Route::Player, 42},
	{473, Route::Player, 44},       {474, Route::Player, 46},       {479, Route::Monster, 25},
	{480, Route::Monster, 412},     {481, Route::Player, 39},       {482, Route::Player, 41},
	{483, Route::Player, 43},       {484, Route::Player, 45},       {485, Route::PhysAsExtra, 0},
	{486, Route::PhysAsExtra, 0},   {487, Route::PhysAsExtra, 0},   {488, Route::PhysAsExtra, 0},
	{489, Route::PhysAsExtra, 0},   {490, Route::Area, 3},          {491, Route::Area, 3},
	{492, Route::Area, 3},          {493, Route::Area, 3},          {494, Route::Area, 3},
	{495, Route::Area, 3},          {502, Route::Monster, 141},     {503, Route::Monster, 153},
	{504, Route::Player, 93},       {505, Route::Player, 105},      {506, Route::Monster, 197},
	{507, Route::Player, 76},       {508, Route::Player, 77},       {509, Route::Player, 36},
	{510, Route::Player, 67},       {520, Route::Player, 89},       {523, Route::Area, 3},
	{524, Route::Area, 3},          {546, Route::Area, 4},          {551, Route::Area, 5},
	{552, Route::Area, 3},          {553, Route::Elsewhere, 0},     {556, Route::Area, 6},
	{558, Route::Area, 9},          {561, Route::Area, 10},
};
// The ear and drop stats (405-411, 547-550, 555, 559) and every other stat in 371-561 route to themselves, as the
// default does.
inline constexpr int32_t Pd2First = 371, Pd2Last = 561;

// A Cartographer stat on a saved item, as the stat that replaced it. Layer and value -1 keep the item's own; a fixed
// value is PD2's own encoding of that affix (a monstats row for the add-monster stats, a splash level's skill layer).
struct Translated {
	int16_t from, to;
	int32_t layer, value;
};
inline constexpr Translated CartoStats[] = {
	{564, 427, -1, -1},  // map_level (PD2 Adventurer's +area level) -> map_glob_arealevel
	{565, 458, -1, -1},  {566, 479, -1, -1},  // life %, damage %
	{567, 39, -1, -1},   {568, 43, -1, -1},   {569, 41, -1, -1},  {570, 45, -1, -1},  // resists: PD2 has no map stat
	{571, 454, -1, -1},  {572, 425, -1, -1},  // speed, density
	{573, 447, -1, -1},  {574, 119, -1, -1},  {575, 448, -1, -1},  // to-hit, to-hit %, armor %
	{576, 429, -1, -1},  {577, 430, -1, -1},  {578, 431, -1, -1},  {579, 432, -1, -1},  // fire, lightning damage
	{580, 435, -1, -1},  {581, 436, -1, -1},  {582, 437, -1, -1},  // cold damage and length
	{583, 433, -1, -1},  {584, 434, -1, -1},  // magic damage
	{585, 438, -1, -1},  {586, 439, -1, -1},  {587, 440, -1, -1},  // poison damage and length
	{588, 441, -1, -1},  {589, 442, -1, -1},  {590, 443, -1, -1},  {591, 444, -1, -1},  {592, 357, -1, -1},  // masteries
	{593, 467, -1, -1},  {594, 468, -1, -1},  {595, 469, -1, -1},  {596, 470, -1, -1},  // pierces
	{597, 143, -1, -1},  {598, 452, -1, -1},  {599, 145, -1, -1},  {600, 451, -1, -1},  // absorbs (flat: no map stat)
	{601, 149, -1, -1},  {602, 449, -1, -1},  {603, 147, -1, -1},  {604, 450, -1, -1},
	{605, 453, -1, -1},  {606, 35, -1, -1},   {607, 36, -1, -1},  {608, 37, -1, -1},  // dr, mdr, dr %, magic resist
	{609, 502, -1, -1},  {610, 461, -1, -1},  {611, 460, -1, -1},  {612, 78, -1, -1},  // deadly, crush, wounds, thorns
	{613, 68, -1, -1},   {614, 445, -1, -1},  {615, 446, -1, -1},  {616, 457, -1, -1},  {617, 102, -1, -1},  // rates
	{618, 455, -1, -1},  {619, 503, -1, -1},  {620, 118, -1, -1},  {621, 462, -1, -1},  {622, 459, -1, -1},
	{623, 427, -1, -1},  {624, 428, -1, -1},  {626, 551, -1, -1},  // area level, uniques (rarity), extra boss
	{628, 400, -1, -1},  {629, 398, -1, -1},  {630, 399, -1, -1},  // drop ethereal, socketed, bonus
	{631, 456, -1, -1},  // lifesteal
	{632, 487, -1, -1},  {633, 486, -1, -1},  {634, 485, -1, -1},  {635, 488, -1, -1},  {636, 489, -1, -1},  // phys as
	{637, 548, -1, -1},  {638, 549, -1, -1},  {639, 550, -1, -1},  {640, 547, -1, -1},  // drop TCs
	{641, 490, -1, 690},  {642, 491, -1, 902},  {643, 492, -1, 1187},  {644, 493, -1, 391},  {645, 494, -1, 698},
	{646, 495, -1, 1128}, {647, 523, -1, 935},  {648, 524, -1, 802},   {649, 552, -1, 1186},  // add-monster rows
	{650, 480, 430 << 6 | 1, 100},  {651, 480, 430 << 6 | 2, 100},  // splash: proc_SplashDamage level 1 or 2, 100%
};
// 625 (extra groups) and 627 (drop TC) name no group or TC on the item (Cartographer's plan did): they go nowhere.
inline constexpr int32_t CartoFirst = 564, CartoLast = 651;

struct Out {
	Route route;
	int32_t stat;  // the stat it becomes; the area slot for Area; the map stat itself for PhysAsExtra
	int32_t layer, value;
};

constexpr auto RouteOf(int32_t stat, int32_t layer, int32_t value) noexcept -> Out {
	bool translated = false;
	if (stat >= CartoFirst && stat <= CartoLast) {
		const Translated* t = nullptr;
		for (const Translated& c : CartoStats) {
			t = c.from == stat ? &c : t;
		}
		if (t == nullptr) {
			return {Route::Elsewhere, stat, layer, value};
		}
		stat = t->to;
		layer = t->layer >= 0 ? t->layer : layer;
		value = t->value >= 0 ? t->value : value;
		translated = true;
	}
	for (const Routed& r : Routes) {
		if (r.stat == stat) {
			return {r.route, r.route == Route::PhysAsExtra ? stat : r.target, layer, value};
		}
	}
	// a D2R stat only a translation names goes to the monsters, as Cartographer applied it
	if (translated || (stat >= Pd2First && stat <= Pd2Last)) {
		return {Route::Monster, stat, layer, value};
	}
	// a plain D2R affix stat on a legacy map (addxp, mag%, res-all...) goes to the player as itself, as Cartographer's
	// statplan did; item_quantity, the fixed-layout stat and anything else above the map blocks go nowhere
	return {stat < Pd2First ? Route::Player : Route::Elsewhere, stat, layer, value};
}

// PD2 0x1038ae69: a monster spawning in Horazon's second map loses its positive resists (fire, cold, lightning, poison,
// physical, magic). PD2 gives a resist of 0 or less the entry of the stat before it; that slip is not copied.
inline constexpr int32_t ClearedResists[] = {39, 43, 41, 45, 36, 37};
constexpr auto ResistOffset(int32_t resist) noexcept -> int32_t {
	return resist > 0 ? -resist : 0;
}

}  // namespace native_stats

namespace d2r {
struct Game;
struct Unit;
}  // namespace d2r

namespace native_stats {

// Defined in native_stats.cpp.
// native_open.cpp, once its red portal opened: routes the map item's stats into this game's lists (before the item goes)
void RouteMapStats(d2r::Game* game, d2r::Unit* item, int32_t level) noexcept;
// map_open.cpp's OnSpawnCore: a hostile monster spawning in a native map level gets the monster list
void MonsterSpawned(d2r::Game* game, d2r::Unit* monster) noexcept;
// horazon.cpp, before its portal opens: monsters that spawn in `level` lose their positive resists
void ClearResists(d2r::Game* game, int32_t level) noexcept;
// native_area.cpp (B3): the open map's area entries ('r'), in the map's stat order; returns how many it wrote
struct AreaValue {
	int32_t slot, value;
};
auto AreaEntries(d2r::Game* game, AreaValue* out, int max) noexcept -> int;

}  // namespace native_stats
