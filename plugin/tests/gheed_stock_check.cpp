// The map event's Gheed builds his unique stock at his first trade and keeps it, whatever the Act I Gheed has sold before
// and whoever leaves the Rogue Encampment (#4094). D2R keeps one store record for both. The mod's own Trade, Refresh, Fill
// and stock build run here; behind them stand copies of what 95032's 0x540850, 0x502f00 and 0x503290 do with the record.
// Nothing runs between two steps, so no case leans on his think.
#include "../core-events/maps/gheed_store.cpp"

#include <cstdio>

namespace {

enum class Stock { None, Plain, Uniques };
struct Store {  // the parts of D2R's store record the two functions use
	alignas(8) uint8_t record[0x78];
	Stock stock;
	int fills;
};
Store g_gheed {}, g_charsi {};
int32_t g_event = GheedEvent, g_state = 1;  // the event, its state (1: he stands there)
int g_traders = 1;                           // players at the NPC of the trade
int g_failures = 0, g_idled = 0;
alignas(8) uint8_t g_game[0x200] {}, g_mapGheed[0x200] {}, g_townGheed[0x200] {};

void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

auto TheGame() -> Game* { return reinterpret_cast<Game*>(g_game); }
auto Opened(Store& store) -> uint32_t& { return *reinterpret_cast<uint32_t*>(store.record + 0x30); }

auto D2RRecord(Game*, Unit*, uint64_t*) noexcept -> uint8_t* { return g_gheed.record; }
auto D2RClassRecord(Game*, int32_t npcClass, uint64_t*) noexcept -> uint8_t* {
	return npcClass == GheedClass ? g_gheed.record : nullptr;
}
auto D2RNow() noexcept -> uint64_t { return 1; }
void D2RFill(Game*, Unit*, Unit*) noexcept {
	g_gheed.stock = Stock::Plain;
	++g_gheed.fills;
}
void Clear(Store& store) {
	store.stock = Stock::None;
	store.record[0x34] = 0;
}
// 0x502f00
void D2REmpty(Game*, uint8_t* record, Unit*) noexcept {
	Check(record == g_gheed.record, "only Gheed's record is emptied");
	Clear(g_gheed);
}

// 0x540850
void D2RTrade(Game* game, Unit* player, Unit* npc) noexcept {
	Opened(g_gheed) = 1;
	if (g_gheed.record[0x34] != 0) {
		if (g_traders > 1) {
			return;
		}
		const bool restock = g_gheed.record[0x35] != 0;
		g_gheed.record[0x35] = 0;
		if (!restock) {
			return;
		}
		Clear(g_gheed);
	}
	Fill(game, player, npc);  // the fill is hooked
	g_gheed.record[0x34] = 1;
}

// 0x503290; else than for the last player, 4 minutes have passed
void D2RRefresh(Game*, Unit*, uint8_t, int32_t nobodyLeft) noexcept {
	for (Store* store : {&g_gheed, &g_charsi}) {
		if (Opened(*store) == 0 || store->record[0x34] == 0) {
			continue;
		}
		if (nobodyLeft != 0) {
			Clear(*store);
		} else {
			store->record[0x35] = 1;
		}
	}
}

void TradeMap() { Trade(TheGame(), nullptr, reinterpret_cast<Unit*>(g_mapGheed)); }
void TradeTown() { Trade(TheGame(), nullptr, reinterpret_cast<Unit*>(g_townGheed)); }
void LastLeaves() { Refresh(TheGame(), nullptr, 0, 1); }
void OneLeaves() { Refresh(TheGame(), nullptr, 0, 0); }
auto Uniques() -> bool { return g_gheed.stock == Stock::Uniques && g_gheed.record[0x34] == 1; }
auto FirstPlain() -> bool { return g_gheed.stock == Stock::Plain && g_gheed.fills == 1; }

auto Room(Unit* unit) noexcept -> void* { return unit; }
auto Level(void* room) noexcept -> int32_t { return room == g_townGheed ? 1 : 171; }
void IdleFor(Game*, Unit*, int32_t) noexcept { ++g_idled; }

// An empty uniqueitems table: the event's stock is built, with no item in it
auto __cdecl Table(const D2RL::PluginContext*, D2RL::DataTables::Bank, D2RL::DataTables::TableId, D2RL::DataTables::TableView* out) noexcept
	-> D2RL::DataTables::Result {
	out->rowSize = 0x100;
	return D2RL::DataTables::Result::Success;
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

void Start(int32_t event) {
	g_event = event;
	g_state = 1;
	g_traders = 1;
	g_gheed = {};
	g_charsi = {};
}

}  // namespace

auto MapEvent(Game*) noexcept -> int32_t { return g_event; }
auto MapEventSpawns(Game*) noexcept -> int32_t { return g_state; }
// BuildStock's call: the event's stock goes in
auto SetMapEventSpawns(Game*, int32_t spawns) noexcept -> void {
	g_state = spawns;
	g_gheed.stock = Stock::Uniques;
}
auto IsMapLevel(int32_t level) noexcept -> bool { return level >= 171; }

int main() {
	Use(d2r::sig::UnitRoom, &Room);
	Use(d2r::sig::RoomLevelId, &Level);
	Use(d2r::sig::AiIdle, &IdleFor);
	g_record = &D2RRecord;
	g_classRecord = &D2RClassRecord;
	g_now = &D2RNow;
	g_fill = &D2RFill;
	g_empty = &D2REmpty;
	g_trade = &D2RTrade;
	g_refresh = &D2RRefresh;
	g_tables.serviceSize = D2RL::DataTableServiceSize;
	g_tables.serviceVersion = D2RL::DataTableService::AbiVersion;
	g_tables.getTable = Table;
	D2RL::PluginApi api {};
	api.apiSize = D2RL::PluginApiSize;
	api.queryService = Query;
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	g_context = &context;
	for (uint8_t* unit : {g_mapGheed, g_townGheed}) {
		*reinterpret_cast<int32_t*>(unit + d2r::rva::UnitClassId) = GheedClass;
	}

	// The Act I Gheed first
	Start(GheedEvent);
	TradeTown();
	Check(FirstPlain(), "the Act I Gheed sells his own stock");
	TradeMap();
	Check(Uniques(), "Act I trade, map trade: the uniques");
	TradeTown();
	TradeMap();
	Check(Uniques() && g_gheed.fills == 1, "more trades with both: still those uniques");

	Start(GheedEvent);
	TradeTown();
	g_traders = 2;
	TradeMap();
	Check(Uniques(), "Act I trade, map trade with two players at him: the uniques");

	// A player leaves the Rogue Encampment
	Start(GheedEvent);
	TradeMap();
	LastLeaves();
	Check(Uniques(), "map trade, the last player leaves: the uniques stay");
	TradeMap();
	Check(Uniques() && g_gheed.fills == 0, "and the next map trade shows them");
	OneLeaves();
	TradeMap();
	Check(Uniques() && g_gheed.fills == 0, "one of several leaves after 4 minutes, map trade: the same");

	// The restock mark D2R leaves on a record it empties
	Start(GheedEvent);
	TradeTown();
	OneLeaves();
	LastLeaves();
	Check(g_gheed.stock == Stock::None && g_gheed.record[0x35] == 1, "before the first map trade D2R empties the record");
	TradeMap();
	TradeMap();
	Check(Uniques(), "a restock mark from before the uniques does not throw them away");

	// Trades with the Act I Gheed while the map's waits
	Start(GheedEvent);
	for (int i = 0; i < 3; ++i) {
		TradeTown();
		ThinkNpc(TheGame(), reinterpret_cast<Unit*>(g_mapGheed), nullptr);
	}
	Check(FirstPlain() && g_idled == 3, "trades with the Act I Gheed keep his stock while the map's waits");
	OneLeaves();
	TradeTown();
	Check(g_gheed.stock == Stock::Plain && g_gheed.fills == 2, "D2R restocks the Act I Gheed as before");

	// Everything else is D2R's
	Start(GheedEvent);
	TradeMap();
	g_charsi.record[0x34] = 1;
	Opened(g_charsi) = 1;
	OneLeaves();
	Check(g_charsi.record[0x35] == 1 && g_gheed.record[0x35] == 0, "another NPC's store is still marked for a restock");
	LastLeaves();
	Check(g_charsi.record[0x34] == 0 && Uniques(), "and still emptied");

	Start(GheedEvent + 1);
	TradeTown();
	OneLeaves();
	Check(g_gheed.record[0x35] == 1, "without the event D2R marks the Act I Gheed's store");
	LastLeaves();
	Check(g_gheed.stock == Stock::None, "and empties it");
	return g_failures;
}
