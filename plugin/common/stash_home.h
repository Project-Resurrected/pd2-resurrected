// Stash affinity (#1553): which reserved shared stash page and cell an item belongs on, with no engine types so it
// builds on the host. The routing (core-ui/stash_affinity.cpp) and the stash tabs (core-ui/stash_tabs.cpp) read these.
//
// Page plan: D2R's 5 shared tabs (0-4), then 10 general Loader extra tabs (5-14), then the reserved pages at fixed
// indices, so add_shared_tabs must be at least 19: a Classic/LoD character has 3 stock shared pages, not 5, and 3 + 19
// reaches page 21 (RotW's 5 + 19 leaves 2 spare general pages after it). The indices are the same in every game mode (#1854).
// A slider set higher adds general tabs after them.
// Page 15 is the Maps tab, laid out round the Horadric Cube the stash shows at the RotW tabs' spot (grid columns 3-6,
// rows 6-9): row 0 under the tier buttons and row 1 under the base buttons stay empty, the selected base's maps sit
// above the cube (MapView), the map currency in fixed cells in two columns each side of it (CurrencyCell). Pages 16-18 store
// tiers 1-3's maps and pages 20-21 tiers 4-5's (#2383: after Bossing, so a save's Bossing items stay put), a row per base;
// the Maps tab swaps the selected base's maps in and out. Page 19 is the Bossing tab.
// Precedence: Maps, then Map Materials, then Bossing; an item the RotW Materials tab takes (AdvancedStashStackable:
// Pandemonium keys, organs, essences, Jewel Fragments) stays there, so no Bossing code is one of those.
#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>

namespace pd2::affinity {

enum class Category : uint8_t { None, Maps, Bossing, MapMaterials };

inline constexpr uint32_t VanillaSharedPages = 5;
inline constexpr uint32_t GeneralExtraPages = 10;
inline constexpr uint32_t FirstReservedPage = VanillaSharedPages + GeneralExtraPages;
inline constexpr uint32_t MapsPage = FirstReservedPage;              // the Maps tab: shown maps and the map currency
inline constexpr uint32_t FirstStoragePage = FirstReservedPage + 1;  // tier 1's stored maps; tiers 2-3 follow
inline constexpr uint32_t BossingPage = FirstReservedPage + 4;
inline constexpr int32_t Tiers = 5;  // PD2 s14's map tiers (misc.txt type t1m-t5m, #2383)
// A tier's (0 to Tiers - 1) storage page: tiers 1-3 before Bossing, 4-5 after it
constexpr auto StoragePage(int32_t tier) noexcept -> uint32_t {
	return tier < 3 ? FirstStoragePage + static_cast<uint32_t>(tier) : BossingPage + static_cast<uint32_t>(tier) - 2;
}
inline constexpr uint32_t LastReservedPage = StoragePage(Tiers - 1);
inline constexpr uint32_t MinStockSharedPages = 3;  // Classic and LoD (unitDataFlag 1, 2); RotW has VanillaSharedPages
inline constexpr uint32_t RequiredExtraTabs = LastReservedPage + 1 - MinStockSharedPages;  // 19
static_assert(MinStockSharedPages + RequiredExtraTabs > LastReservedPage && VanillaSharedPages + RequiredExtraTabs > LastReservedPage);
inline constexpr int32_t PageWidth = 10;  // inventory.txt Big Bank Page: 10 x 10

// A page the stock Shared tab never shows: Maps, Bossing or stored maps
constexpr auto ReservedPage(uint32_t page) noexcept -> bool { return page >= FirstReservedPage && page <= LastReservedPage; }
// Where a step of the pad's LB/RB or of D2R's Previous/Next Stash Page key lands: round both ends of the `count` pages
constexpr auto CycledPage(uint32_t page, uint32_t count, bool right) noexcept -> uint32_t {
	return right ? (page + 1 < count ? page + 1 : 0) : (page > 0 ? page : count) - 1;
}
static_assert(ReservedPage(CycledPage(0, 22, false)) && !ReservedPage(CycledPage(0, 24, false)));  // Classic/LoD's 22 pages, RotW's 24
static_assert(CycledPage(23, 24, true) == 0 && CycledPage(5, 24, true) == 6 && CycledPage(5, 24, false) == 4);

// The maps by PD2 tier (misc.txt type t1m-t5m, #2383; tools/tests/test_stash_affinity.py checks them against the table).
// A base's row on its tier's page is its place in the list. m34, m39 and m40 sit on a PD2-only level type (#2370) and
// cannot open yet; they stash by their tier like the rest.
inline constexpr const char* Tier1[] = {"m01", "m03", "m04", "m06", "m13", "m16", "m20", "m23", "m24", "m26"};
inline constexpr const char* Tier2[] = {"m02", "m05", "m08", "m10", "m15", "m17", "m21", "m25", "m28", "m29"};
inline constexpr const char* Tier3[] = {"m07", "m09", "m11", "m12", "m14", "m18", "m19", "m22", "m27"};
inline constexpr const char* Tier4[] = {"m30", "m31", "m32"};
inline constexpr const char* Tier5[] = {"m33", "m34", "m35", "m36", "m37", "m38", "m39", "m40"};
// A new tier adds: its list here and in BaseOf and BaseCode; Tiers; a storage page (StoragePage, which moves
// LastReservedPage, RequiredExtraTabs and the "19" in stash_tabs.cpp's notices up one); its @StashMapTier<n> string; and in
// both stash layouts its tier button and base buttons (pd2rTier<n>, pd2rBase<n>_<i>, each with its glow, and the pad's
// navigation links). tools/tests/test_stash_glow.py and test_stash_affinity.py
// check the lists, buttons and glows against Tiers.

// PD2's map crafting and modification items: orbs, ready orbs, Fortify, Dungeon Scarab, Force Mapevent Shard and the
// invader ears the map + ear recipes take. Each plain orb is followed by its ready orb, so the two share a row (#1776)
inline constexpr const char* MapMaterials[] = {"imma", "irma", "imrn", "irrn", "imra", "irra", "rera", "rrra",
                                               "upma", "urma", "scou", "upmp", "fort", "scrb", "iwss", "ivea",
                                               "ivez", "iveb", "ived", "iven", "ivep", "ives"};

// PD2's uber encounter items (misc.txt type ubr) the RotW Materials tab does not take, and the Torch Fragment. PD2's
// Uber Ancients map and keys (uba, ubaa-ubac) have no cell since #1776: they go anywhere, like any other item
inline constexpr const char* Bossing[] = {"ubtm", "dcma", "dcbl", "dcho", "dcso", "rtma", "rtmo", "rtmv", "rtmf",
                                          "luca", "lucb", "lucc", "lucd", "cm2f"};

// D2R's item code: the code's characters little-endian, a 3-character code padded with a space
constexpr auto Code(const char* s) noexcept -> uint32_t {
	uint32_t code = 0;
	for (int i = 0; i < 4; ++i) {
		const char c = s[i] == 0 ? ' ' : s[i];
		code |= static_cast<uint32_t>(static_cast<uint8_t>(c)) << (8 * i);
		if (s[i] == 0) {
			for (int j = i + 1; j < 4; ++j) {
				code |= static_cast<uint32_t>(' ') << (8 * j);
			}
			break;
		}
	}
	return code;
}

struct Home {
	Category category = Category::None;
	uint32_t page = 0;
	int32_t row = -1;     // a map's row on its tier's storage page, a currency's cell row; -1: any free cell
	int32_t column = -1;  // a currency's cell column; -1 for the rest
};

struct Cell {
	int32_t x = -1;
	int32_t y = -1;
};

// The Maps tab's cells for the selected base's maps: rows 2-3; row 4 between the currency columns is stone
inline constexpr int32_t MapViewCells = 20;
constexpr auto MapView(int32_t i) noexcept -> Cell {
	if (i < 0 || i >= MapViewCells) {
		return {};
	}
	return {i % PageWidth, 2 + i / PageWidth};
}
constexpr auto InMapView(int32_t x, int32_t y) noexcept -> bool {
	return (y == 2 || y == 3) && x >= 0 && x < PageWidth;
}

// A map currency's cell, by its place in MapMaterials: two columns each side of the cube, rows 4-9, 12 left (columns
// 0-1) and the rest right (8-9), so stone shows between them and the cube; a cell per currency, none spare (#1699)
inline constexpr int32_t CurrencyCells = static_cast<int32_t>(std::size(MapMaterials));
constexpr auto CurrencyCell(int32_t i) noexcept -> Cell {
	if (i < 0 || i >= CurrencyCells) {
		return {};
	}
	const int32_t j = i % 12;
	return {(i < 12 ? 0 : 8) + j % 2, 4 + j / 2};
}

// The Bossing tab, laid out like the RotW Materials tab round the cube: a block per boss (its map, then its parts) in
// rows 0 and 2 (row 2 right only, #1776) with stone between the blocks, the Tristram map and torch fragments over the
// cube, by place in Bossing
inline constexpr Cell BossingCell[] = {{4, 4}, {0, 0}, {1, 0}, {2, 0}, {3, 0}, {6, 0}, {7, 0},
                                       {8, 0}, {9, 0}, {6, 2}, {7, 2}, {8, 2}, {9, 2}, {5, 4}};
// The boss maps do not stack: a second one, or a part past a full stack, goes back to the inventory (the tab has no
// spare cells, #1699)
inline constexpr const char* BossingMaps[] = {"ubtm", "dcma", "rtma", "luca"};

// The tier (0 to Tiers - 1) and the place in its list of a map code; {-1, -1} for the rest
struct Base {
	int32_t tier = -1;
	int32_t index = -1;
};

template <size_t N>
constexpr auto IndexIn(const char* const (&list)[N], uint32_t code) noexcept -> int32_t {
	for (size_t i = 0; i < N; ++i) {
		if (Code(list[i]) == code) {
			return static_cast<int32_t>(i);
		}
	}
	return -1;
}

// A code with a 0 in place of the space pad reads the same
constexpr auto Normal(uint32_t code) noexcept -> uint32_t {
	for (int i = 0; i < 4; ++i) {
		if (((code >> (8 * i)) & 0xff) == 0) {
			code |= static_cast<uint32_t>(' ') << (8 * i);
		}
	}
	return code;
}

constexpr auto BaseOf(uint32_t raw) noexcept -> Base {
	const uint32_t code = Normal(raw);
	if (const int32_t r = IndexIn(Tier1, code); r >= 0) {
		return {0, r};
	}
	if (const int32_t r = IndexIn(Tier2, code); r >= 0) {
		return {1, r};
	}
	if (const int32_t r = IndexIn(Tier3, code); r >= 0) {
		return {2, r};
	}
	if (const int32_t r = IndexIn(Tier4, code); r >= 0) {
		return {3, r};
	}
	if (const int32_t r = IndexIn(Tier5, code); r >= 0) {
		return {4, r};
	}
	return {};
}

// The map code of a tier's base button (0 past the tier's list)
constexpr auto BaseCode(int32_t tier, int32_t index) noexcept -> uint32_t {
	const auto in = [index](const auto& list) noexcept -> uint32_t {
		return index >= 0 && static_cast<size_t>(index) < std::size(list) ? Code(list[index]) : 0;
	};
	return tier == 0 ? in(Tier1) : tier == 1 ? in(Tier2) : tier == 2 ? in(Tier3) : tier == 3 ? in(Tier4) : tier == 4 ? in(Tier5) : 0;
}

// Whether two of an item merge into one stack: all but the boss maps (map currency and boss parts stack to 50)
constexpr auto Stacks(uint32_t code) noexcept -> bool {
	return IndexIn(BossingMaps, Normal(code)) < 0;
}

constexpr auto HomeOf(uint32_t raw) noexcept -> Home {
	const uint32_t code = Normal(raw);
	if (const Base b = BaseOf(code); b.tier >= 0) {
		return {Category::Maps, StoragePage(b.tier), b.index};
	}
	if (const int32_t i = IndexIn(MapMaterials, code); i >= 0) {
		const Cell c = CurrencyCell(i);
		return {Category::MapMaterials, MapsPage, c.y, c.x};
	}
	if (const int32_t i = IndexIn(Bossing, code); i >= 0) {
		return {Category::Bossing, BossingPage, BossingCell[i].y, BossingCell[i].x};
	}
	return {};
}

// Whether an item already sits where it belongs: on its page, in a map's row, on a currency's cell; a map of the
// shown base (shown: its code, 0 for none) also belongs in the Maps tab's map cells
constexpr auto AtHome(const Home& home, uint32_t code, uint32_t shown, bool sharedStash, uint32_t page, int32_t x,
                      int32_t y) noexcept -> bool {
	if (home.category == Category::None || !sharedStash) {
		return false;
	}
	if (home.category == Category::Maps && shown != 0 && Normal(code) == Normal(shown) && page == MapsPage &&
	    InMapView(x, y)) {
		return true;
	}
	return page == home.page && (home.row < 0 || y == home.row) && (home.column < 0 || x == home.column);
}

// A stack on a reserved page holds up to StashMax; one taken out gives WithdrawMax (misc.txt maxstack of every routed
// stackable, tools/tests/test_stash_affinity.py) and the rest stays home (#1763). D2R's GetMaxStack (93847 0x3719e0)
// clamps to 511, the 9-bit saved quantity, so StashMax must stay below it.
inline constexpr int32_t StashMax = 255;  // the owner's cap
inline constexpr int32_t WithdrawMax = 50;
static_assert(StashMax <= 511 && WithdrawMax < StashMax && StashMax == 255);

// The stack cap of a routed item on its page: maps keep misc.txt's 50, since splitStack remakes a map's stats on the
// piece it takes out (stack_split.cpp); map currency and boss parts hold StashMax
constexpr auto StackCap(uint32_t code) noexcept -> int32_t {
	return BaseOf(code).tier >= 0 ? WithdrawMax : StashMax;
}
static_assert(StackCap(Code("m01")) == 50 && StackCap(Code("imma")) == 255 && StackCap(Code("dcbl")) == 255);

// #2955: the UI can see 0 or 1 for a whole stack of currency or boss parts (#1628).
// Only the game thread can check stat 70. Never infer a stack from a map or a rolled item.
constexpr auto PadCubeCandidate(uint32_t code, int32_t quantity, bool shared, bool normal) noexcept -> bool {
	if (quantity >= 2) return true;
	const auto category = HomeOf(code).category;
	return shared && normal && Stacks(code) && (category == Category::MapMaterials || category == Category::Bossing);
}

constexpr auto CubeCount(int32_t sdk, int32_t native, bool requireStack) noexcept -> int32_t {
	const int32_t had = native > sdk ? native : sdk;
	return requireStack && had < 2 ? 0 : had;
}

// Hold the Maps base step until release so a chord can cancel it before the displayed items change.
struct BasePress {
	int pending = 0;
	constexpr void Begin(int direction) noexcept { pending = pending == -direction ? 0 : direction; }
	constexpr auto End(int direction) noexcept -> int {
		if (pending != direction) return 0;
		pending = 0;
		return direction;
	}
};

// #2899: units of a stack of `quantity` the Cube binds send to the Cube. Stacks outside the stash cap at their max stack
// (`maxStack`, misc.txt's 50 for every stash-tab stackable), so a stash tab's 255 gives maxStack and the rest stays home.
// maxStack 0 (unreadable) is taken as WithdrawMax. Never 0 for a stack of 1 or more.
constexpr auto CubeTake(int32_t quantity, int32_t maxStack) noexcept -> int32_t {
	const int32_t cap = maxStack > 0 ? maxStack : WithdrawMax;
	return quantity > cap ? cap : quantity;
}
static_assert(CubeTake(255, 50) == 50 && CubeTake(51, 50) == 50 && CubeTake(50, 50) == 50 && CubeTake(1, 50) == 1 &&
              CubeTake(250, 0) == 50 && CubeTake(350, 500) == 350);

// The count of a stack after another of the same item merges into it; 0 when a count is unknown (below 1) or the sum
// passes max, and the incoming item goes back whole (#1744)
constexpr auto MergedCount(int32_t have, int32_t add, int32_t max) noexcept -> int32_t {
	return have < 1 || add < 1 || have + add > max ? 0 : have + add;
}

// A hand drop's top-up (#1758): the stack's count after it takes what fits up to max, and what stays on the cursor.
// {0, 0} when a count is unknown (below 1) or the stack is already full: nothing changes then
struct TopUp {
	int32_t stack = 0;
	int32_t rest = 0;
};
constexpr auto ToppedUp(int32_t have, int32_t add, int32_t max) noexcept -> TopUp {
	if (have < 1 || add < 1 || have >= max) {
		return {};
	}
	const int32_t stack = have + add > max ? max : have + add;
	return {stack, have + add - stack};
}

// The first free column of a map's row, from a bit per occupied column; -1 when the row is full
constexpr auto FreeColumn(uint32_t occupied) noexcept -> int32_t {
	for (int32_t x = 0; x < PageWidth; ++x) {
		if ((occupied & (1U << x)) == 0) {
			return x;
		}
	}
	return -1;
}

static_assert(RequiredExtraTabs == 19);  // 3 stock pages (Classic/LoD) + 19 = page 21, tier 5's maps (#1854, #2383)
static_assert(StoragePage(0) == 16 && StoragePage(2) == 18 && StoragePage(3) == 20 && StoragePage(4) == 21 && BossingPage == 19);
static_assert(std::size(MapMaterials) <= CurrencyCells);  // one cell each beside the cube
static_assert(Code("m01") == ('m' | ('0' << 8) | ('1' << 16) | (' ' << 24)));
static_assert(HomeOf(Code("m01")).page == 16 && HomeOf(Code("m01")).row == 0);
static_assert(HomeOf(Code("m24")).page == 16 && HomeOf(Code("m24")).row == 8);
static_assert(HomeOf(Code("m02")).page == 17 && HomeOf(Code("m21")).row == 6);
static_assert(HomeOf(Code("m03")).page == 16 && HomeOf(Code("m05")).page == 17 && HomeOf(Code("m12")).page == 18);  // #2382's re-tiers
static_assert(HomeOf(Code("m13")).page == 16 && HomeOf(Code("m16")).page == 16 && HomeOf(Code("m17")).page == 17);
static_assert(HomeOf(Code("m25")).page == 17 && HomeOf(Code("m25")).row == 7);
static_assert(HomeOf(Code("m26")).page == 16 && HomeOf(Code("m26")).row == 9 && HomeOf(Code("m27")).page == 18);
static_assert(HomeOf(Code("m30")).page == 20 && HomeOf(Code("m32")).row == 2 && HomeOf(Code("m33")).page == 21);
static_assert(HomeOf(Code("m40")).page == 21 && HomeOf(Code("m40")).row == 7 && HomeOf(Code("m41")).category == Category::None);
static_assert(HomeOf('m' | ('0' << 8) | ('7' << 16)).page == 18);  // zero-padded code
static_assert(BaseCode(Tiers - 1, 0) != 0 && BaseCode(Tiers, 0) == 0);
static_assert(BaseCode(2, 8) == Code("m27") && BaseCode(2, 9) == 0 && BaseCode(0, 9) == Code("m26") && BaseCode(3, 3) == 0);
static_assert([] {  // every m01-m40 has one home, on its tier's page, and the tiers' pages are reserved and not Maps or Bossing
	for (int32_t n = 1; n <= 40; ++n) {
		const char code[4] = {'m', static_cast<char>('0' + n / 10), static_cast<char>('0' + n % 10), 0};
		const Base b = BaseOf(Code(code));
		if (b.tier < 0 || BaseCode(b.tier, b.index) != Code(code) || HomeOf(Code(code)).page != StoragePage(b.tier)) {
			return false;
		}
	}
	for (int32_t t = 0; t < Tiers; ++t) {
		if (StoragePage(t) <= MapsPage || StoragePage(t) == BossingPage || StoragePage(t) > LastReservedPage) {
			return false;
		}
	}
	return true;
}());
static_assert(HomeOf(Code("imma")).page == 15 && HomeOf(Code("imma")).column == 0 && HomeOf(Code("imma")).row == 4);
static_assert(HomeOf(Code("ivea")).category == Category::MapMaterials);  // ear: Map Materials before Bossing
static_assert(HomeOf(Code("ivea")).column == 9 && HomeOf(Code("ivea")).row == 5);  // index 15: the right block
constexpr auto Paired(const char* plain, const char* ready) noexcept -> bool {  // a ready orb right of its plain orb (#1776)
	const Home a = HomeOf(Code(plain)), b = HomeOf(Code(ready));
	return a.row == b.row && a.column == 0 && b.column == 1;
}
static_assert(Paired("imma", "irma") && Paired("imrn", "irrn") && Paired("imra", "irra") && Paired("rera", "rrra") &&
              Paired("upma", "urma"));
static_assert(HomeOf(Code("iwss")).column == 8 && HomeOf(Code("iwss")).row == 5);  // with Fortify and the Scarab
static_assert(HomeOf(Code("uba")).category == Category::None && HomeOf(Code("ubac")).category == Category::None);
static_assert(HomeOf(Code("dcma")).category == Category::Bossing && HomeOf(Code("dcma")).page == 19);
static_assert(HomeOf(Code("pk1")).category == Category::None);  // the RotW Materials tab keeps the keys
static_assert(HomeOf(Code("r01")).category == Category::None);
static_assert(CurrencyCell(11).x == 1 && CurrencyCell(11).y == 9 && CurrencyCell(12).x == 8 && CurrencyCell(12).y == 4);
static_assert(CurrencyCell(21).x == 9 && CurrencyCell(21).y == 8 && CurrencyCell(22).x == -1);  // (8, 9), (9, 9) dropped
static_assert(MapView(0).y == 2 && MapView(19).x == 9 && MapView(19).y == 3 && MapView(20).x == -1);
static_assert(InMapView(5, 3) && !InMapView(5, 4) && !InMapView(1, 4) && !InMapView(4, 5));
static_assert([] {  // no map cell is a currency cell
	for (int32_t i = 0; i < CurrencyCells; ++i) {
		if (InMapView(CurrencyCell(i).x, CurrencyCell(i).y)) {
			return false;
		}
	}
	return true;
}());
static_assert(AtHome(HomeOf(Code("m04")), Code("m04"), 0, true, 16, 3, 2));
static_assert(!AtHome(HomeOf(Code("m04")), Code("m04"), 0, true, 16, 3, 1));
static_assert(AtHome(HomeOf(Code("m33")), Code("m33"), 0, true, 21, 4, 0) && !AtHome(HomeOf(Code("m33")), Code("m33"), 0, true, 19, 4, 0));
static_assert(AtHome(HomeOf(Code("m04")), Code("m04"), Code("m04"), true, 15, 3, 2));
static_assert(!AtHome(HomeOf(Code("m04")), Code("m04"), Code("m05"), true, 15, 3, 2));
static_assert(AtHome(HomeOf(Code("imma")), Code("imma"), 0, true, 15, 0, 4));
static_assert(!AtHome(HomeOf(Code("imma")), Code("imma"), 0, true, 15, 1, 4));
static_assert(AtHome(HomeOf(Code("dcma")), Code("dcma"), 0, true, 19, 0, 0));
static_assert(!AtHome(HomeOf(Code("dcma")), Code("dcma"), 0, true, 19, 4, 4));
static_assert(!AtHome(HomeOf(Code("dcma")), Code("dcma"), 0, true, 19, 9, 9));  // no spare cell (#1699)
static_assert(HomeOf(Code("cm2f")).column == 5 && HomeOf(Code("cm2f")).row == 4 && HomeOf(Code("lucd")).column == 9);
static_assert(std::size(BossingCell) == std::size(Bossing));
static_assert(!Stacks(Code("dcma")) && Stacks(Code("dcbl")) && Stacks(Code("imma")));
static_assert([] {  // no two bossing items share a cell
	for (size_t i = 0; i < std::size(BossingCell); ++i) {
		for (size_t j = i + 1; j < std::size(BossingCell); ++j) {
			if (BossingCell[i].x == BossingCell[j].x && BossingCell[i].y == BossingCell[j].y) {
				return false;
			}
		}
	}
	return true;
}());
static_assert([] {  // #1785: no cell under the cube (columns 3-6, rows 6-9); no currency cell in rows 0-1
	const auto underCube = [](Cell c) { return c.x >= 3 && c.x <= 6 && c.y >= 6 && c.y <= 9; };
	for (int32_t i = 0; i < CurrencyCells; ++i) {
		if (underCube(CurrencyCell(i)) || CurrencyCell(i).y <= 1) {
			return false;
		}
	}
	for (const Cell c : BossingCell) {
		if (underCube(c)) {
			return false;
		}
	}
	return true;
}());
static_assert([] {  // #1785: no duplicate code in MapMaterials or Bossing, none shared (IndexIn takes the first match)
	for (size_t i = 0; i < std::size(MapMaterials); ++i) {
		if (IndexIn(MapMaterials, Code(MapMaterials[i])) != static_cast<int32_t>(i) || IndexIn(Bossing, Code(MapMaterials[i])) >= 0) {
			return false;
		}
	}
	for (size_t i = 0; i < std::size(Bossing); ++i) {
		if (IndexIn(Bossing, Code(Bossing[i])) != static_cast<int32_t>(i)) {
			return false;
		}
	}
	return true;
}());
static_assert(!AtHome(HomeOf(Code("dcma")), Code("dcma"), 0, false, 19, 4, 4));
static_assert(!AtHome(HomeOf(Code("dcma")), Code("dcma"), 0, true, 15, 4, 4));  // a boss item on the Maps page (#1726)
static_assert(!AtHome(HomeOf(Code("imma")), Code("imma"), 0, true, 19, 0, 4));  // a currency on the Bossing page
static_assert(!AtHome(HomeOf(Code("imma")), Code("imma"), 0, true, 15, 0, 5));   // a currency in another's cell
static_assert(!AtHome(HomeOf(Code("dcbl")), Code("dcbl"), 0, true, 19, 0, 0));   // a boss part in the boss map's cell
static_assert(!AtHome(HomeOf(Code("m04")), Code("m04"), Code("m04"), true, 19, 3, 2));  // a map on the Bossing page
static_assert(!AtHome(HomeOf(Code("m04")), Code("m04"), Code("m04"), true, 15, 3, 4));  // a map outside the map cells
static_assert(MergedCount(1, 1, 50) == 2 && MergedCount(49, 1, 50) == 50 && MergedCount(50, 1, 50) == 0);
static_assert(MergedCount(45, 6, 50) == 0 && MergedCount(0, 1, 50) == 0 && MergedCount(3, 0, 50) == 0);
static_assert(ToppedUp(45, 6, 50).stack == 50 && ToppedUp(45, 6, 50).rest == 1 && ToppedUp(49, 1, 50).rest == 0);
static_assert(ToppedUp(50, 1, 50).stack == 0 && ToppedUp(0, 1, 50).stack == 0 && ToppedUp(3, 0, 50).stack == 0);
static_assert(ToppedUp(1, 50, 50).stack + ToppedUp(1, 50, 50).rest == 51);  // nothing made or lost
static_assert(MergedCount(50, 1, StashMax) == 51 && MergedCount(205, 50, StashMax) == 255 && MergedCount(206, 50, StashMax) == 0);
static_assert(ToppedUp(230, 50, StashMax).stack == 255 && ToppedUp(230, 50, StashMax).rest == 25);  // #1763
static_assert(ToppedUp(212, 50, StashMax).stack == StashMax && ToppedUp(212, 50, StashMax).rest == 7);  // #1771
static_assert(ToppedUp(205, 50, StashMax).stack == StashMax && ToppedUp(205, 50, StashMax).rest == 0);
static_assert(ToppedUp(StashMax, 50, StashMax).stack == 0 && ToppedUp(254, 1, StashMax).stack == StashMax);  // full: no change
static_assert(StashMax - WithdrawMax == 205);  // #1772: a take out of a full stack leaves 205 in the cell
static_assert(FreeColumn(0) == 0 && FreeColumn(0b111) == 3 && FreeColumn(0x3ff) == -1);

}  // namespace pd2::affinity
