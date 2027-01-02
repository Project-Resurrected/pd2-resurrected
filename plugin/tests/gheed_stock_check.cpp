// The map event's Gheed has a store of his own, as in PD2 (#4094). The mod's Trade, Buy, Sees, Fill and stock build run here
// with items that are units of their own in the inventory that holds them. Behind them stand copies of what 95032's 0x540850
// (trade open), 0x53d850 (buy), 0x53f1a0 (sale), 0x540490 (who sees an item), 0x502f00 (empty), 0x540aa0 (a unit's inventory),
// 0x503290 (a town's stores) and 0x5026f0 (the end of a game) do with D2R's store records.
#include "../core-events/maps/gheed_store.cpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <vector>

namespace {

constexpr uint32_t QuiverCode = 0x20767161;  // 'aqv ': D2R keeps a copy of a sold one in stock (PermStoreItem)
constexpr int32_t PlainPrice = 500, PlainItems = 3, EventPrice = 900000;  // his price less the buyers' 10%
constexpr int UnitStore = 0x98;  // the inventory D2R lets an NPC's unit hold
constexpr int32_t Charsi = 154;

struct Inventory {
	std::vector<Unit*> items;
};
struct Item {
	alignas(8) uint8_t unit[0x140];
	alignas(8) uint8_t data[0x100];
	int32_t unique;  // the uniqueitems row, -1 a plain item
	bool live;
};
struct Body {
	alignas(8) uint8_t bytes[0x200];
	int32_t level;
	Inventory bag;  // a player's
	int64_t gold;
	Unit* partner;  // whom a player trades with
	std::vector<uint32_t> shown;
};
std::deque<Item> g_items;
std::deque<Inventory> g_inventories;
alignas(8) uint8_t g_game[0x8000] {};
alignas(8) uint8_t g_records[3][0x78] {};
constexpr int32_t RecordClasses[] = {GheedClass, Charsi, 1076};  // 1076: monstats `unused`
Body g_mapGheed {}, g_townGheed {}, g_one {}, g_two {};
int32_t g_event = GheedEvent, g_state = 1;
int g_failures = 0;
uint32_t g_nextId = 0;

void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

template <class T>
auto Field(void* at, int offset) -> T& {
	return *reinterpret_cast<T*>(static_cast<uint8_t*>(at) + offset);
}
auto TheGame() -> Game* { return reinterpret_cast<Game*>(g_game); }
auto AsUnit(Body& body) -> Unit* { return reinterpret_cast<Unit*>(body.bytes); }
auto AsBody(Unit* unit) -> Body& { return *reinterpret_cast<Body*>(unit); }
auto AsItem(Unit* unit) -> Item& { return *reinterpret_cast<Item*>(unit); }
auto IdOf(Unit* unit) -> uint32_t { return Field<uint32_t>(unit, d2r::rva::UnitIdField); }
auto Identified(Unit* item) -> bool { return (Field<uint32_t>(AsItem(item).data, ItemDataFlags) & ItemFlagIdentified) != 0; }

auto NewItem(int32_t unique) -> Unit* {
	Item& item = g_items.emplace_back();
	item = {};
	item.unique = unique;
	item.live = true;
	auto* unit = reinterpret_cast<Unit*>(item.unit);
	Field<int32_t>(unit, d2r::rva::UnitType) = UnitItem;
	Field<uint32_t>(unit, d2r::rva::UnitIdField) = ++g_nextId;
	Field<void*>(unit, d2r::rva::UnitData) = item.data;
	Field<uint32_t>(item.data, ItemDataFlags) = ItemFlagIdentified;
	return unit;
}
void Put(Unit* item, Inventory& to) {
	to.items.push_back(item);
	Field<void*>(AsItem(item).data, ItemOwnerInventory) = &to;
}
auto Take(Unit* item, Inventory& from) -> bool { return std::erase(from.items, item) != 0; }
auto StoreOf(uint8_t* record) -> Inventory& { return *Field<Inventory*>(record, 8); }

// --- D2R's own ---------------------------------------------------------------------------------------------------------

auto D2RClassRecord(Game*, int32_t npcClass, uint64_t*) noexcept -> uint8_t* {
	const auto at = std::find_if(std::begin(g_records), std::end(g_records),
	                             [&](uint8_t* r) { return Field<uint16_t>(r, 0) == static_cast<uint16_t>(npcClass); });
	return at == std::end(g_records) ? nullptr : *at;
}
auto D2RRecord(Game* game, Unit* npc, uint64_t* out) noexcept -> uint8_t* {
	return D2RClassRecord(game, Field<int32_t>(npc, d2r::rva::UnitClassId), out);
}
void D2RAttach(Unit* npc, uint8_t* record) noexcept { Field<Inventory*>(npc, UnitStore) = &StoreOf(record); }
void Renew(uint8_t* record) {
	for (Unit* item : StoreOf(record).items) {
		AsItem(item).live = false;
	}
	Field<Inventory*>(record, 8) = &g_inventories.emplace_back();
	record[0x34] = 0;
}
void D2REmpty(Game*, uint8_t* record, Unit* npc) noexcept {
	Renew(record);
	D2RAttach(npc, record);
}
auto D2RNow() noexcept -> uint64_t { return 1; }

void D2RFill(Game*, Unit*, Unit* npc) noexcept {
	for (int i = 0; i < PlainItems; ++i) {
		Put(NewItem(-1), *Field<Inventory*>(npc, UnitStore));
	}
}
auto D2RSees(Game* game, Unit* player, Unit* npc, Unit* item, int32_t) noexcept -> int32_t {
	if (AsBody(player).partner != npc) {
		return 0;
	}
	const auto& items = StoreOf(D2RRecord(game, npc, nullptr)).items;
	return std::find(items.begin(), items.end(), item) != items.end() ? 1 : 0;
}
auto SeesIt(Body& player, Body& npc, Unit* item) -> bool { return Sees(TheGame(), AsUnit(player), AsUnit(npc), item, 0) != 0; }

void D2RTrade(Game* game, Unit* player, Unit* npc) noexcept {
	uint8_t* record = D2RRecord(game, npc, nullptr);
	Field<uint32_t>(record, 0x30) = 1;
	Field<uint32_t>(record, 4) = IdOf(npc);
	const bool others = &AsBody(player) == &g_one ? g_two.partner == npc : g_one.partner == npc;
	if (record[0x34] != 0 && !others) {
		if (record[0x35] != 0) {
			D2REmpty(game, record, npc);
		}
		record[0x35] = 0;
	}
	if (record[0x34] == 0) {
		Fill(game, player, npc);  // the fill is hooked
		record[0x34] = 1;
	}
	AsBody(player).partner = npc;
	AsBody(player).shown.clear();
	for (Unit* item : StoreOf(D2RRecord(game, npc, nullptr)).items) {
		if (SeesIt(AsBody(player), AsBody(npc), item)) {
			AsBody(player).shown.push_back(IdOf(item));
		}
	}
}

auto D2RPrice(Unit*, Unit*, int32_t, void*, int32_t, int32_t) noexcept -> uint64_t { return PlainPrice; }
auto D2RKeep(uint8_t, uint8_t, uint32_t, Unit* item) noexcept -> uint64_t { return AsItem(item).unique >= 0 ? 1 : 0; }
auto D2RBuy(Game* game, Unit* player, Unit* npc, uint32_t itemId, uint32_t, uint32_t, uint64_t, uint32_t sent, uint8_t, uint8_t,
            uint8_t) noexcept -> uint64_t {
	const int32_t npcClass = Field<int32_t>(npc, d2r::rva::UnitClassId);
	Inventory& store = StoreOf(D2RClassRecord(game, npcClass, nullptr));
	const auto at = std::find_if(store.items.begin(), store.items.end(), [&](Unit* item) { return IdOf(item) == itemId; });
	if (at == store.items.end()) {
		return 1;
	}
	Unit* item = *at;
	const uint64_t price = Price(player, item, 0, nullptr, npcClass, ModeBuy);  // the price calls are hooked
	if (price != sent) {
		return 7;
	}
	Unit* bought = item;
	if (Keep(0, 1, static_cast<uint32_t>(npcClass), item) != 0) {  // and so is the check for a copy
		bought = NewItem(AsItem(item).unique);
	} else {
		Take(item, store);
	}
	Put(bought, AsBody(player).bag);
	AsBody(player).gold -= static_cast<int64_t>(price);
	return 0;
}
// A sale ends in the inventory the NPC's unit holds
void D2RSell(Body& player, Body& npc, Unit* item) {
	Take(item, player.bag);
	Put(item, *Field<Inventory*>(npc.bytes, UnitStore));
}
// else than for the last player, 4 minutes have passed; npc.txt has Gheed and Charsi
void D2RLeavesTown(bool nobodyLeft) {
	for (uint8_t* record : {g_records[0], g_records[1], g_records[2]}) {
		const int32_t npcClass = Field<uint16_t>(record, 0);
		if ((npcClass != GheedClass && npcClass != Charsi) || Field<uint32_t>(record, 0x30) == 0 || record[0x34] == 0) {
			continue;
		}
		if (!nobodyLeft) {
			record[0x35] = 1;
			continue;
		}
		Renew(record);
		for (Body* npc : {&g_mapGheed, &g_townGheed}) {
			if (IdOf(AsUnit(*npc)) == Field<uint32_t>(record, 4)) {
				D2RAttach(AsUnit(*npc), record);
			}
		}
	}
}
void D2REndsGame() {
	for (uint8_t* record : {g_records[0], g_records[1], g_records[2]}) {
		Renew(record);
	}
}

auto D2RMaker(Unit* npc, uint32_t, Game* game, int32_t, int32_t quality, int32_t ilvl, int32_t) noexcept -> Unit* {
	Unit* item = CreateItem(npc, 5, game, 4, quality, 0, 0, ilvl, 0, 0, 0);  // the item creation is hooked
	if (item != nullptr) {
		Put(item, *Field<Inventory*>(npc, UnitStore));
	}
	return item;
}
auto SpawnItem(Game*, void* request, int32_t) noexcept -> Unit* { return NewItem(Field<int32_t>(request, ReqUnique) - 1); }
auto Quality(Unit* item) noexcept -> int32_t { return AsItem(item).unique >= 0 ? QualityUnique : 2; }
void SetFlag(Unit* item, uint32_t flag, int32_t on) noexcept {
	uint32_t& flags = Field<uint32_t>(AsItem(item).data, ItemDataFlags);
	flags = on != 0 ? flags | flag : flags & ~flag;
}
void Identify(Game*, Unit*, Unit* item, int32_t) noexcept { SetFlag(item, ItemFlagIdentified, 1); }
auto InventoryOf(Unit* unit, const char*, int32_t) noexcept -> void* {
	return Field<int32_t>(unit, d2r::rva::UnitType) == 0 ? &AsBody(unit).bag : Field<Inventory*>(unit, UnitStore);
}
auto Find(Game*, int32_t, uint32_t id) noexcept -> Unit* {
	for (Item& item : g_items) {
		if (item.live && IdOf(reinterpret_cast<Unit*>(item.unit)) == id) {
			return reinterpret_cast<Unit*>(item.unit);
		}
	}
	return nullptr;
}
auto Reduced(Unit*, int32_t stat, int32_t) noexcept -> int32_t { return stat == StatReducedPrices ? 10 : 0; }
auto Room(Unit* unit) noexcept -> void* { return unit; }
auto Level(void* room) noexcept -> int32_t { return static_cast<Body*>(room)->level; }

// --- uniqueitems: 16 rows of quivers, one of them not enabled -----------------------------------------------------------

constexpr uint32_t Rows = 16;
alignas(8) uint8_t g_uniques_[Rows][0x100] {};
auto __cdecl Table(const D2RL::PluginContext*, D2RL::DataTables::Bank, D2RL::DataTables::TableId, D2RL::DataTables::TableView* out) noexcept
	-> D2RL::DataTables::Result {
	out->rows = g_uniques_;
	out->rowSize = sizeof(g_uniques_[0]);
	out->rowCount = Rows;
	return D2RL::DataTables::Result::Success;
}
auto __cdecl Base(const D2RL::PluginContext*, D2RL::DataTables::Bank, D2RL::DataTables::TableId, uint32_t code,
                  D2RL::DataTables::RowView*) noexcept -> D2RL::DataTables::Result {
	return code == QuiverCode ? D2RL::DataTables::Result::Success : D2RL::DataTables::Result::NotFound;
}
D2RL::DataTableService g_tables {};
auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** out) noexcept -> D2RL::ServiceQueryResult {
	if (id != D2RL::DataTableService::Id) {
		return D2RL::ServiceQueryResult::Unavailable;
	}
	*out = &g_tables;
	return D2RL::ServiceQueryResult::Success;
}

template <class Fn>
void Use(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

// --- The steps ---------------------------------------------------------------------------------------------------------

void Start(int32_t event) {
	D2REndsGame();
	g_items.clear();
	g_event = event;
	g_state = 1;
	for (size_t i = 0; i < std::size(g_records); ++i) {
		std::memset(g_records[i], 0, sizeof(g_records[i]));
		Field<uint16_t>(g_records[i], 0) = static_cast<uint16_t>(RecordClasses[i]);
		Field<Inventory*>(g_records[i], 8) = &g_inventories.emplace_back();
	}
	for (Body* body : {&g_mapGheed, &g_townGheed, &g_one, &g_two}) {
		*body = {};
		const bool npc = body == &g_mapGheed || body == &g_townGheed;
		Field<int32_t>(body->bytes, d2r::rva::UnitType) = npc ? 1 : 0;
		Field<int32_t>(body->bytes, d2r::rva::UnitClassId) = npc ? GheedClass : 0;
		Field<uint32_t>(body->bytes, d2r::rva::UnitIdField) = ++g_nextId;
		body->gold = 5000000;
		if (npc) {
			D2RAttach(AsUnit(*body), g_records[0]);  // as D2R spawns him
		}
	}
	g_mapGheed.level = 171;
	g_townGheed.level = 1;
}
using Ids = std::vector<uint32_t>;
auto TradeWith(Body& player, Body& npc) -> Ids {
	player.level = npc.level;
	Trade(TheGame(), AsUnit(player), AsUnit(npc));
	return player.shown;
}
auto BuyFrom(Body& player, Body& npc, uint32_t id, int32_t price) -> bool {
	return Buy(TheGame(), AsUnit(player), AsUnit(npc), id, 0, 0, 0, static_cast<uint32_t>(price), 0, 0, 0) == 0;
}
// Every id a live unidentified unique, or every one a live plain item
auto AllUniques(const Ids& ids) -> bool {
	return !ids.empty() && std::all_of(ids.begin(), ids.end(), [](uint32_t id) {
		Unit* item = Find(nullptr, UnitItem, id);
		return item != nullptr && AsItem(item).unique >= 0 && !Identified(item);
	});
}
auto AllPlain(const Ids& ids) -> bool {
	return ids.size() == PlainItems && std::all_of(ids.begin(), ids.end(), [](uint32_t id) {
		Unit* item = Find(nullptr, UnitItem, id);
		return item != nullptr && AsItem(item).unique < 0;
	});
}
// What a wrong store leaves out is 0 here, so a failed case does not stop the others
auto Nth(const Ids& ids, size_t n) -> uint32_t { return n < ids.size() ? ids[n] : 0; }
auto LastBought(const Body& player) -> uint32_t { return player.bag.items.empty() ? 0 : IdOf(player.bag.items.back()); }
auto Without(Ids ids, uint32_t id) -> Ids {
	std::erase(ids, id);
	return ids;
}
auto LiveOutside(const Body& a, const Body& b) -> size_t {
	size_t live = 0;
	for (Item& item : g_items) {
		auto* unit = reinterpret_cast<Unit*>(item.unit);
		const auto in = [&](const Body& body) { return std::find(body.bag.items.begin(), body.bag.items.end(), unit) != body.bag.items.end(); };
		live += item.live && !in(a) && !in(b) ? 1 : 0;
	}
	return live;
}

}  // namespace

auto MapEvent(Game*) noexcept -> int32_t { return g_event; }
auto MapEventSpawns(Game*) noexcept -> int32_t { return g_state; }
auto SetMapEventSpawns(Game*, int32_t spawns) noexcept -> void { g_state = spawns; }
auto IsMapLevel(int32_t level) noexcept -> bool { return level >= 171; }

int main() {
	Use(d2r::sig::UnitRoom, &Room);
	Use(d2r::sig::RoomLevelId, &Level);
	Use(d2r::sig::ItemSpawn, &SpawnItem);
	Use(d2r::sig::ItemQuality, &Quality);
	Use(d2r::sig::SetItemFlag, &SetFlag);
	Use(d2r::sig::UnitStat, &Reduced);
	Use(d2r::sig::FindUnit, &Find);
	Use(d2r::sig::UnitInventory, &InventoryOf);
	Use(d2r::sig::IdentifyItem, &Identify);
	g_record = &D2RRecord;
	g_classRecord = &D2RClassRecord;
	g_now = &D2RNow;
	g_fill = &D2RFill;
	g_maker = &D2RMaker;
	g_empty = &D2REmpty;
	g_trade = &D2RTrade;
	g_price = &D2RPrice;
	g_keep = &D2RKeep;
	g_buy = &D2RBuy;
	g_attach = &D2RAttach;
	g_sees = &D2RSees;
	g_identify = true;
	g_ownStore = true;
	for (uint32_t i = 0; i < Rows; ++i) {
		Field<uint32_t>(g_uniques_[i], UqCode) = QuiverCode;
		Field<uint32_t>(g_uniques_[i], UqFlags) = i == 3 ? UqSpawnable | UqDisabled : UqSpawnable;
		Field<uint16_t>(g_uniques_[i], UqRarity) = 1;
		Field<uint16_t>(g_uniques_[i], UqLvl) = 50;
		Field<uint16_t>(g_uniques_[i], UqLvlReq) = 40;
	}
	g_tables.serviceSize = D2RL::DataTableServiceSize;
	g_tables.serviceVersion = D2RL::DataTableService::AbiVersion;
	g_tables.getTable = Table;
	g_tables.findRowByCode = Base;
	D2RL::PluginApi api {};
	api.apiSize = D2RL::PluginApiSize;
	api.queryService = Query;
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	g_context = &context;
	for (uint8_t* record : {g_records[0], g_records[1], g_records[2]}) {
		Field<Inventory*>(record, 8) = &g_inventories.emplace_back();
	}

	// Two stores: the map trade first, then the town's, then a buy at each
	Start(GheedEvent);
	const Ids event = TradeWith(g_one, g_mapGheed);
	Check(event.size() == 5 && AllUniques(event), "the first map trade shows five unidentified uniques");
	const Ids town = TradeWith(g_one, g_townGheed);
	Check(AllPlain(town), "a town trade after it shows the Act I Gheed's own items, and none of the event's");
	Check(!BuyFrom(g_one, g_townGheed, Nth(event, 0), PlainPrice) && !BuyFrom(g_one, g_townGheed, Nth(event, 0), EventPrice) && g_one.bag.items.empty(),
	      "the Act I Gheed cannot sell an event item, at either price");
	Check(BuyFrom(g_one, g_townGheed, Nth(town, 0), PlainPrice) && LastBought(g_one) == Nth(town, 0) && g_one.gold == 5000000 - PlainPrice,
	      "he sells his own at D2R's price");
	Check(TradeWith(g_one, g_mapGheed) == event && AllUniques(event), "the map's stock is unchanged: the same five units, unidentified");
	Check(!BuyFrom(g_one, g_mapGheed, Nth(event, 2), PlainPrice) && TradeWith(g_one, g_mapGheed) == event, "a map buy at D2R's price is refused");
	const int64_t gold = g_one.gold;
	Check(BuyFrom(g_one, g_mapGheed, Nth(event, 2), EventPrice) && LastBought(g_one) == Nth(event, 2) && Identified(g_one.bag.items.back()) &&
	          g_one.gold == gold - EventPrice,
	      "a map buy at the event price: that unit, identified, for that gold");
	const Ids left = Without(event, Nth(event, 2));
	Check(TradeWith(g_one, g_mapGheed) == left && AllUniques(left), "it took one item, also of a base D2R keeps in stock");
	Check(!BuyFrom(g_one, g_mapGheed, Nth(event, 2), EventPrice), "and it cannot be bought again");
	Check(TradeWith(g_one, g_townGheed) == Without(town, Nth(town, 0)), "the Act I Gheed's stock is as it was");

	// The Act I Gheed first
	Start(GheedEvent);
	const Ids before = TradeWith(g_one, g_townGheed);
	const Ids after = TradeWith(g_one, g_mapGheed);
	Check(after.size() == 5 && AllUniques(after), "the Act I Gheed first: the map's still has five uniques");
	Check(AllPlain(before) && TradeWith(g_one, g_townGheed) == before, "and the Act I Gheed still has the items he had");

	// Two players, each with one of them, in turns
	Start(GheedEvent);
	const Ids mine = TradeWith(g_one, g_mapGheed);
	const Ids theirs = TradeWith(g_two, g_townGheed);
	Check(AllUniques(mine) && AllPlain(theirs), "two players at the two Gheeds see two stocks");
	Check(!BuyFrom(g_two, g_townGheed, Nth(mine, 0), PlainPrice) && BuyFrom(g_one, g_mapGheed, Nth(mine, 0), EventPrice) &&
	          BuyFrom(g_two, g_townGheed, Nth(theirs, 0), PlainPrice) && BuyFrom(g_one, g_mapGheed, Nth(mine, 1), EventPrice),
	      "and buy from them in turns");
	Unit* const sold = NewItem(-1);
	Put(sold, g_two.bag);
	D2RSell(g_two, g_townGheed, sold);
	Unit* const given = NewItem(-1);
	Put(given, g_one.bag);
	D2RSell(g_one, g_mapGheed, given);
	Check(SeesIt(g_two, g_townGheed, sold) && !SeesIt(g_two, g_townGheed, given), "a sale to the Act I Gheed shows with him");
	Check(SeesIt(g_one, g_mapGheed, given) && !SeesIt(g_one, g_mapGheed, sold), "a sale to the map's shows with that one");
	Check(BuyFrom(g_one, g_mapGheed, IdOf(given), PlainPrice) && BuyFrom(g_two, g_townGheed, IdOf(sold), PlainPrice), "and each can be bought back there");
	g_two.partner = nullptr;
	const Ids rest = Without(Without(mine, Nth(mine, 0)), Nth(mine, 1));
	Check(TradeWith(g_two, g_mapGheed) == rest && g_one.partner == g_two.partner, "the second player joins at the map's: what is left");

	// Players leave the Rogue Encampment
	Start(GheedEvent);
	const Ids stays = TradeWith(g_one, g_mapGheed);
	const Ids goes = TradeWith(g_two, g_townGheed);
	g_two.partner = nullptr;
	D2RLeavesTown(true);
	Check(Find(nullptr, UnitItem, Nth(goes, 0)) == nullptr && AllUniques(stays), "the last one leaves: D2R empties the Act I Gheed's store only");
	g_one.partner = nullptr;
	Check(TradeWith(g_one, g_mapGheed) == stays, "the next map trade shows the same five units");
	const Ids fresh = TradeWith(g_two, g_townGheed);
	Check(AllPlain(fresh) && fresh != goes, "the Act I Gheed fills his again at the next trade");
	g_two.partner = nullptr;
	D2RLeavesTown(false);
	g_one.partner = nullptr;
	Check(TradeWith(g_one, g_mapGheed) == stays, "one of several leaves after 4 minutes: the same");
	const Ids restocked = TradeWith(g_two, g_townGheed);
	Check(AllPlain(restocked) && restocked != fresh, "and the Act I Gheed restocks as D2R has it");

	// What comes after in the same game
	g_event = GheedEvent + 1;
	g_state = 0;
	Check(TradeWith(g_one, g_mapGheed) == stays && BuyFrom(g_one, g_mapGheed, Nth(stays, 0), EventPrice), "another event follows: his store stays his");
	g_event = GheedEvent;
	g_state = 1;
	const Ids again = TradeWith(g_one, g_mapGheed);
	Check(again.size() == 5 && AllUniques(again) && Nth(again, 0) != Nth(stays, 1) && Find(nullptr, UnitItem, Nth(stays, 1)) == nullptr,
	      "a second Gheed event brings a new stock, and the old one is freed");
	D2REndsGame();
	Check(LiveOutside(g_one, g_two) == 0, "D2R frees both stores at the end of the game");

	// The next game starts without any of it
	Start(GheedEvent);
	Check(AllPlain(TradeWith(g_one, g_townGheed)) && AllUniques(TradeWith(g_one, g_mapGheed)), "the next game: two new stocks");

	// Without the event
	Start(GheedEvent + 1);
	const Ids shared = TradeWith(g_one, g_mapGheed);
	Check(AllPlain(shared) && TradeWith(g_one, g_townGheed) == shared, "a Gheed in a map without the event uses D2R's store");

	// Every case leaves the records in their places
	Check(Field<uint16_t>(g_records[0], 0) == GheedClass && Field<uint16_t>(g_records[2], 0) == 1076 && !t_eventStore,
	      "the records are back in their places");
	std::printf("%d failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
