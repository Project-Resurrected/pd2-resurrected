// A guest's inventory, native quick move and shared pages behind the real watch, Route and Merge (#2191).
#include "../core-ui/stash_affinity_parts/cells.cpp"
#include "../core-ui/stash_affinity_parts/stacking.cpp"
#include "../core-ui/stash_affinity_parts/routing.cpp"
#include "../core-ui/stash_affinity_parts/watch.cpp"

namespace stash_tabs {
auto HasPage(uint32_t) noexcept -> bool { return true; }
}

namespace stash_affinity {
namespace detail {
auto CutToStorage(D2RL::PlayerHandle, const items::ItemInfo&, int32_t, int32_t, C) noexcept -> items::Result { return items::Result::Conflict; }
auto SplitHeld(D2RL::PlayerHandle, const items::ItemInfo&, int32_t, bool&) noexcept -> items::Result { return items::Result::Conflict; }
}
}

namespace {
using namespace stash_affinity;
using namespace D2RL;
using Result = Items::Result;
constexpr PlayerHandle Guest = 21;
constexpr net::PeerHandle PeerId = 11;
items::ItemInfo bag, home;
int32_t incoming, stored;
bool failReturn, wrong;
uint32_t feedback;
int failures;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) ++failures;
}

auto Each(const PluginContext* ctx, PlayerHandle player, const Inventory::ItemFilter* filter,
          Inventory::ItemCallback callback, void* user) noexcept -> Inventory::Result {
	if (player == Guest) {
		for (const auto* item : {&bag, &home}) {
			if (item->code && (filter->containerMask & items::ContainerBit(item->container))) callback(ctx, item, user);
		}
	}
	return Inventory::Result::Success;
}

auto Transfer(const PluginContext*, const items::ExistingItemTransaction* tx, items::ExistingItemTransactionResult*) noexcept -> Result {
	wrong |= tx->player != Guest;
	const auto& op = tx->operations[0];
	auto& item = op.item == 1 ? bag : home;
	const auto& to = op.move.destination;
	if (failReturn && op.item == 2 && to.container == C::SharedStash) return Result::Conflict;
	item.container = to.container;
	item.sharedStashPage = to.sharedStashPage;
	item.x = static_cast<int32_t>(to.x);
	item.y = static_cast<int32_t>(to.y);
	return Result::Success;
}

void State(uint8_t tier, uint8_t base) {
	const uint8_t data[] = {0, tier, base};
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, data, sizeof(data), nullptr);
}

void Prepare(uint32_t code, int32_t was, bool fail = false) {
	feedback = 0;
	failReturn = fail;
	incoming = 50;
	stored = was;
	bag = {};
	bag.handle = bag.runtimeId = 1;
	bag.code = code;
	bag.container = C::Inventory;
	home = {};
	if (was) {
		const auto cell = aff::HomeOf(code);
		home.handle = home.runtimeId = 2;
		home.code = code;
		home.container = C::SharedStash;
		home.sharedStashPage = cell.page;
		home.x = cell.column;
		home.y = cell.row;
	}
	UpdatePeers(1);
}

void Deposit(uint32_t code, int32_t was, bool fail = false) {
	Prepare(code, was, fail);
	bag.container = C::SharedStash;
	bag.sharedStashPage = 3;
	UpdatePeers(1);
}

void Direct(uint32_t code, uint32_t page, int32_t x, int32_t was) {
	Prepare(code, was);
	bag.x = x;
	g_viewPage = page;
	SendTabOpen(true);
	Check(SendGuestDeposit(bag.runtimeId, code, x, 0), "Ctrl request sent");
	Check(!feedback && bag.container == C::Inventory, "no predicted move or glow");
	UpdatePeers(1);
	Check(feedback == code, "host confirmed direct deposit");
	feedback = 0;
	UpdatePeers(1);
	Check(!feedback, "watch does not route a direct deposit twice");
}
}

namespace inventory_lock {
auto GuestRowAllowed(D2RL::PlayerHandle player, int32_t row) noexcept -> bool {
	return player == Guest && row < d2r::CharmFirstRow;
}
}

int main() {
	InventoryService inventory {};
	inventory.forEachInventoryItem = Each;
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle*) noexcept { return Inventory::Result::NotFound; };
	g_inventory = &inventory;
	ItemService service {};
	service.executeExistingItemTransaction = Transfer;
	service.editNativeItem = [](const PluginContext*, ItemHandle id, items::NativeItemEditCallback cb, void* out) noexcept {
		if (cb != ReadQuantity) return Result::Conflict;
		*static_cast<int32_t*>(out) = id == 1 ? incoming : stored;
		return Result::Success;
	};
	service.editItem = [](const PluginContext*, PlayerHandle p, ItemHandle id, const items::ItemEdit* edit) noexcept {
		wrong |= p != Guest;
		(id == 1 ? incoming : stored) = static_cast<int32_t>(edit->quantity);
		return Result::Success;
	};
	service.destroyItem = [](const PluginContext*, PlayerHandle p, ItemHandle id, items::SocketedItemPolicy) noexcept {
		wrong |= p != Guest || id != 1;
		incoming = 0;
		bag.code = 0;
		return Result::Success;
	};
	g_items = &service;
	NetworkService network {};
	network.sendToHost = [](const PluginContext*, net::ChannelHandle channel, uint16_t id, const void* data, uint32_t size) noexcept {
		OnHostMessage(nullptr, channel, PeerId, id, data, size, nullptr);
		return net::Result::Success;
	};
	network.getPeerPlayer = [](const PluginContext*, net::ChannelHandle, net::PeerHandle peer, PlayerHandle* player) noexcept {
		*player = peer + 10;
		return net::Result::Success;
	};
	network.sendToClient = [](const PluginContext*, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
	                          const void* data, uint32_t size) noexcept {
		wrong |= peer != PeerId || id != MessageGlow || size != sizeof(feedback);
		std::memcpy(&feedback, data, sizeof(feedback));
		return net::Result::Success;
	};
	g_network = &network;
	ThreadService threads {};
	static Threads::Result queued;
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback, void*) noexcept { return queued; };
	g_threads = &threads;
	for (auto result : {Threads::Result::Unavailable, Threads::Result::Success, Threads::Result::Busy, Threads::Result::Unavailable}) {
		queued = result;
		StartWatch(nullptr, nullptr, nullptr);
		g_connected = true;
		if (result == Threads::Result::Unavailable) continue;
		for (auto page : {aff::MapsPage, aff::BossingPage}) {
			g_viewPage = page;
			Check(!SendGuestDeposit(1, aff::Code("irra"), 0, 0) && !g_received, "connected local click stays off guest transport");
		}
	}
	g_shown = aff::BaseCode(0, 0);
	State(2, 1);
	State(2, 255);
	const uint8_t other[] = {1, 3, 0};
	OnHostMessage(nullptr, g_channel, PeerId + 1, MessageTabOpen, other, sizeof(other), nullptr);
	for (auto code : {aff::Code("irra"), aff::Code("dcbl")}) {
		const auto cell = aff::HomeOf(code);
		Deposit(code, 0);
		Check(bag.sharedStashPage == cell.page && bag.x == cell.column && bag.y == cell.row && feedback == code, "fixed cell");
		Deposit(code, 200);
		Check(stored == 250 && !incoming && home.container == C::SharedStash && feedback == code, "50 returns to 200");
		Deposit(code, 240);
		Check(stored == 255 && incoming == 35 && bag.container == C::Inventory && feedback == code, "partial top-up");
		Deposit(code, 255);
		Check(stored == 255 && incoming == 50 && bag.container == C::Inventory && !feedback, "full cell returns without glow");
		Deposit(code, 200, true);
		Check(stored == 250 && !incoming && home.container == C::Inventory && !feedback, "unpublished sum never flashes");
	}
	const auto map = aff::BaseCode(1, 1);
	Deposit(map, 0);
	Check(bag.sharedStashPage == aff::MapsPage && aff::InMapView(bag.x, bag.y) && feedback == map, "guest selected base");
	Check(!wrong && g_shown == aff::BaseCode(0, 0) && !g_glow && g_peers[1].shown == aff::BaseCode(2, 0), "isolated views");
	g_connected = true;
	OnClientMessage(nullptr, g_channel, MessageGlow, &feedback, sizeof(feedback), nullptr);
	Check(g_glow == GlowMaps && g_mapGlow[1] == 2, "host feedback identifies tab, tier and base");
	State(3, 0);
	UpdatePeers(1);
	Check(bag.sharedStashPage == aff::StoragePage(1) && bag.y == 1, "base switch stores old view");
	g_want = aff::BaseCode(2, 3);
	Direct(aff::Code("irra"), aff::MapsPage, 0, 200);
	Check(stored == 250 && !incoming && home.sharedStashPage == aff::MapsPage, "Maps direct 200 + 50 from 0,0");
	Direct(aff::Code("dcbl"), aff::BossingPage, 2, 200);
	Check(stored == 250 && !incoming && home.sharedStashPage == aff::BossingPage, "Bossing direct 200 + 50 from 2,0");
	g_want = aff::BaseCode(0, 0);
	Direct(aff::Code("m12"), aff::MapsPage, 3, 0);
	Check(bag.sharedStashPage == aff::StoragePage(2) && bag.y == 3, "m12 tier III base 4");
	Direct(aff::Code("m02"), aff::MapsPage, 4, 0);
	Check(bag.sharedStashPage == aff::StoragePage(1) && bag.y == 0 && !wrong, "m02 tier II base 1");
	Prepare(aff::Code("irra"), 200);
	SendGuestDeposit(1, bag.code, 1, 0);
	UpdatePeers(1);
	SendGuestDeposit(2, bag.code, 0, 0);
	UpdatePeers(1);
	bag.y = 4;
	SendGuestDeposit(1, bag.code, 0, 4);
	UpdatePeers(1);
	bag.y = 0;
	SendGuestDeposit(1, bag.code, 0, 0);
	SendTabOpen(false);
	UpdatePeers(1);
	Check(!feedback && stored == 200 && incoming == 50 && bag.container == C::Inventory, "stale cell, ID, lock and close refuse");
	g_viewPage = 0;
	Check(!SendGuestDeposit(1, bag.code, 0, 0), "Personal keeps native routing");
	feedback = 0;
	bag.container = C::Inventory;
	UpdatePeers(1);
	net::ConnectionEvent gone {};
	gone.state = net::ConnectionState::Disconnected;
	gone.peer = PeerId;
	OnConnection(nullptr, &gone, nullptr);
	State(0, 0);
	bag.container = C::SharedStash;
	bag.sharedStashPage = 3;
	UpdatePeers(1);
	Check(!feedback && bag.sharedStashPage == 3, "reused handle discards the previous backpack snapshot");
	return failures ? 1 : 0;
}
