// Exercise the host checks and SDK move shared by guest pad and mouse Cube binds.
#include "../core-ui/hotkeys.cpp"

namespace {
using namespace D2RL;
using C = Items::ItemContainer;
using Inv = Inventory::Result;
Items::ItemInfo cap {}, box {};
bool locked, held, full;
int attempts;
}

bool inventory_lock::GuestRowAllowed(PlayerHandle player, int32_t row) noexcept {
	return player == 21 && row == 3 && !locked;
}
bool inventory_lock::IsLocked() noexcept { return false; }
int32_t stash_affinity::StackCount(ItemHandle) noexcept { return 0; }
uint32_t stash_affinity::WantedBase() noexcept { return 0; }
uint32_t stash_affinity::ViewPage() noexcept { return 0; }
bool stash_affinity::SendGuestDeposit(uint32_t, uint32_t, int32_t, int32_t) noexcept { return false; }
Items::Result stash_affinity::CutToCube(PlayerHandle, const Items::ItemInfo&, int32_t, int32_t) noexcept {
	return Items::Result::Conflict;
}
bool guest_stash::Resolve(uint64_t) noexcept { return false; }
void guest_stash::TryMove(void*, uint64_t, void*, Container) noexcept {}
bool hotkeys::binds::Install(const PluginContext*, const ThreadService*) noexcept { return false; }
bool hotkeys::binds::Send(const Items::ItemInfo&) noexcept { return false; }

// #3340 adds a separate mouse listener to the same translation unit.
#if __has_include("../core-ui/binds/guest_identify.h")
namespace hotkeys::guest_identify {
bool Install(const PluginContext*) noexcept { return false; }
std::optional<Decision> Activate(const PluginContext*, const ThreadService*, const InventoryService*,
                                 const ItemInteractionEvent&, const items::ItemInfo&) noexcept { return {}; }
}
#endif

int main() {
	InventoryService inventory {};
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle*) noexcept {
		return held ? Inv::Success : Inv::NotFound;
	};
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter* filter,
	                                    Inventory::ItemCallback callback, void* user) noexcept {
		for (auto item : {&cap, &box}) {
			if ((filter->containerMask & Items::ContainerBit(item->container)) &&
			    callback(ctx, item, user) == Inventory::IterationAction::Stop) break;
		}
		return Inv::Success;
	};
	hotkeys::g_inventory = &inventory;
	ItemService service {};
	service.executeExistingItemTransaction = [](const PluginContext*, const Items::ExistingItemTransaction* tx,
	                                            Items::ExistingItemTransactionResult*) noexcept {
		++attempts;
		if (full || tx->player != 21 || tx->operationCount != 1 || tx->operations->item != cap.handle ||
		    tx->operations->kind != Items::ExistingItemOperationKind::Move) return Items::Result::Conflict;
		cap.container = tx->operations->move.destination.container;
		return Items::Result::Success;
	};
	hotkeys::g_items = &service;
	hotkeys::binds::Request r {1, 1, 7, 42, C::Inventory, 2, 3, 1};
	cap.handle = 17;
	cap.runtimeId = r.id;
	cap.code = r.code;
	cap.container = r.from;
	cap.x = r.x;
	cap.y = r.y;
	cap.quantity = r.quantity;
	box.handle = 18;
	box.code = hotkeys::binds::Box;
	box.container = C::PersonalStash;
	auto run = [&] { hotkeys::binds::Execute(21, r); };
	run();
	box.container = C::Inventory;
	locked = true;
	run();
	locked = false;
	held = true;
	run();
	held = false;
	++cap.x;
	run();
	--cap.x;
	if (attempts) return 1;
	full = true;
	run();
	if (attempts != 1 || cap.container != C::Inventory) return 2;
	full = false;
	run();
	run();
	if (attempts != 2 || cap.container != C::Cube) return 3;
	r.from = C::Cube;
	run();
	return attempts == 3 && cap.container == C::Inventory ? 0 : 4;
}
