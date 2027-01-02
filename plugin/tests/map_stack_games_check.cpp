// A guest opens a map from a stack on a server with two games and no local player (#4173). The guests' units and stacks have the
// same ids in both games. Runs map_events.cpp and maps/event_players.cpp through the use of the item, from the first hello.
#include "../core-events/maps/event_players.cpp"
#include "../core-events/map_events.cpp"
#include "two_games.h"

#include <utility>
#include <vector>

// Parts of the map events that are not reached here
namespace native_unique {
void VoidRoom(Game*, void*, int32_t) noexcept {}
void ZharRoom(Game*, void*, int32_t) noexcept {}
auto WarlordArenaRoom(Game*, void*, int32_t) noexcept -> bool { return false; }
}  // namespace native_unique
namespace native_dungeon {
void PopulateRoom(Game*, void*, int32_t) noexcept {}
}
namespace native_map {
auto NativeMapLevel(Game*) noexcept -> int32_t { return 0; }
auto NativeMapTier(int32_t) noexcept -> int32_t { return 0; }
}  // namespace native_map
namespace altar {
void Host(Peer, uint16_t, const void*, uint32_t) noexcept {}
void Client(uint16_t, const void*, uint32_t) noexcept {}
}  // namespace altar
namespace entrance_look {
void Joined(uint64_t) noexcept {}
void Received(const void*, uint32_t) noexcept {}
void Reset() noexcept {}
}  // namespace entrance_look
auto RathmaRoom(Game*, void*, int32_t) noexcept -> bool { return false; }
void TempleRoom(Game*, void*, int32_t) noexcept {}
auto SetLevelDarkness(Game*, int32_t, bool) noexcept -> bool { return false; }
void SetDarkness(Game*, Unit*, bool) noexcept {}
auto OperateSacrificeAltar(Game*, Unit*) noexcept -> int32_t { return 0; }
auto OpenEventPortal(Game*, void*, int32_t, int32_t, int32_t) noexcept -> Unit* { return nullptr; }
void KillQuietly(Game*, Unit*) noexcept {}
void PlayLevelSound(Game*, int32_t, int32_t) noexcept {}

namespace {

using two_games::Bind, two_games::Check, two_games::TestGame, two_games::TestUnit;
using Context = const D2RL::PluginContext*;

// One player with a stack of maps. Ids are the game's, handles and addresses the process's.
struct Guest {
	TestGame& game;
	D2RL::PlayerHandle handle;
	TestUnit unit, stack, piece;
	std::array<uint8_t, 0x100> stackData {};
	bool split = false;  // one map lies beside the stack
	int opened = 0;
	Guest(TestGame& in, D2RL::PlayerHandle player, uint32_t unitId, uint32_t stackId)
	    : game(in), handle(player), unit(in, 0, unitId), stack(in, UnitItem, stackId), piece(in, UnitItem, 900) {
		void* inventory = this;
		std::memcpy(stackData.data() + 0xa0, &inventory, sizeof inventory);
		stack.Put(d2r::rva::UnitData, stackData.data());
	}
	auto StackHandle() const -> D2RL::ItemHandle { return handle * 10; }
	auto PieceHandle() const -> D2RL::ItemHandle { return handle * 10 + 1; }
};
std::vector<Guest*> guests;
std::vector<std::pair<D2RL::Threads::Callback, void*>> work;
bool secondLive = true;

void Update() {
	for (const auto& [callback, user] : std::exchange(work, {})) callback(nullptr, user);
}

void Hello(D2RL::Network::PeerHandle peer) {
	const uint8_t hello = 1;
	event_players::OnHello(nullptr, 1, peer, event_players::Hello, &hello, sizeof hello, nullptr);
}

// The client's message "use this item", as the server gets it
void Use(Guest& guest) {
	uint8_t packet[UsePacketSize] {};
	const auto id = At<uint32_t>(static_cast<Unit*>(guest.stack), d2r::rva::UnitIdField);
	std::memcpy(packet + 10, &id, sizeof id);
	packet[0xe] = PacketInventory;
	OnUseItem(guest.game, guest.unit, packet, 0);
}

auto Opened() -> std::vector<int> {
	std::vector<int> all;
	for (Guest* guest : guests) all.push_back(std::exchange(guest->opened, 0));
	return all;
}

auto Find(Game* game, int32_t type, int32_t id) noexcept -> Unit* {
	for (Guest* guest : guests) {
		if (static_cast<Game*>(guest->game) != game) continue;
		for (TestUnit* unit : {&guest->unit, &guest->stack, &guest->piece}) {
			if (unit == &guest->piece && !guest->split) continue;
			Unit* native = *unit;
			if (At<int32_t>(native, d2r::rva::UnitType) == type && At<int32_t>(native, d2r::rva::UnitIdField) == id) return native;
		}
	}
	return nullptr;
}

}  // namespace

int main() {
	namespace sig = d2r::sig;
	const uint16_t ids[] = {1, 2};
	std::memcpy(two_games::first.bytes.data() + d2r::rva::GameIdField, &ids[0], sizeof(uint16_t));
	std::memcpy(two_games::second.bytes.data() + d2r::rva::GameIdField, &ids[1], sizeof(uint16_t));
	Bind(sig::GameKey, +[](uint16_t id) noexcept -> uint64_t { return id; });
	Bind(sig::GameById, +[](uint64_t key) noexcept -> Game* {
		return key == 1 ? static_cast<Game*>(two_games::first) : key == 2 && secondLive ? static_cast<Game*>(two_games::second) : nullptr;
	});
	Bind(sig::GameCounter, two_games::Counter);
	Bind(sig::FindUnit, Find);
	Bind(sig::ItemIsType, +[](Unit*, int32_t type) noexcept -> int32_t { return type == MapItemType; });
	Bind(sig::ItemQuality, +[](Unit*) noexcept -> int32_t { return 2; });
	Bind(sig::UnitStat, +[](Unit*, int32_t stat, int32_t) noexcept -> int32_t { return stat == d2r::rva::StatQuantity ? 5 : 0; });
	Bind(sig::UnitStatEntries, +[](Unit*, uint32_t, pd2::mapstack::Entry*, int32_t) noexcept -> int32_t { return 0; });
	Bind(sig::SetUnitStat, +[](Unit*, int32_t, int32_t, int32_t) noexcept {});
	Bind(sig::UnitInventory, +[](Unit* unit, const char*, int32_t) noexcept -> void* {
		for (Guest* guest : guests)
			if (static_cast<Unit*>(guest->unit) == unit) return guest;
		return nullptr;
	});
	g_useOriginal = [](Game* game, Unit* player, uint8_t*, char) noexcept {
		for (Guest* guest : guests) {
			if (static_cast<Game*>(guest->game) != game || static_cast<Unit*>(guest->unit) != player || !guest->split) continue;
			guest->split = false;  // D2R opens the map and takes it
			++guest->opened;
		}
	};

	D2RL::InventoryService inventory {};
	inventory.getLocalPlayer = [](Context, D2RL::PlayerHandle* player) noexcept {
		*player = 20;
		return D2RL::Inventory::Result::Success;
	};
	inventory.forEachInventoryItem = [](Context, D2RL::PlayerHandle player, const D2RL::Inventory::ItemFilter*,
	                                    D2RL::Inventory::ItemCallback callback, void* user) noexcept {
		for (Guest* guest : guests) {
			if (guest->handle != player) continue;
			const items::ItemInfo stack {.structSize = items::ItemInfoSize, .handle = guest->StackHandle(),
			                             .runtimeId = At<uint32_t>(static_cast<Unit*>(guest->stack), d2r::rva::UnitIdField)};
			callback(nullptr, &stack, user);
		}
		return D2RL::Inventory::Result::Success;
	};
	D2RL::ItemService itemService {};
	itemService.editNativeItem = [](Context, D2RL::ItemHandle item, items::NativeItemEditCallback callback, void* user) noexcept {
		for (Guest* guest : guests) {
			if (guest->StackHandle() != item) continue;
			callback(nullptr, static_cast<Unit*>(guest->stack), user);
			return items::Result::Success;
		}
		return items::Result::StaleHandle;
	};
	itemService.executeTransaction = [](Context, const items::Transaction* transaction, items::TransactionResult*) noexcept {
		for (Guest* guest : guests) {
			if (guest->handle != transaction->player || guest->StackHandle() != transaction->inputs[0].item) continue;
			guest->split = true;
			transaction->outputItems[0] = guest->PieceHandle();
			return items::Result::Success;
		}
		return items::Result::InvalidArgument;
	};
	itemService.getItemInfo = [](Context, D2RL::ItemHandle, items::ItemInfo* info) noexcept {
		info->runtimeId = 900;
		return items::Result::Success;
	};
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](Context, D2RL::Threads::Callback callback, void* user) noexcept {
		work.emplace_back(callback, user);
		return D2RL::Threads::Result::Success;
	};
	threads.runOnUiThread = [](Context, D2RL::Threads::Callback, void*) noexcept { return D2RL::Threads::Result::Success; };
	D2RL::NetworkService network {};
	network.sendToClient = [](Context, D2RL::Network::ChannelHandle, D2RL::Network::PeerHandle, uint16_t, const void*, uint32_t) noexcept {
		return D2RL::Network::Result::Success;
	};
	network.getChannelInfo = [](Context, D2RL::Network::ChannelHandle, D2RL::Network::ChannelInfo*) noexcept {
		return D2RL::Network::Result::NotConnected;
	};
	network.getPeerPlayer = [](Context, D2RL::Network::ChannelHandle, D2RL::Network::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = peer;  // the check's peers have their player's number
		return D2RL::Network::Result::Success;
	};
	g_inventory = event_players::g_inventory = &inventory;
	g_threads = event_players::g_threads = &threads;
	event_players::g_network = &network;
	g_items = &itemService;

	// No local player. Both guests are unit 7 of their game and have a stack with id 50.
	Guest a {two_games::first, 21, 7, 50}, b {two_games::second, 22, 7, 50};
	guests = {&a, &b};
	Hello(21);
	Hello(22);
	Use(b);
	Update();
	Check(Opened() == std::vector {0, 1}, "the second game's guest opens a map from their own stack");
	Use(a);
	Use(b);
	Update();
	Check(Opened() == std::vector {1, 1}, "both open one in the same update");
	Use(b);
	Use(b);
	Update();
	Check(Opened() == std::vector {0, 1}, "two uses in one update of a game open one map");

	// The loader drops the queued work and tells nobody
	Use(b);
	work.clear();
	two_games::second.Frame(5);
	Use(b);
	Update();
	Check(Opened() == std::vector {0, 0}, "a use that still waits is not overtaken");
	two_games::second.Frame(40);
	Use(b);
	Update();
	Check(Opened() == std::vector {0, 1}, "a dropped use does not block the game's stacks for good");

	// A host with a local player and one guest in one game: as before, and the two share one use per update
	secondLive = false;
	const D2RL::Lifecycle::GameplayEvent ready {.kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, .playerId = 1, .sessionGeneration = 3};
	event_players::OnSession(nullptr, &ready, nullptr);
	Guest host {two_games::first, 20, 1, 60}, guest {two_games::first, 23, 2, 61};
	guests = {&host, &guest};
	Use(guest);
	Update();
	Check(Opened() == std::vector {0, 0}, "a guest without a hello has no stacks");
	Hello(23);
	Use(host);
	Update();
	Use(guest);
	Update();
	Check(Opened() == std::vector {1, 1}, "the host and the guest open maps from their stacks");
	Use(host);
	Use(guest);
	Update();
	Check(Opened() == std::vector {1, 0}, "the host's use comes first, the guest's in the same update is refused");
	return 0;
}
