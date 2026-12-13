// The SDK discards queued game work on leave. Exercise the real stash listener
// with a delayed callback and a new game that reuses the same handles.
#include "../core-ui/pad_binds.cpp"

namespace {
using namespace D2RL;
using namespace ItemInteractions;
using C = Items::ItemContainer;
Items::ItemInfo source {};
Threads::Callback callback {};
void* queued {};
bool busy {};
unsigned scheduled {}, lookups {}, moves {};
}

bool controller_split::ModifierAndRbHeld() noexcept { return true; }
void inventory_lock::CancelStock() noexcept {}
bool inventory_lock::GuestStock(D2RL::PlayerHandle, void*, uint32_t) noexcept { return false; }
bool controller_split::RbAloneHeld() noexcept { return false; }
void stash_tabs::CancelBaseStep() noexcept {}
bool hotkeys::StashBindIsShiftRight() noexcept { return false; }
bool hotkeys::CubeSplit(PlayerHandle, const Items::ItemInfo&, Items::Result*, bool) noexcept { return false; }

int main() {
	using namespace pad_binds;
	source.handle = 17;
	source.runtimeId = 7;
	source.code = 42;
	source.quantity = 40;
	source.container = C::PersonalStash;
	ItemService service {};
	service.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* out) noexcept {
		*out = source;
		return Items::Result::Success;
	};
	service.executeExistingItemTransaction = [](const PluginContext*, const Items::ExistingItemTransaction* tx,
	                                            Items::ExistingItemTransactionResult*) noexcept {
		if (tx->player == 21 && tx->operationCount == 1 && tx->operations->item == source.handle &&
		    tx->operations->move.destination.container == C::Cube) ++moves;
		return Items::Result::Success;
	};
	g_items = &service;
	ThreadService threads {};
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback fn, void* token) noexcept {
		++scheduled;
		callback = fn;
		queued = token;
		return busy ? Threads::Result::Busy : Threads::Result::Success;
	};
	g_threads = &threads;
	InventoryService inventory {};
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter*,
	                                    Inventory::ItemCallback visit, void* user) noexcept {
		++lookups;
		visit(ctx, &source, user);
		return Inventory::Result::Success;
	};
	g_inventory = &inventory;
	const ItemInteractionEvent event {.player = 21, .item = 17, .action = Action::Activate,
	    .inputSource = InputSource::Controller, .container = C::PersonalStash};
	auto activate = [&] { return OnActivate(nullptr, &event, nullptr) == Decision::Consume; };
	if (!activate() || !queued || !callback) return 1;
	const auto old = queued;
	if (!activate() || scheduled != 1) return 2;
	GameLeft(nullptr, nullptr, nullptr);
	if (!activate() || scheduled != 2 || queued == old) return 3;
	callback(nullptr, old);
	if (lookups || moves) return 4;
	callback(nullptr, queued);
	callback(nullptr, queued);
	if (lookups != 1 || moves != 1) return 5;
	busy = true;
	if (!activate() || scheduled != 3) return 6;
	busy = false;
	if (!activate() || scheduled != 4) return 7;
	callback(nullptr, queued);
	return lookups == 2 && moves == 2 ? 0 : 8;
}
