// Map properties and portal looks belong to their game (#4172): two games with maps open on the same level, guests with the
// same unit ids in both, and one of the games made again. One game alone answers at once, as before.
#include "../core-events/maps/native_map_sync.cpp"
#include "../core-events/maps/event_players.cpp"
#include "../core-events/maps/entrance_look.cpp"

#include <cstdio>
#include <map>

namespace altar {
void Host(Peer, uint16_t, const void*, uint32_t) noexcept {}
void Client(uint16_t, const void*, uint32_t) noexcept {}
}  // namespace altar

namespace {

using namespace d2r::rva;
using Context = const D2RL::PluginContext*;
namespace nets = D2RL::Network;
namespace inv = D2RL::Inventory;
namespace panel = native_map_panel;
constexpr int32_t Level = 180;
constexpr int32_t Density = 425, Rarity = 428;  // rolls every guest sees
constexpr uint32_t PlayerId = 2, ItemId = 5;

template <class T>
void Put(uint8_t* base, size_t offset, T value) { std::memcpy(base + offset, &value, sizeof value); }

struct World {
	uint64_t live = 0;
	alignas(8) uint8_t game[GameCounters + 0x20] {}, client[ClientNext + 8] {};
	alignas(8) uint8_t player[0x400] {}, playerData[0x80] {}, item[0x400] {}, itemData[0x100] {};
	int32_t look = 0;
};
World g_worlds[2];
std::map<uint64_t, uint32_t> g_guests;  // peer (and its player handle) -> the class of the one item it carries
std::vector<std::pair<D2RL::Threads::Callback, void*>> g_queue;
std::map<uint64_t, panel::sync::Reply> g_maps;
std::map<uint64_t, entrance_look::Looks> g_sent;
int g_asked = 0;  // inventories read

auto GameAt(int i) noexcept -> d2r::Game* { return reinterpret_cast<d2r::Game*>(g_worlds[i].game); }
auto FakeGameKey(uint16_t id) noexcept -> uint64_t { return id; }
auto FakeGameById(uint64_t key) noexcept -> d2r::Game* {
	return key >= 1 && key <= 2 && g_worlds[key - 1].live ? GameAt(static_cast<int>(key) - 1) : nullptr;
}
auto FakeFindUnit(d2r::Game* game, int32_t type, uint32_t id) noexcept -> d2r::Unit* {
	return type == 4 && id == ItemId ? reinterpret_cast<d2r::Unit*>(g_worlds[game == GameAt(0) ? 0 : 1].item) : nullptr;
}
auto FakeClientUnit(void* client, int32_t) noexcept -> d2r::Unit* { return d2r::At<d2r::Unit*>(client, 8); }
auto FakeInventory(d2r::Unit* unit, const char*, int32_t) noexcept -> void* { return unit; }  // any address of its own
auto FakeRoom(d2r::Unit* unit) noexcept -> void* { return unit; }
auto FakeLevel(void*) noexcept -> int32_t { return Level; }
auto FakeIdentified(d2r::Unit*, uint32_t, int32_t, const char*) noexcept -> int32_t { return 1; }
auto FakeStateList(d2r::Unit* unit, int) noexcept -> void* { return unit; }
auto FakeListStat(uint32_t, void* list, int, int) noexcept -> int {
	return g_worlds[list == static_cast<void*>(g_worlds[0].player) ? 0 : 1].look;
}
auto FakeForEach(Context context, D2RL::PlayerHandle player, const inv::ItemFilter*, inv::ItemCallback callback, void* user) noexcept
	-> inv::Result {
	++g_asked;
	D2RL::Items::ItemInfo info {.structSize = D2RL::Items::ItemInfoSize};
	info.runtimeId = ItemId;
	info.classId = g_guests[player];
	callback(context, &info, user);
	return inv::Result::Success;
}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

// A game whose player carries an item of this class and opens portals with this look
void Start(int i, uint32_t itemClass, int32_t look) {
	World& w = g_worlds[i];
	w = {};
	w.live = 1;
	w.look = look;
	Put(w.game, GameIdField, static_cast<uint16_t>(i + 1));
	Put(w.game, GameClients, static_cast<void*>(w.client));
	Put(w.client, 8, static_cast<void*>(w.player));
	Put(w.player, UnitIdField, PlayerId);
	Put(w.player, UnitData, static_cast<void*>(w.playerData));
	Put(w.item, UnitType, 4);
	Put(w.item, UnitIdField, ItemId);
	Put(w.item, UnitClassId, itemClass);
	Put(w.item, UnitData, static_cast<void*>(w.itemData));
	Put(w.itemData, 0xa0, static_cast<void*>(w.player));
}

// Uses a map: its portal look, then its one roll
void Open(int i, int32_t stat, int32_t value) {
	const panel::Stat roll {stat, 0, value};
	entrance_look::Opening(GameAt(i), g_worlds[i].player, Level);
	panel::Open(GameAt(i), Level, nullptr, &roll, 1);
}

void RunQueue() {
	for (const auto& [call, user] : std::exchange(g_queue, {})) call(nullptr, user);
}

void Ask(std::initializer_list<uint64_t> peers) {
	static uint32_t serial = 0;
	panel::g_limits = {};  // as if half a second had passed
	g_maps.clear();
	for (const uint64_t peer : peers) {
		const panel::sync::Request request {++serial, Level};
		panel::Host(nullptr, 1, peer, panel::Poll, &request, sizeof request, nullptr);
	}
}

}  // namespace

int main() {
	Bind(d2r::sig::GameKey, &FakeGameKey);
	Bind(d2r::sig::GameById, &FakeGameById);
	Bind(d2r::sig::FindUnit, &FakeFindUnit);
	Bind(d2r::sig::ClientUnit, &FakeClientUnit);
	Bind(d2r::sig::UnitInventory, &FakeInventory);
	Bind(d2r::sig::UnitRoom, &FakeRoom);
	Bind(d2r::sig::RoomLevelId, &FakeLevel);
	Bind(d2r::sig::ItemTestFlag, &FakeIdentified);
	Bind(d2r::sig::UnitStateList, &FakeStateList);
	Bind(d2r::sig::ListStatValue, &FakeListStat);
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](Context, D2RL::Threads::Callback call, void* user) noexcept {
		g_queue.emplace_back(call, user);
		return D2RL::Threads::Result::Success;
	};
	D2RL::InventoryService inventory {};
	inventory.forEachInventoryItem = &FakeForEach;
	D2RL::NetworkService network {};
	network.getPeerPlayer = [](Context, nets::ChannelHandle, nets::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = g_guests.contains(peer) ? peer : D2RL::InvalidPlayerHandle;
		return *player ? nets::Result::Success : nets::Result::StaleHandle;
	};
	network.sendToClient = [](Context, nets::ChannelHandle, nets::PeerHandle peer, uint16_t id, const void* data, uint32_t size) noexcept {
		if (size == sizeof(panel::sync::Reply)) std::memcpy(&g_maps[peer], data, size);
		else if (id == entrance_look::Message && size == sizeof(entrance_look::Looks)) std::memcpy(&g_sent[peer], data, size);
		return nets::Result::Success;
	};
	uint8_t context = 0;  // only its address is looked at
	panel::g_context = reinterpret_cast<Context>(&context);
	panel::g_network = event_players::g_network = &network;
	panel::g_threads = event_players::g_threads = &threads;
	panel::g_inventory = event_players::g_inventory = &inventory;
	event_players::g_session = {.generation = 1, .localId = 1, .local = 1};

	int failures = 0;
	const auto check = [&](bool ok, const char* name) {
		if (ok) return;
		std::printf("FAIL %s\n", name);
		++failures;
	};
	const auto rolls = [&](uint64_t peer, int32_t stat, int32_t value) {
		const auto at = g_maps.find(peer);
		return at != g_maps.end() && at->second.properties.count == 1 && at->second.properties.stats[0].id == stat &&
		       at->second.properties.stats[0].value == value;
	};
	const auto look = [&](uint64_t peer, int variant) {
		const auto at = g_sent.find(peer);
		return at != g_sent.end() && at->second.Lookup(entrance_look::Harrogath, Level) == variant;
	};
	const auto join = [&](uint64_t peer, uint32_t itemClass) {
		g_guests[peer] = itemClass;
		event_players::g_session.Join(peer);
		entrance_look::Joined(peer);
	};

	// One game
	Start(0, 20, entrance_look::Gold);
	join(11, 20);
	check(look(11, 0), "a guest gets the looks at its join");
	Open(0, Density, 56);
	check(look(11, entrance_look::Gold), "a guest gets the looks at an opening");
	Ask({11});
	check(rolls(11, Density, 56), "a guest gets the map's rolls");
	check(g_queue.empty() && g_asked == 0, "one game: answered at once, no inventory read");

	// A second game opens the same map level with another roll and another look
	Start(1, 30, entrance_look::Invader);
	join(12, 30);
	RunQueue();
	Open(1, Rarity, 31);
	check(look(11, entrance_look::Gold), "an opening in another game leaves the first one's looks");
	check(look(12, entrance_look::Invader), "the second game's guest gets its own looks");
	join(13, 20);
	RunQueue();
	check(look(13, entrance_look::Gold), "a late guest gets its own game's looks");
	Ask({11, 12, 13});
	RunQueue();
	check(rolls(11, Density, 56) && rolls(13, Density, 56), "the first game's guests read their own map");
	check(rolls(12, Rarity, 31), "the second game's guest reads its own map");

	// A failed opening takes back the look in its own game only
	entrance_look::Opening(GameAt(1), g_worlds[1].player, Level + 1);
	entrance_look::Failed(GameAt(1), Level);
	check(look(12, 0) && look(11, entrance_look::Gold), "a failed opening touches its own game only");

	// The first game ends and is made again with the same id. The other one plays on meanwhile.
	g_worlds[0].live = 0;
	g_guests.erase(11);
	g_guests.erase(13);
	event_players::g_session.Leave(11);
	event_players::g_session.Leave(13);
	Open(1, Rarity, 32);
	Ask({12});
	check(g_queue.empty() && rolls(12, Rarity, 32), "the other game's map, and nothing is kept of the one that ended");
	Start(0, 40, 0);
	join(14, 40);
	RunQueue();
	Open(0, Density, 7);
	check(look(14, 0) && look(12, entrance_look::Invader), "made again: stock red, and the other game keeps its look");
	Ask({12, 14});
	RunQueue();
	check(rolls(14, Density, 7) && rolls(12, Rarity, 32), "made again: each guest its own map");

	// A new local game forgets everything, as before
	panel::sync::Travel(true);
	entrance_look::Reset();
	Ask({12});
	RunQueue();
	check(!g_maps.contains(12) && entrance_look::g_hosts.empty(), "a new local game starts with nothing");
	return failures;
}
