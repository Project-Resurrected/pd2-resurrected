// The closed padlock and our own stash and Cube moves (#3741): in the charm rows only charms stay put, as for D2R's own clicks
// since #2181. The real hotkey move runs against the real lock, for the local player and for a TCP/IP guest on the host.
#define _CRT_SECURE_NO_WARNINGS
#define g_part g_lockPart
#include "../core-ui/inventory_lock.cpp"
#undef g_part
#include "../core-ui/hotkeys.cpp"

#include <cstdio>

// The other parts these two files call; none of them decides whether an item is locked
namespace stash_affinity {
auto ViewPage() noexcept -> uint32_t { return 0; }
auto WantedBase() noexcept -> uint32_t { return 0; }
auto Resend(uint32_t) noexcept -> bool { return false; }
auto StackOnto(uint32_t, uint32_t) noexcept -> bool { return false; }
auto StackCount(D2RL::ItemHandle) noexcept -> int32_t { return 1; }
auto CutToCube(D2RL::PlayerHandle, const D2RL::Items::ItemInfo&, int32_t, int32_t) noexcept -> D2RL::Items::Result { return D2RL::Items::Result::Conflict; }
auto TakeOut(uint32_t) noexcept -> bool { return false; }
void RefreshGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
void WithdrawGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
auto StackGuest(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept -> bool { return false; }
auto RefuseGuestPut(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept -> bool { return false; }
auto RefuseGuestDeposit(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept -> bool { return false; }
auto SendGuestDeposit(uint32_t, uint32_t, int32_t, int32_t) noexcept -> bool { return false; }
}
uint64_t stash_tabs::OrdinaryView(bool, uint32_t) noexcept { return 0; }
uint64_t stash_tabs::StockView() noexcept { return 0; }
bool guest_stash::Resolve(uint64_t) noexcept { return false; }
void guest_stash::TryMove(void*, uint64_t, void*, Container) noexcept {}
bool guest_stash::StartWithdrawal(void*, uint64_t, void*, Container, bool) noexcept { return false; }
bool guest_stash::Selected(Container, uint32_t&) noexcept { return false; }
namespace hotkeys::guest_identify {
bool Install(const D2RL::PluginContext*) noexcept { return false; }
std::optional<Decision> Activate(const D2RL::PluginContext*, const D2RL::ThreadService*, const D2RL::InventoryService*, const ItemInteractionEvent&,
                                 const items::ItemInfo&) noexcept {
	return {};
}
}
namespace hotkeys::binds {
bool Install(const D2RL::PluginContext*, const D2RL::ThreadService*) noexcept { return false; }
ConnectionId CurrentGuest() noexcept { return {}; }
bool Send(const items::ItemInfo&) noexcept { return false; }
bool Send(const items::ItemInfo&, ConnectionId) noexcept { return false; }
}

namespace {

namespace items = D2RL::Items;
using C = items::ItemContainer;
constexpr D2RL::PlayerHandle Player = 21;
constexpr uint32_t ItemId = 77;
D2RL::Items::ItemInfo item {};
alignas(8) uint8_t game[0x400] {}, unit[0x40] {};
bool charm = false, found = true;
int moves = 0, failures = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

// One move of an item with its top row at y: true when it left the inventory
auto Moves(hotkeys::Act act, bool isCharm, int32_t y) -> bool {
	charm = isCharm;
	item.y = y;
	moves = 0;
	hotkeys::Run({act, Player, item.code, ItemId, C::Inventory, 0});
	return moves == 1;
}

auto GuestMoves(bool isCharm, int32_t y) -> bool {
	charm = isCharm;
	item.y = y;
	moves = 0;
	hotkeys::binds::Execute(Player, {.session = 1, .serial = 1, .id = ItemId, .code = item.code, .from = C::Inventory, .x = 0, .y = y, .quantity = 1});
	return moves == 1;
}

}  // namespace

int main() {
	using namespace D2RL;
	using hotkeys::Act;
	const uint16_t id = 1;
	std::memcpy(game + d2r::rva::GameIdField, &id, sizeof(id));
	Bind(d2r::sig::GameKey, +[](uint16_t n) noexcept -> uint64_t { return n; });
	Bind(d2r::sig::GameById, +[](uint64_t key) noexcept -> d2r::Game* { return key == 1 ? reinterpret_cast<d2r::Game*>(game) : nullptr; });
	Bind(d2r::sig::FindUnit, +[](d2r::Game*, int32_t type, uint32_t n) noexcept -> d2r::Unit* {
		return found && type == 4 && n == ItemId ? reinterpret_cast<d2r::Unit*>(unit) : nullptr;
	});
	Bind(d2r::sig::ItemIsType, +[](d2r::Unit*, int32_t type) noexcept -> int32_t { return charm && type == d2r::rva::ItemTypeCharm; });

	InventoryService inventory {};
	inventory.forEachInventoryItem = [](const PluginContext* context, PlayerHandle, const Inventory::ItemFilter* filter, Inventory::ItemCallback callback,
	                                    void* user) noexcept {
		items::ItemInfo box {.handle = 5, .code = hotkeys::binds::Box, .runtimeId = 5, .container = C::Inventory};
		box.quantity = 1;
		for (const auto* one : {&item, &box}) {
			if ((filter->containerMask & items::ContainerBit(one->container)) != 0 && callback(context, one, user) == Inventory::IterationAction::Stop) break;
		}
		return Inventory::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle*) noexcept { return Inventory::Result::NotFound; };
	ItemService service {};
	service.executeExistingItemTransaction = [](const PluginContext*, const items::ExistingItemTransaction*, items::ExistingItemTransactionResult*) noexcept {
		++moves;
		return items::Result::Success;
	};
	hotkeys::g_inventory = &inventory;
	hotkeys::g_items = &service;
	item = {.handle = 9, .code = items::MakeItemCode('r', 'i', 'n', ' '), .runtimeId = ItemId, .container = C::Inventory};
	item.quantity = 1;

	inventory_lock::g_locked = true;
	for (const auto act : {Act::Stash, Act::Cube}) {
		Check(Moves(act, false, 4), "locked: an item that is no charm leaves row 5");
		Check(Moves(act, false, 7), "locked: an item that is no charm leaves row 8");
		Check(!Moves(act, true, 4), "locked: a charm stays in row 5");
		Check(Moves(act, true, 3), "locked: a charm leaves row 4, where charms do not count");
	}
	found = false;
	Check(!Moves(Act::Stash, false, 4), "locked: an item the game cannot find stays put");
	found = true;
	charm = false;
	Check(!inventory_lock::Holds(unit, 4) && inventory_lock::Holds(nullptr, 4), "a clicked item: no charm goes, one without a unit stays");
	inventory_lock::g_locked = false;
	Check(Moves(Act::Stash, true, 4), "unlocked: a charm leaves row 5");

	// A guest on this host, through the call its Cube request makes; the lock is the one the guest sent
	Check(GuestMoves(false, 4), "guest, lock not known yet: an item that is no charm goes");
	Check(!GuestMoves(true, 4) && GuestMoves(true, 3), "guest, lock not known yet: a charm stays in the charm rows");
	inventory_lock::g_guests.Set(1, Player, 3);
	Check(!GuestMoves(true, 4) && GuestMoves(false, 4), "guest, locked: only a charm stays");
	item.code = items::MakeItemCode('c', 'm', '3', ' ');  // a grand charm, three rows tall
	Check(!GuestMoves(true, 2) && GuestMoves(true, 1), "guest, locked: a charm that reaches into row 5 stays");
	inventory_lock::g_guests.Set(1, Player, 4);
	Check(GuestMoves(true, 4), "guest, unlocked: a charm goes");
	std::printf("%d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}
