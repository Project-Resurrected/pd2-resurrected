// The Sacrifice Altar on a server with two games and no local player (#4173). The guests' units and amulets have the same ids in
// both games. Runs altar_panel.cpp and maps/event_players.cpp from the first hello to the roll.
#include "../core-events/maps/event_players.cpp"
#include "../core-events/altar_panel.cpp"
#include "two_games.h"

#include <utility>
#include <vector>

namespace entrance_look {
void Joined(uint64_t) noexcept {}
void Received(const void*, uint32_t) noexcept {}
void Reset() noexcept {}
}  // namespace entrance_look

namespace {

using two_games::Bind, two_games::Check, two_games::TestGame, two_games::TestUnit;
using Context = const D2RL::PluginContext*;
using D2RL::Network::PeerHandle;

// One player with an amulet. Ids are the game's, handles and addresses the process's. The check's peers have their player's number.
struct Guest {
	TestGame& game;
	D2RL::PlayerHandle handle;
	TestUnit unit, amulet;
	std::array<uint8_t, 0x100> itemData {};
	bool onPage = false;  // the amulet: on the altar's page, or in the inventory
	uint64_t ticket = 0;  // the altar opened for this player
	int rolls = 0;
	Guest(TestGame& in, D2RL::PlayerHandle player, uint32_t unitId, uint32_t itemId)
	    : game(in), handle(player), unit(in, 0, unitId), amulet(in, 4, itemId) {
		void* inventory = this;
		std::memcpy(itemData.data() + 0xa0, &inventory, sizeof inventory);
		amulet.Put(d2r::rva::UnitData, itemData.data());
	}
	auto Item() const -> D2RL::ItemHandle { return handle * 10; }
	auto ItemId() -> uint32_t { return At<uint32_t>(static_cast<d2r::Unit*>(amulet), d2r::rva::UnitIdField); }
};
std::vector<Guest*> guests;
std::vector<std::pair<D2RL::Threads::Callback, void*>> work, uiWork;

void Update() {
	for (const auto& [callback, user] : std::exchange(work, {})) callback(nullptr, user);
}

void Hello(PeerHandle peer) {
	const uint8_t hello = 1;
	event_players::OnHello(nullptr, 1, peer, event_players::Hello, &hello, sizeof hello, nullptr);
}

void Say(Guest& guest, uint16_t message, uint64_t ticket, uint32_t item) {
	const altar::Command cmd {ticket, item};
	event_players::OnHello(nullptr, 1, guest.handle, message, &cmd, sizeof cmd, nullptr);
}

// The guest uses the altar, puts the amulet in and confirms
void Sacrifice(Guest& guest) {
	guest.ticket = 0;
	OpenAltarPanel(guest.game, guest.unit);
	Update();
	guest.onPage = true;
	Say(guest, altar::Confirm, guest.ticket, guest.ItemId());
	Update();
}

auto Find(d2r::Game* game, int32_t type, uint32_t id) noexcept -> d2r::Unit* {
	for (Guest* guest : guests) {
		if (static_cast<d2r::Game*>(guest->game) != game) continue;
		for (TestUnit* unit : {&guest->unit, &guest->amulet}) {
			d2r::Unit* native = *unit;
			if (At<int32_t>(native, d2r::rva::UnitType) == type && At<uint32_t>(native, d2r::rva::UnitIdField) == id) return native;
		}
	}
	return nullptr;
}

}  // namespace

auto AltarPage() noexcept -> D2RL::Inventory::PageRegistrationHandle { return 1; }
auto AtSacrificeAltar(d2r::Unit*) noexcept -> bool { return true; }
auto BrickAmulet(d2r::Game*, d2r::Unit*, D2RL::PlayerHandle, D2RL::ItemHandle) noexcept -> bool { return false; }
auto Desecrate(d2r::Game* game, d2r::Unit* player, d2r::Unit* amulet) noexcept -> DesecrateResult {
	for (Guest* guest : guests)
		if (static_cast<d2r::Game*>(guest->game) == game && static_cast<d2r::Unit*>(guest->unit) == player &&
		    static_cast<d2r::Unit*>(guest->amulet) == amulet) ++guest->rolls;
	return DesecrateResult::Refused;
}

int main() {
	namespace sig = d2r::sig;
	const uint16_t ids[] = {1, 2};
	std::memcpy(two_games::first.bytes.data() + d2r::rva::GameIdField, &ids[0], sizeof(uint16_t));
	std::memcpy(two_games::second.bytes.data() + d2r::rva::GameIdField, &ids[1], sizeof(uint16_t));
	Bind(sig::GameKey, +[](uint16_t id) noexcept -> uint64_t { return id; });
	Bind(sig::GameById, +[](uint64_t key) noexcept -> d2r::Game* {
		return key == 1 ? static_cast<d2r::Game*>(two_games::first) : key == 2 ? static_cast<d2r::Game*>(two_games::second) : nullptr;
	});
	Bind(sig::FindUnit, Find);
	Bind(sig::UnitInventory, +[](d2r::Unit* unit, const char*, int32_t) noexcept -> void* {
		for (Guest* guest : guests)
			if (static_cast<d2r::Unit*>(guest->unit) == unit) return guest;
		return nullptr;
	});

	D2RL::InventoryService inventory {};
	inventory.getLocalPlayer = [](Context, D2RL::PlayerHandle* player) noexcept {
		*player = 20;
		return inv::Result::Success;
	};
	inventory.getCursorItem = [](Context, D2RL::PlayerHandle, D2RL::ItemHandle*) noexcept { return inv::Result::NotFound; };
	inventory.forEachInventoryItem = [](Context, D2RL::PlayerHandle player, const inv::ItemFilter* filter, inv::ItemCallback callback,
	                                    void* user) noexcept {
		const bool pageOnly = filter->containerMask == items::ContainerBit(items::ItemContainer::CustomPage);
		for (Guest* guest : guests) {
			if (guest->handle != player || (pageOnly && !guest->onPage)) continue;
			const items::ItemInfo amulet {.structSize = items::ItemInfoSize, .handle = guest->Item(), .code = items::MakeItemCode("amu"),
			                              .runtimeId = guest->ItemId()};
			callback(nullptr, &amulet, user);
		}
		return inv::Result::Success;
	};
	D2RL::ItemService itemService {};
	itemService.editNativeItem = [](Context, D2RL::ItemHandle item, items::NativeItemEditCallback callback, void* user) noexcept {
		for (Guest* guest : guests) {
			if (guest->Item() != item) continue;
			callback(nullptr, static_cast<d2r::Unit*>(guest->amulet), user);
			return items::Result::Success;
		}
		return items::Result::StaleHandle;
	};
	itemService.executeExistingItemTransaction = [](Context, const items::ExistingItemTransaction* transaction,
	                                                items::ExistingItemTransactionResult*) noexcept {
		for (Guest* guest : guests) {
			if (guest->handle != transaction->player || guest->Item() != transaction->operations[0].item) continue;
			guest->onPage = false;
			return items::Result::Success;
		}
		return items::Result::InvalidArgument;
	};
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](Context, D2RL::Threads::Callback callback, void* user) noexcept {
		work.emplace_back(callback, user);
		return D2RL::Threads::Result::Success;
	};
	threads.runOnUiThread = [](Context, D2RL::Threads::Callback callback, void* user) noexcept {
		uiWork.emplace_back(callback, user);
		return D2RL::Threads::Result::Success;
	};
	D2RL::NetworkService network {};
	network.sendToClient = [](Context, D2RL::Network::ChannelHandle, PeerHandle peer, uint16_t message, const void* data,
	                          uint32_t size) noexcept {
		for (Guest* guest : guests)
			if (guest->handle == peer && message == altar::Open && size == sizeof guest->ticket) std::memcpy(&guest->ticket, data, size);
		return D2RL::Network::Result::Success;
	};
	network.getChannelInfo = [](Context, D2RL::Network::ChannelHandle, D2RL::Network::ChannelInfo*) noexcept {
		return D2RL::Network::Result::NotConnected;
	};
	network.getPeerPlayer = [](Context, D2RL::Network::ChannelHandle, PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = peer;
		return D2RL::Network::Result::Success;
	};
	D2RL::PanelService panelService {};
	panelService.openPanel = [](Context, panels::RegistrationHandle) noexcept { return panels::Result::Success; };
	g_inventory = event_players::g_inventory = &inventory;
	g_threads = event_players::g_threads = &threads;
	event_players::g_network = &network;
	g_items = &itemService;
	g_panels = &panelService;
	g_panel = 1;

	// No local player. Both guests are unit 7 of their game and wear an amulet with id 50.
	Guest a {two_games::first, 21, 7, 50}, b {two_games::second, 22, 7, 50};
	guests = {&a, &b};
	Hello(21);
	Hello(22);
	Sacrifice(b);
	Check(b.ticket != 0 && a.ticket == 0, "the altar opens for the second game's guest who used it");
	Check(b.rolls == 1 && a.rolls == 0 && !b.onPage, "and takes that guest's amulet");
	Sacrifice(a);
	Check(a.ticket != 0 && a.rolls == 1 && b.rolls == 1, "the first game's guest uses their own altar");
	Say(a, altar::Confirm, b.ticket, 50);
	Update();
	Check(a.rolls == 1 && b.rolls == 1, "nobody can use another guest's ticket");

	// The loader drops the queued work and tells nobody: a full list takes new work again later
	for (size_t i = 0; i < g_jobs.size(); ++i) OpenAltarPanel(b.game, b.unit);
	work.clear();
	for (Job& job : g_jobs) job.queued -= 10'001;
	Sacrifice(b);
	Check(b.ticket != 0 && b.rolls == 2, "dropped work does not close the altar for good");

	// A host with a local player and one guest in one game: as before
	const life::GameplayEvent ready {.kind = life::GameplayEventKind::LocalPlayerReady, .playerId = 1, .sessionGeneration = 3};
	event_players::OnSession(nullptr, &ready, nullptr);
	::OnSession(nullptr, &ready, nullptr);
	Guest host {two_games::first, 20, 1, 60}, guest {two_games::first, 23, 2, 61};
	guests = {&host, &guest};
	Sacrifice(guest);
	Check(guest.ticket == 0 && guest.rolls == 0, "a guest without a hello has no altar");
	guest.onPage = false;
	Hello(23);
	Sacrifice(guest);
	Check(guest.ticket != 0 && guest.rolls == 1 && host.rolls == 0, "the guest's altar opens and takes the amulet");
	uiWork.clear();
	OpenAltarPanel(host.game, host.unit);
	Check(work.empty() && uiWork.size() == 1, "the host's altar opens on this computer, not through the network");
	return 0;
}
