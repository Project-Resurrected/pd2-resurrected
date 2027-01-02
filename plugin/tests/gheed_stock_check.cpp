// The map event's Gheed keeps his unique stock when a party member leaves the Rogue Encampment, and builds it when the Act I
// Gheed has sold something before him (#4094). D2R keeps one store record for both; Leave and Trade do what 95032's 0x503290
// and 0x540850 do with its flags.
#include "../core-events/maps/gheed_store.cpp"

#include <cstdio>

namespace {

int32_t g_event = GheedEvent, g_state = 1, g_level = 171;  // the event, its state (1: he stands there), the level he is in
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

enum class Stock { None, Plain, Uniques };
Stock g_stock = Stock::None;
alignas(8) uint8_t g_storeRecord[0x78] {};

auto Record(Game*, Unit*, uint64_t*) noexcept -> uint8_t* { return g_storeRecord; }
void PlainFill(Game*, Unit*, Unit*) noexcept { g_stock = Stock::Plain; }
auto Room(Unit*) noexcept -> void* { return g_storeRecord; }
auto Level(void*) noexcept -> int32_t { return g_level; }
int g_idled = 0;
void IdleFor(Game*, Unit*, int32_t) noexcept { ++g_idled; }

void Empty() {
	g_stock = Stock::None;
	g_storeRecord[0x34] = 0;
}

// 0x503290: a player leaves the act's town. `last`: nobody is left there; else 4 minutes have passed.
void Leave(bool last) {
	if (*reinterpret_cast<uint32_t*>(g_storeRecord + 0x30) == 0 || g_storeRecord[0x34] == 0) {
		return;
	}
	if (last) {
		Empty();
	} else {
		g_storeRecord[0x35] = 1;
	}
}

// 0x540850: a trade with either Gheed; the map's fills as Fill does
void Trade(bool map) {
	*reinterpret_cast<uint32_t*>(g_storeRecord + 0x30) = 1;
	if (g_storeRecord[0x34] != 0) {
		const bool restock = g_storeRecord[0x35] != 0;
		g_storeRecord[0x35] = 0;
		if (!restock) {
			return;
		}
		Empty();
	}
	if (map && g_event == GheedEvent && g_state < StockBuilt) {
		g_state = StockBuilt;
		g_stock = Stock::Uniques;
	} else {
		PlainFill(nullptr, nullptr, nullptr);
	}
	g_storeRecord[0x34] = 1;
}

template <class Fn>
void Use(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

void Start(int32_t event) {
	g_event = event;
	g_state = 1;
	g_stock = Stock::None;
	std::memset(g_storeRecord, 0, sizeof(g_storeRecord));
}

}  // namespace

auto MapEvent(Game*) noexcept -> int32_t { return g_event; }
auto MapEventSpawns(Game*) noexcept -> int32_t { return g_state; }
auto SetMapEventSpawns(Game*, int32_t spawns) noexcept -> void { g_state = spawns; }
auto IsMapLevel(int32_t level) noexcept -> bool { return level >= 171; }

int main() {
	Use(d2r::sig::UnitRoom, &Room);
	Use(d2r::sig::RoomLevelId, &Level);
	Use(d2r::sig::AiIdle, &IdleFor);
	g_record = &Record;
	g_fill = &PlainFill;
	static uint8_t game[8] {}, unit[0x200] {};
	*reinterpret_cast<int32_t*>(unit + d2r::rva::UnitClassId) = GheedClass;
	const auto think = [&] { ThinkNpc(reinterpret_cast<Game*>(game), reinterpret_cast<Unit*>(unit), nullptr); };

	Start(GheedEvent);
	think();
	Trade(true);
	think();
	Check(g_stock == Stock::Uniques && g_idled == 2, "the first trade with the map's Gheed shows the uniques");
	Leave(true);
	Trade(true);
	Check(g_stock == Stock::Uniques, "they stay when the last player leaves the Rogue Encampment");
	think();
	Leave(false);
	Trade(true);
	Check(g_stock == Stock::Uniques, "they stay when one of several leaves it after 4 minutes");

	Start(GheedEvent);
	Trade(false);
	Check(g_stock == Stock::Plain, "the Act I Gheed sells his own stock");
	think();
	Trade(true);
	Check(g_stock == Stock::Uniques, "a trade with him first does not cost the event its uniques");

	Start(GheedEvent + 1);
	Trade(false);
	think();
	Leave(false);
	Check(g_storeRecord[0x35] == 1, "without the event D2R restocks him as before");
	return g_failures;
}
