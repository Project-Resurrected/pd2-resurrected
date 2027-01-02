// Monsters Remaining answers each player from its own game (#4170): two games with the same player and item unit ids on
// the same level, one of them made again, and a local game made again while the old one is still there.
#include "../core-ui/monsters_remaining.cpp"

#include <cstdio>
#include <vector>

namespace {

using namespace monsters_remaining;
using namespace d2r::rva;
using Context = const D2RL::PluginContext*;
namespace inv = D2RL::Inventory;
constexpr int32_t Level = 8;
constexpr uint32_t PlayerId = 2, FirstItem = 5;

template <class T>
void Put(uint8_t* base, size_t offset, T value) { std::memcpy(base + offset, &value, sizeof value); }

struct World {
	uint64_t live = 0;
	alignas(8) uint8_t game[GameCounters + 0x20] {}, client[ClientNext + 8] {};
	alignas(8) uint8_t player[0x400] {}, items[2][0x400] {}, itemData[2][0x100] {};
	alignas(8) uint8_t region[0x300] {};
	const uint8_t* regions[Level + 1] {};
};
World g_worlds[2];

struct Peer {
	uint64_t peer;
	D2RL::PlayerHandle handle;
	std::vector<uint32_t> classes;  // what its player carries: item ids from FirstItem up
};
std::vector<Peer> g_guests;
struct Job {
	D2RL::Threads::Callback call;
	void* user;
};
std::vector<Job> g_queue;
std::vector<std::pair<uint64_t, sync::Reply>> g_replies;
int g_asked = 0;  // inventories read

auto GameAt(int i) noexcept -> d2r::Game* { return reinterpret_cast<d2r::Game*>(g_worlds[i].game); }

auto FakeGameKey(uint16_t id) noexcept -> uint64_t { return id; }
auto FakeGameById(uint64_t key) noexcept -> d2r::Game* {
	return key >= 1 && key <= 2 && g_worlds[key - 1].live ? GameAt(static_cast<int>(key) - 1) : nullptr;
}
auto FakeFindUnit(d2r::Game* game, int32_t type, uint32_t id) noexcept -> d2r::Unit* {
	World& w = game == GameAt(0) ? g_worlds[0] : g_worlds[1];
	if (type == 0) return id == PlayerId && d2r::At<void*>(w.game, GameClients) ? reinterpret_cast<d2r::Unit*>(w.player) : nullptr;
	return type == 4 && id - FirstItem < 2 ? reinterpret_cast<d2r::Unit*>(w.items[id - FirstItem]) : nullptr;
}
auto FakeClientUnit(void* client, int32_t) noexcept -> d2r::Unit* { return d2r::At<d2r::Unit*>(client, 8); }
auto FakeInventory(d2r::Unit* unit, const char*, int32_t) noexcept -> void* { return unit; }  // any address of its own
auto __cdecl FakeLevelOf(const void*) noexcept -> int32_t { return Level; }

// The game with its player and two items of these classes, `left` monsters to go, all rooms met
void Start(int i, int32_t left, uint32_t first, uint32_t second) {
	World& w = g_worlds[i];
	w = {};
	w.live = 1;
	Put(w.game, GameIdField, static_cast<uint16_t>(i + 1));
	Put(w.game, GameClients, static_cast<void*>(w.client));
	Put(w.client, 8, static_cast<void*>(w.player));
	Put(w.player, UnitIdField, PlayerId);
	for (uint32_t n = 0; n < 2; ++n) {
		Put(w.items[n], UnitType, 4);
		Put(w.items[n], UnitIdField, FirstItem + n);
		Put(w.items[n], UnitClassId, n == 0 ? first : second);
		Put(w.items[n], UnitData, static_cast<void*>(w.itemData[n]));
		Put(w.itemData[n], 0xa0, static_cast<void*>(w.player));
	}
	Put(w.region, RegionRoomsMade, int32_t {10});
	Put(w.region, RegionRooms, int32_t {10});
	Put(w.region, RegionSpawned, left + 5);
	Put(w.region, RegionKilled, int32_t {5});
	w.regions[Level] = w.region;
	Put(w.game, GameMonRegions, static_cast<const void*>(w.regions));
}

void RunQueue() {
	for (const Job& job : std::exchange(g_queue, {})) job.call(nullptr, job.user);
}

// Every guest asks once. The monsters left that each one is told, -1: no answer
auto Ask() -> std::vector<int32_t> {
	static uint64_t serial = 0;
	++serial;
	g_replies.clear();
	g_host.Forget();  // as if a second had passed
	for (const Peer& p : g_guests) {
		const sync::Request request {serial, PlayerId, Level};
		OnHostMessage(nullptr, 1, p.peer, sync::Poll, &request, sizeof request, nullptr);
	}
	RunQueue();
	std::vector<int32_t> out;
	for (const Peer& p : g_guests) {
		out.push_back(-1);
		for (const auto& [peer, reply] : g_replies) {
			if (peer == p.peer) out.back() = (reply.word >> 63) != 0 ? static_cast<int32_t>(static_cast<uint32_t>(reply.word)) : 0;
		}
	}
	return out;
}

auto FakeForEach(Context context, D2RL::PlayerHandle player, const inv::ItemFilter*, inv::ItemCallback callback, void* user) noexcept
	-> inv::Result {
	++g_asked;
	for (const Peer& p : g_guests) {
		if (p.handle != player) continue;
		for (uint32_t n = 0; n < p.classes.size(); ++n) {
			D2RL::Items::ItemInfo info {.structSize = D2RL::Items::ItemInfoSize};
			info.runtimeId = FirstItem + n;
			info.classId = p.classes[n];
			if (callback(context, &info, user) == inv::IterationAction::Stop) break;
		}
		return inv::Result::Success;
	}
	return inv::Result::StaleHandle;
}

void Spawned(const uint8_t* const*, void*, void*, int) noexcept {}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

}  // namespace

int main() {
	Bind(d2r::sig::GameKey, &FakeGameKey);
	Bind(d2r::sig::GameById, &FakeGameById);
	Bind(d2r::sig::FindUnit, &FakeFindUnit);
	Bind(d2r::sig::ClientUnit, &FakeClientUnit);
	Bind(d2r::sig::UnitInventory, &FakeInventory);
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](Context, D2RL::Threads::Callback call, void* user) noexcept {
		g_queue.push_back({call, user});
		return D2RL::Threads::Result::Success;
	};
	D2RL::DataTableService tables {};
	tables.getTable = [](Context, D2RL::DataTables::Bank, D2RL::DataTables::TableId, D2RL::DataTables::TableView* view) noexcept {
		view->rowCount = Level + 1;
		return D2RL::DataTables::Result::Success;
	};
	D2RL::InventoryService inventory {};
	inventory.forEachInventoryItem = &FakeForEach;
	D2RL::NetworkService network {};
	network.getPeerPlayer = [](Context, net::ChannelHandle, net::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		for (const Peer& p : g_guests) {
			if (p.peer == peer) *player = p.handle;
		}
		return net::Result::Success;
	};
	network.sendToClient = [](Context, net::ChannelHandle, net::PeerHandle peer, uint16_t, const void* data, uint32_t) noexcept {
		g_replies.emplace_back(peer, *static_cast<const sync::Reply*>(data));
		return net::Result::Success;
	};
	g_threads = &threads;
	g_tables = &tables;
	g_inventory = &inventory;
	g_network = &network;
	g_channel = 1;
	g_levelOf = reinterpret_cast<decltype(g_levelOf)>(&FakeLevelOf);
	g_spawned = &Spawned;

	int failures = 0;
	const auto check = [&](const char* name, const std::vector<int32_t>& got, const std::vector<int32_t>& want) {
		if (got == want) return;
		std::printf("FAIL %s: got", name);
		for (const int32_t n : got) std::printf(" %d", n);
		std::printf(", want");
		for (const int32_t n : want) std::printf(" %d", n);
		std::printf("\n");
		++failures;
	};

	// One game: as it always was, and nobody's items are looked at
	Start(0, 7, 20, 21);
	g_guests = {{11, 101, {20, 21}}};
	OnSpawned(g_worlds[0].regions, nullptr, nullptr, 0);
	RunQueue();
	check("one game", Ask(), {7});
	check("one game reads no inventory", {g_asked}, {0});

	// A second one with the same unit ids, its player on the same level. A monster spawns in either one last.
	Start(1, 3, 30, 31);
	g_guests.push_back({12, 102, {30, 31}});
	for (int i = 1; i >= 0; --i) {
		OnSpawned(g_worlds[i].regions, nullptr, nullptr, 0);
		RunQueue();
		check("two games, each guest its own", Ask(), {7, 3});
	}
	// the second item tells them apart, and a guest that fits none or both gets no row rather than a wrong one
	g_guests[1].classes = {20, 31};
	check("a guest that fits no game", Ask(), {7, -1});
	g_guests[1].classes = {};
	check("a guest that fits both games", Ask(), {7, -1});
	g_guests[1].classes = {30, 31};

	// The first game ends, then is made again with the same id and unit ids
	g_worlds[0].live = 0;
	g_guests.erase(g_guests.begin());
	check("the other game plays on alone", Ask(), {3});
	Start(0, 40, 50, 51);
	g_guests.push_back({13, 103, {50, 51}});
	check("made again", Ask(), {3, 40});

	// Ten guests at once all get their answer
	g_worlds[1].live = 0;
	g_guests.clear();
	for (uint64_t n = 0; n < 10; ++n) g_guests.push_back({20 + n, 200 + n, {50, 51}});
	check("ten guests", Ask(), std::vector<int32_t>(10, 40));

	// The local player makes a new game while the old one is still there without it
	g_worlds[1].live = 1;
	Put(g_worlds[0].game, GameClients, static_cast<void*>(nullptr));
	g_player = PlayerId;
	g_level.store(Level);
	Refresh(nullptr, nullptr);
	check("the local player's new game", {static_cast<int32_t>(static_cast<uint32_t>(g_text.load()))}, {3});
	return failures;
}
