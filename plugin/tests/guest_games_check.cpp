// The padlock, big stack takes and stack tab takes of guests on a server with two games and no local player (#4174). Units and
// items have the same ids in both games. Runs inventory_lock.cpp from the guest's message to the player it serves.
#include "../core-ui/inventory_lock.cpp"
#include "two_games.h"

#include <utility>
#include <vector>

namespace {
std::vector<std::pair<D2RL::PlayerHandle, int32_t>> withdrawn;
}

namespace stash_affinity {
uint32_t ViewPage() noexcept { return 0; }
uint32_t WantedBase() noexcept { return 0; }
bool StackOnto(uint32_t, uint32_t) noexcept { return false; }
bool Resend(uint32_t) noexcept { return false; }
bool TakeOut(uint32_t) noexcept { return false; }
void RefreshGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
void WithdrawGuest(D2RL::PlayerHandle player, const GuestWithdrawal& take) noexcept { withdrawn.emplace_back(player, take.count); }
bool StackGuest(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
bool RefuseGuestPut(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
bool RefuseGuestDeposit(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
}
uint64_t stash_tabs::StockView() noexcept { return 0; }

namespace {

using namespace inventory_lock;
using namespace inventory_lock::stock;
namespace inv = D2RL::Inventory;
namespace impl = inventory_lock::stock_impl;
namespace sig = d2r::sig;
using two_games::Bind, two_games::Check, two_games::TestGame, two_games::TestUnit;
using Context = const D2RL::PluginContext*;
constexpr uint32_t PlayerId = 2, ProxyId = 3, InBag = 7, InTab = 8, InStock = 9, Taken = 10, Taken2 = 11, StockClass = 640;
constexpr uint32_t TabOwner = 100;  // the owner id of the first shared page

// One game with one guest. `second` also picks the item data: only the second game's item 7 is a charm, its tab stack a big one.
struct World {
	TestGame& game;
	bool second;
	TestUnit player, proxy, bag, tab, stock, taken, taken2;
	std::array<std::array<uint8_t, 0x100>, 5> itemData {};
	std::array<std::array<uint8_t, 0x20>, aff::MapsPage + 2> pages {};  // the shared pages, then the stack tab
	alignas(8) std::array<uint8_t, 0x100> inventory {}, proxyInventory {};
	alignas(8) std::array<uint8_t, 0x1000> client {};
	bool took = false;

	template <class T>
	static void Put(uint8_t* at, size_t offset, T value) { std::memcpy(at + offset, &value, sizeof value); }

	World(TestGame& in, uint16_t id, uint32_t clientId)
	    : game(in), second(id == 2), player(in, 0, PlayerId), proxy(in, 0, ProxyId), bag(in, 4, InBag), tab(in, 4, InTab),
	      stock(in, 4, InStock), taken(in, 4, Taken), taken2(in, 4, Taken2) {
		Put(game.bytes.data(), d2r::rva::GameIdField, id);
		Put(game.bytes.data(), d2r::rva::GameClients, client.data());
		Put(client.data(), 0, clientId);
		TestUnit* items[] = {&bag, &tab, &stock, &taken, &taken2};
		for (size_t i = 0; i < std::size(items); ++i) {
			items[i]->Put(d2r::rva::UnitData, itemData[i].data());
			items[i]->Put(d2r::rva::UnitPath, itemData[i].data());
			items[i]->Put(d2r::rva::UnitClassId, StockClass);
		}
		itemData[2][0x9c] = 5;
		Put(inventory.data(), 0, 0x1020304u);
		Put(proxyInventory.data(), 0, 0x1020304u);
		Put(proxyInventory.data(), 0x48, PlayerId);
		Put(inventory.data(), 0x68, pages[0].data());
		for (size_t i = 0; i < pages.size(); ++i) {
			const bool last = i + 1 == pages.size();
			Put(pages[i].data(), 0, last ? ProxyId : TabOwner + static_cast<uint32_t>(i));
			pages[i][9] = pages[i][10] = last ? 1 : 0;  // the stack tab, which is no normal page
			if (!last) Put(pages[i].data(), 0x10, pages[i + 1].data());
		}
	}
};
World* worlds[2] {};
std::vector<std::pair<D2RL::Threads::Callback, void*>> work;
D2RL::Network::PeerHandle acknowledged = 0;
CountedOffer offered {};
D2RL::PlayerHandle asked = 0;
bool native = false;

auto WorldOf(const void* unit) -> World& {
	const auto* at = static_cast<const uint8_t*>(unit);
	for (World* w : worlds)
		if (at >= reinterpret_cast<const uint8_t*>(w) && at < reinterpret_cast<const uint8_t*>(w + 1)) return *w;
	std::abort();
}
auto IdOf(const void* unit) -> uint32_t { return d2r::At<uint32_t>(unit, d2r::rva::UnitIdField); }

void Update() {
	for (const auto& [callback, user] : std::exchange(work, {})) callback(nullptr, user);
}

template <class T>
void Say(D2RL::Network::PeerHandle peer, uint16_t message, const T& data) {
	OnHostMessage(nullptr, 0, peer, message, &data, sizeof data, nullptr);
}

// The command of a client as the loader hands it on; true when D2R runs it
template <size_t N>
auto Runs(const uint8_t (&bytes)[N], uint32_t clientId, D2RL::PlayerHandle player, bool stockTake = false) -> bool {
	native = false;
	const net::ClientCommandRequest request {.structSize = sizeof request, .opcode = bytes[0], .clientId = clientId, .size = N,
	    .player = player, .bytes = bytes, .callNext = [](const net::ClientCommandRequest* r) noexcept -> int64_t {
		    native = true;
		    if (r->bytes[0] == 0x63) {  // D2R puts two of the stack into the inventory
			    World& w = *worlds[r->clientId - 5];
			    w.took = true;
			    w.itemData[2][0x9c] -= 2;
		    }
		    return 0;
	    }};
	if (stockTake) impl::Command(nullptr, &request, nullptr);
	else OnCommand(nullptr, &request, nullptr);
	return native;
}

// item 7 out of inventory cell 1,4 (row 5) into the personal stash; the stack 8 off the Maps page to the hand
constexpr uint8_t ToStash[] = {0x54, InBag, 0, 0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 4, 0, 0, 0, 2, 0, 3, 0};
constexpr uint8_t FromTab[] = {0x46, InTab, 0, 0, 0, TabOwner + aff::MapsPage, 0, 0, 0, 0, 0, 0, 0};
// two of stack 9 off the stack tab
constexpr uint8_t FromStock[] = {0x63, 2, 0, 0, 0, InStock, 0, 0, 0, ProxyId, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0};

}  // namespace

int main() {
	static World first {two_games::first, 1, 5}, second {two_games::second, 2, 6};
	worlds[0] = &first;
	worlds[1] = &second;
	Bind(sig::GameKey, +[](uint16_t id) noexcept -> uint64_t { return id; });
	Bind(sig::GameById, +[](uint64_t key) noexcept -> Game* {
		return key == 1 || key == 2 ? static_cast<Game*>(worlds[key - 1]->game) : nullptr;
	});
	Bind(sig::ClientUnit, +[](void* client, int32_t) noexcept -> void* { return static_cast<Unit*>(WorldOf(client).player); });
	Bind(sig::FindUnit, +[](Game* game, int32_t type, uint32_t id) noexcept -> Unit* {
		for (World* w : worlds) {
			if (static_cast<Game*>(w->game) != game) continue;
			for (TestUnit* u : {&w->player, &w->proxy, &w->bag, &w->tab, &w->stock, &w->taken, &w->taken2})
				if (d2r::At<int32_t>(static_cast<Unit*>(*u), d2r::rva::UnitType) == type && IdOf(static_cast<Unit*>(*u)) == id &&
				    (id < Taken || w->took)) return *u;
		}
		return nullptr;
	});
	Bind(sig::ItemPage, +[](Unit* item) noexcept -> uint8_t { return IdOf(item) == InTab ? 4 : 0; });
	Bind(sig::UnitPackedXY, +[](Unit* item) noexcept -> uint32_t { return (IdOf(item) >= Taken ? 0 : 4 << 16) | IdOf(item) % 7; });
	Bind(sig::ItemIsType, +[](Unit* item, int32_t type) noexcept -> int32_t {
		return WorldOf(item).second && IdOf(item) == InBag && type == d2r::rva::ItemTypeCharm;
	});
	Bind(sig::UnitInventory, +[](void* unit, const char*, int) noexcept -> void* {
		World& w = WorldOf(unit);
		return IdOf(unit) == PlayerId ? w.inventory.data() : IdOf(unit) == ProxyId ? w.proxyInventory.data() : nullptr;
	});
	Bind(sig::InventoryFirstItem, +[](void* inventory) noexcept -> Unit* {
		World& w = WorldOf(inventory);
		return inventory == w.proxyInventory.data() ? static_cast<Unit*>(w.stock) : static_cast<Unit*>(w.bag);
	});
	Bind(sig::InventoryNextItem, +[](Unit* item) noexcept -> Unit* {
		World& w = WorldOf(item);
		if (!w.took || (IdOf(item) != InBag && IdOf(item) != Taken)) return nullptr;
		return IdOf(item) == InBag ? static_cast<Unit*>(w.taken) : static_cast<Unit*>(w.taken2);
	});
	Bind(sig::UnitStat, +[](Unit* item, int32_t, int32_t) noexcept -> int32_t {
		return IdOf(item) == InTab && WorldOf(item).second ? 200 : 1;
	});
	Bind(sig::UnitClassOf, +[](Unit*, const char*, int32_t) noexcept -> int32_t { return 0; });
	Bind(sig::ItemRecord, +[](uint32_t, int32_t) noexcept -> const uint8_t* {
		static std::array<uint8_t, 0x100> record = [] {
			std::array<uint8_t, 0x100> r {};
			const uint32_t code = aff::Code("irra");
			std::memcpy(r.data() + 0x80, &code, sizeof code);
			return r;
		}();
		return record.data();
	});
	Bind(sig::ClientFindUnit, +[](uint32_t, int32_t) noexcept -> void* { return nullptr; });
	Bind(sig::PlayerClient, +[](Unit*) noexcept -> void* { return nullptr; });
	Bind(sig::SoundPacket, +[](Unit*, void*) noexcept {});

	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](Context, D2RL::Threads::Callback callback, void* user) noexcept {
		work.emplace_back(callback, user);
		return D2RL::Threads::Result::Success;
	};
	D2RL::NetworkService network {};
	network.getPeerPlayer = [](Context, net::ChannelHandle, net::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = peer + 10;
		return net::Result::Success;
	};
	network.sendToClient = [](Context, net::ChannelHandle, net::PeerHandle peer, uint16_t message, const void* data, uint32_t size) noexcept {
		if (message == AckGuestLock) acknowledged = peer;
		if (message == Offer && size == sizeof offered && peer == 12) std::memcpy(&offered, data, size);
		return net::Result::Success;
	};
	D2RL::InventoryService inventory {};
	inventory.forEachInventoryItem = [](Context, D2RL::PlayerHandle, const inv::ItemFilter*, inv::ItemCallback, void*) noexcept {
		return inv::Result::Success;
	};
	inventory.getCursorItem = [](Context, D2RL::PlayerHandle player, D2RL::ItemHandle*) noexcept {
		asked = player;  // the first thing the stacking asks
		return inv::Result::Busy;
	};
	D2RL::ItemService items {};
	g_network = &network;
	g_threads = &threads;
	impl::inventoryService = &inventory;
	impl::itemService = &items;
	impl::enabled = true;

	// Peers 11 and 12 are the guests of game 1 and 2: clients 5 and 6, players 21 and 22. Only the second one locks.
	Say(11, SetGuestLock, uint64_t {2});
	Say(12, SetGuestLock, uint64_t {3});
	Update();
	Check(acknowledged == 12, "the server answers both padlocks");
	Check(!Runs(ToStash, 6, 22), "the second game's guest: a locked charm stays");
	Check(Runs(ToStash, 5, 21), "the first game's guest, unlocked: the item with the same id goes");
	Check(!GuestMoveAllowed(22, InBag, d2r::CharmFirstRow), "nor does a hotkey move the locked charm");

	Check(!Runs(FromTab, 6, 22), "a big stack in the second game is not left to D2R");
	Update();
	Check(withdrawn == std::vector {std::pair {D2RL::PlayerHandle {22}, int32_t {200}}}, "its guest gets a part of it");
	Check(Runs(FromTab, 5, 21), "the first game's small stack with the same id is left to D2R");

	Say(12, Arm, Click {1, 3, InStock, StockClass, 5, 2});
	Check(Runs(FromStock, 6, 22, true) && offered.key.ticket != 0 && offered.accepted == 2, "the second game's stack tab take is counted");
	Reply reply {};
	reply.challenge = offered.key;
	reply.arrivals.Add(Taken);
	reply.arrivals.Add(Taken2);
	asked = 0;
	Say(12, Confirm, reply);
	Update();
	Check(asked == 22, "and stacked for the guest who took it");

	// The loader drops the queued work and tells nobody
	Say(11, SetGuestLock, uint64_t {5});
	work.clear();
	acknowledged = 0;
	Say(11, SetGuestLock, uint64_t {5});
	Check(work.empty(), "a waiting padlock is not queued twice");
	for (auto& p : g_pending) p.queued -= LostAfter + 1;
	Say(11, SetGuestLock, uint64_t {5});
	Update();
	Check(acknowledged == 11, "a dropped one is queued again");

	bool all = true;
	for (net::PeerHandle peer = 31; peer < 31 + 20; ++peer) {
		acknowledged = 0;
		Say(peer, SetGuestLock, uint64_t {3});
		Update();
		all = all && acknowledged == peer;
	}
	Check(all, "twenty guests more have a padlock too");

	// The same client id in two games names nobody
	World::Put(first.client.data(), 0, uint32_t {6});
	Check(Runs(ToStash, 6, 22), "a client id of two games is left to D2R");
	World::Put(first.client.data(), 0, uint32_t {5});

	// A host with a local player in this process: its guests' session is its own again, and there is none after the game
	const D2RL::Lifecycle::GameplayEvent ready {.kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, .playerId = 1, .sessionGeneration = 3};
	g_network = nullptr;
	g_channel = net::InvalidChannelHandle;
	OnPlayerReady(nullptr, &ready, nullptr);
	Check(HostSession() == 3, "with a local player: its session");
	OnGameLeft(nullptr, nullptr, nullptr);
	Check(HostSession() == 0, "after its game: none");
	return 0;
}
