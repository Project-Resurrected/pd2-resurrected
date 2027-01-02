// Two hosted games in one process whose guests have the same unit ids (#4166): a credit, a stack split and Lucion's waves
// reach the guest of the right game, and the local player's ready event changes nothing for the guests of the other game.
#include "../core-rules/socket_rules.cpp"

#include "two_games.h"

#include <string>

namespace {

using namespace d2r::rva;
using two_games::TestGame;
using two_games::TestUnit;
using Context = const D2RL::PluginContext*;
namespace items = D2RL::Items;
namespace inv = D2RL::Inventory;
constexpr uint32_t LocalId = 1, GuestId = 2, ItemId = 5;

struct World {
	TestGame& game;
	uint16_t id;
	bool live = false;
	uint64_t clients[2][ClientNext / 8 + 1] {};
	uint64_t itemData[0x20] {};
	TestUnit local, guest, item;
	World(TestGame& g, uint16_t i) : game(g), id(i), local {g, 0, LocalId}, guest {g, 0, GuestId}, item {g, 4, ItemId} {}
	template <class T>
	void Put(size_t at, T value) { std::memcpy(game.bytes.data() + at, &value, sizeof(value)); }
	// The game is made at the same address with the same id: a guest that carries one stack of this class, with or
	// without the local player
	void Start(uint32_t itemClass, bool hasLocal) {
		game.Recreate();
		live = true;
		Put(GameIdField, id);
		const uint32_t guestClient = 5 + id, localClient = 0;
		const void* none = nullptr;
		const void* second = clients[1];
		std::memcpy(clients[0], &guestClient, 4);
		std::memcpy(clients[0] + ClientNext / 8, hasLocal ? &second : &none, 8);
		std::memcpy(clients[1], &localClient, 4);
		std::memcpy(clients[1] + ClientNext / 8, &none, 8);
		Put(GameClients, static_cast<void*>(clients[0]));
		item.Put(UnitClassId, itemClass);
		item.Put(UnitData, static_cast<void*>(itemData));
		const void* inventory = &guest;
		std::memcpy(itemData + 0xa0 / 8, &inventory, 8);
	}
};
World one {two_games::first, 1}, two {two_games::second, 2};
World* const worlds[] {&one, &two};

struct Guest {
	net::PeerHandle peer;
	D2RL::PlayerHandle player;
	uint32_t itemClass;
	bool connected = true, loaded = true, carries = true;
};
std::vector<Guest> guests;
auto Find(net::PeerHandle peer) -> Guest* {
	for (auto& g : guests) if (g.peer == peer) return &g;
	return nullptr;
}

std::vector<std::pair<D2RL::Threads::Callback, void*>> jobs;
std::vector<std::pair<net::PeerHandle, credit::Credit>> credits;
std::vector<net::PeerHandle> waves;
std::vector<D2RL::PlayerHandle> splits;
int drawn = 0, asked = 0;

void RunJobs() {
	for (const auto& [call, user] : std::exchange(jobs, {})) call(nullptr, user);
}

// The guest's core-rules connects: its challenge token, then its unit id
void Join(Guest guest, uint8_t token) {
	guests.push_back(guest);
	const credit::Hello hello {{token}};
	OnHostMessage(nullptr, g_channel, guest.peer, credit::HelloMessage, &hello, sizeof(hello), nullptr);
	OnHostMessage(nullptr, g_channel, guest.peer, MessagePlayerId, &GuestId, sizeof(GuestId), nullptr);
	RunJobs();
}

// Who gets a credit for the guest of this game: 0 nobody
auto CreditFor(World& world) -> net::PeerHandle {
	credits.clear();
	uint32_t ids[16];
	const int count = RemotePlayerIds(world.game, ids);
	for (int i = 0; i < count; ++i) CreditRemotePlayer(world.game, ids[i], "clear:dclone", 1);
	g_creditHost.Due(1, [](uint64_t peer, const credit::Credit& c) { credits.emplace_back(peer, c); });
	for (const auto& [peer, c] : credits) g_creditHost.Acked(peer, {c.game, c.seq, 0});
	return credits.size() == 1 ? credits[0].first : 0;
}

auto WavesOf(World& world) -> std::vector<net::PeerHandle> {
	waves.clear();
	pd2::lucion::Cast cast {1, 9, 100, 100, 1, pd2::lucion::Wave::Slow, 64, 0};
	pd2::lucion::deliver(world.game, cast);
	return waves;
}

// The handle that a Cube press of this game's guest uses: 0 none
auto HandleFor(World& world) -> D2RL::PlayerHandle {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	return RemotePlayerHandle(nullptr, world.game, GuestId, &player) ? player : 0;
}

auto SplitFor(Unit* player) -> std::vector<D2RL::PlayerHandle> {
	splits.clear();
	QueueStackSplit(player, ItemId, 1);
	RunJobs();
	return splits;
}

void LocalReady() {
	const D2RL::Lifecycle::GameplayEvent ready {.kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, .playerId = LocalId};
	KeepLocalPlayer(nullptr, &ready, nullptr);
	RunJobs();
}

}  // namespace

// The parts of core-rules that the guest tables do not reach
namespace pd2::persistence {
auto ChallengeFactsOn() noexcept -> bool { return false; }
void RecordChallengeFact(ProgressMode, const char*, uint64_t) noexcept {}
}  // namespace pd2::persistence
namespace pd2::playtime {
auto RequestReplicaBinding(const D2RL::PluginContext*) noexcept -> bool { return false; }
void ReceiveReplicaBinding(const lan::TimeBinding&) noexcept {}
}  // namespace pd2::playtime
namespace pd2::lan {
void RequestChat(const D2RL::PluginContext*, uint64_t, uint64_t, const char*, uint32_t) noexcept {}
void OfferPresentation(const D2RL::PluginContext*, uint64_t, uint64_t, const char*, uint32_t) noexcept {}
void PeerLeft(uint64_t) noexcept {}
void PresentHost(std::string_view) noexcept {}
}  // namespace pd2::lan
namespace pd2::presentation::link {
auto Session() noexcept -> HostSession& { static HostSession session; return session; }
auto Hosting() noexcept -> bool { return false; }
void HostGame(std::string_view) noexcept {}
void GuestGame(std::string_view) noexcept {}
void GuestLeft() noexcept {}
auto TakePresentation(char*, size_t) noexcept -> size_t { return 0; }
void Relayed(const Relay&) noexcept {}
}  // namespace pd2::presentation::link
void pd2::lucion::draw(const Cast&) noexcept { ++drawn; }
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return true; }

int main() {
	two_games::Bind(d2r::sig::GameKey, +[](uint16_t id) noexcept -> uint64_t { return id; });
	two_games::Bind(d2r::sig::GameById, +[](uint64_t key) noexcept -> d2r::Game* {
		return (key == 1 || key == 2) && worlds[key - 1]->live ? static_cast<d2r::Game*>(worlds[key - 1]->game) : nullptr;
	});
	two_games::Bind(d2r::sig::GameCounter, &two_games::Counter);
	two_games::Bind(d2r::sig::ClientUnit, +[](void* client, int32_t) noexcept -> Unit* {
		for (auto* world : worlds) {
			if (client == world->clients[0]) return world->guest;
			if (client == world->clients[1]) return world->local;
		}
		return nullptr;
	});
	two_games::Bind(d2r::sig::FindUnit, +[](d2r::Game* game, int32_t type, uint32_t id) noexcept -> Unit* {
		for (auto* world : worlds) {
			if (static_cast<d2r::Game*>(world->game) != game) continue;
			if (type == 4 && id == ItemId) return world->item;
			if (type == 0 && id == GuestId) return world->guest;
		}
		return nullptr;
	});
	two_games::Bind(d2r::sig::UnitInventory, +[](Unit* unit, const char*, int32_t) noexcept -> void* { return unit; });
	two_games::Bind(d2r::sig::LocalPlayerSlot, +[]() noexcept -> uint32_t { return 0; });
	two_games::Bind(d2r::sig::ClientPlayer, +[](uint32_t) noexcept -> Unit* { return two.local; });

	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](Context, D2RL::Threads::Callback call, void* user) noexcept {
		jobs.emplace_back(call, user);
		return D2RL::Threads::Result::Success;
	};
	threads.runOnUiThread = threads.runOnGameThread;
	D2RL::NetworkService network {};
	network.connectToHost = [](Context, net::ChannelHandle) noexcept { return net::Result::Success; };
	network.sendToClient = [](Context, net::ChannelHandle, net::PeerHandle peer, uint16_t id, const void*, uint32_t) noexcept {
		const auto* guest = Find(peer);
		if (!guest || !guest->connected) return net::Result::StaleHandle;
		if (id == pd2::lucion::Message) waves.push_back(peer);
		return net::Result::Success;
	};
	network.getPeerPlayer = [](Context, net::ChannelHandle, net::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		++asked;
		const auto* guest = Find(peer);
		if (!guest || !guest->connected || !guest->loaded) return net::Result::NotConnected;
		*player = guest->player;
		return net::Result::Success;
	};
	D2RL::InventoryService inventory {};
	inventory.getLocalPlayer = [](Context, D2RL::PlayerHandle* player) noexcept { *player = 900; return inv::Result::Success; };
	inventory.getCursorItem = [](Context, D2RL::PlayerHandle player, D2RL::ItemHandle* item) noexcept { *item = player; return inv::Result::Success; };
	inventory.forEachInventoryItem = [](Context context, D2RL::PlayerHandle player, const inv::ItemFilter*, inv::ItemCallback call, void* user) noexcept {
		for (const auto& guest : guests) {
			if (guest.player != player || !guest.carries) continue;
			items::ItemInfo info {.structSize = items::ItemInfoSize};
			info.runtimeId = ItemId;
			info.classId = guest.itemClass;
			info.handle = player;
			call(context, &info, user);
		}
		return inv::Result::Success;
	};
	D2RL::ItemService itemService {};
	itemService.getItemInfo = [](Context, D2RL::ItemHandle item, items::ItemInfo* info) noexcept {
		info->handle = item;
		info->runtimeId = ItemId;
		info->quantity = 20;
		info->container = items::ItemContainer::Inventory;
		return items::Result::Success;
	};
	// The native item behind a handle is the one of its player's game
	itemService.editNativeItem = [](Context context, D2RL::ItemHandle item, items::NativeItemEditCallback call, void* user) noexcept {
		for (const auto& guest : guests) {
			if (guest.player != item) continue;
			call(context, static_cast<Unit*>((guest.itemClass == 20 ? one : two).item), user);
			return items::Result::Success;
		}
		return items::Result::StaleHandle;
	};
	itemService.executeTransaction = [](Context, const items::Transaction* transaction, items::TransactionResult*) noexcept {
		splits.push_back(transaction->player);
		return items::Result::Success;
	};
	g_threads = &threads;
	g_network = &network;
	g_inventory = &inventory;
	g_items = &itemService;
	g_channel = 1;
	g_tracksLocalPlayer = true;
	g_creditHost.Reset(0xfeed);

	int failures = 0;
	const auto check = [&](bool ok, const char* name) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
		failures += ok ? 0 : 1;
	};
	using Peers = std::vector<net::PeerHandle>;
	using Players = std::vector<D2RL::PlayerHandle>;

	// One game with the local player and a guest, as on every TCP/IP host
	two.Start(30, true);
	LocalReady();
	Join({12, 102, 30}, 2);
	check(CreditFor(two) == 12, "one game: the guest gets its credit");
	check(SplitFor(two.guest) == Players {102}, "one game: its stack is split");
	check(SplitFor(two.local) == Players {900}, "one game: the local player's stack is split");
	check(WavesOf(two) == Peers {12} && jobs.size() == 1, "one game: the wave is sent to the guest and drawn here");
	check(asked == 1, "one game: only the split asks for the guest's player");
	check(HandleFor(two) == 102, "one game: a Cube press gets the guest's handle");
	Join({14, 104, 20}, 4);  // it names the same unit, but the item behind its handle is another one
	check(HandleFor(two) == 102, "one game: a second peer with that unit id gets nothing");
	RunJobs();

	// A second game without the local player. Its guest has the same unit id and the same item id.
	one.Start(20, false);
	Join({11, 101, 20, true, false}, 1);
	check(CreditFor(one) == 0 && CreditFor(two) == 12, "a guest that still loads gets nothing that is another's");
	Find(11)->loaded = true;
	RetryPlaces(nullptr);
	RunJobs();
	check(CreditFor(one) == 11 && CreditFor(two) == 12, "each game's credit goes to its own guest");
	check(SplitFor(one.guest) == Players {101} && SplitFor(two.guest) == Players {102} && SplitFor(two.local) == Players {900}, "each player's own stack is split");
	check(HandleFor(one) == 101 && HandleFor(two) == 102, "equal unit and item ids: each Cube press gets the handle of its own game");
	Find(11)->carries = false;
	check(HandleFor(one) == 0 && HandleFor(two) == 102, "a handle that nothing proves is not given");
	Find(11)->carries = true;
	check(WavesOf(one) == Peers {11} && jobs.empty(), "a wave in the other game is sent to its guest and not drawn here");
	check(WavesOf(two) == Peers {12} && jobs.size() == 1, "a wave in the local player's game is not sent to the other guest");
	RunJobs();

	// A guest's unacknowledged credit, and the local player makes a new game: the other game's guest keeps all of it
	CreditRemotePlayer(one.game, GuestId, "clear:dclone", 1);
	Find(12)->connected = false;
	two.Start(40, true);
	LocalReady();
	check(g_creditHost.Unacknowledged() == 1, "the local player's new game keeps the other guest's credit");
	CreditFor(one);  // both are sent and acknowledged
	check(CreditFor(two) == 0, "the guest of the ended game is gone, and its id names nobody in the new one");
	check(WavesOf(one) == Peers {11}, "the other game's guest is still known");
	Join({13, 103, 40}, 3);
	check(CreditFor(two) == 13 && CreditFor(one) == 11, "a guest of the new game joins");

	// Nobody plays on this machine
	two.live = false;
	Find(13)->connected = false;
	g_localId = 0xffffffffu;
	check(WavesOf(one) == Peers {11} && CreditFor(one) == 11, "without a local player the guests are served");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
