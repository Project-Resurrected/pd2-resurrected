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
namespace {
hotkeys::binds::ConnectionId guest {};
Items::ItemInfo sent {}, backpack[2] {};
unsigned withdrawals {}, natives {}, backpackCount {};
Threads::Callback ui {};
void* uiToken {};
}
bool panels = true;
bool hotkeys::StashPanelsOpen() noexcept { return panels; }
hotkeys::binds::ConnectionId hotkeys::binds::CurrentGuest() noexcept { return guest; }
bool hotkeys::binds::Send(const Items::ItemInfo& item, ConnectionId expected) noexcept {
	if (expected != guest) return false;
	sent = item;
	return true;
}
bool guest_stash::StartWithdrawal(void*, uint64_t, void*, Container from, bool tabItems) noexcept {
	++withdrawals;
	return from == C::SharedStash && tabItems;
}

constexpr bool ArrivalCases() {
	using namespace pad_binds::stage;
	Bag a, b;
	a.Add({3, 640, 0, 0, 3});
	b = a;
	if (Arrival(a, b, 640) != Wait) return false;
	b.Add({11, 640, 1, 0, 50});
	auto two = b, merged = a;
	two.Add({12, 640, 2, 0, 1});
	merged.cells[0].quantity = 53;
	return Arrival(a, b, 640) == 1 && Arrival(a, two, 640) == Reject && Arrival(a, b, 641) == Reject &&
	       Arrival(a, merged, 640) == Reject && Arrival(b, a, 640) == Reject;
}
static_assert(ArrivalCases());

// #2131: a joined client withdraws natively, then sends only the one new backpack stack to the Cube.
int Guest() {
	using namespace pad_binds;
	guest = {1, 9};
	source = {.code = 42, .classId = 640, .runtimeId = 7, .container = C::SharedStash, .quantity = 250};
	const ItemInteractionEvent event {.player = 21, .item = 17, .action = Action::Activate,
	    .inputSource = InputSource::Controller, .container = C::SharedStash};
	const auto before = scheduled;
	if (OnActivate(nullptr, &event, nullptr) != Decision::Consume || scheduled != before) return 20;  // no grid hook: stays inert
	g_grid = [](void*, uint64_t) noexcept { ++natives; };
	if (OnActivate(nullptr, &event, nullptr) != Decision::Continue || g_chord.runtimeId != 7 || scheduled != before) return 21;
	alignas(8) static uint8_t unit[16] {};
	unit[8] = 7;
	static void* table[0x100 / sizeof(void*)] {};
	table[SlotItemAt / sizeof(void*)] = reinterpret_cast<void*>(+[](void*, uint64_t*) noexcept -> void* { return unit; });
	void* widget = table;
	backpack[0] = {.classId = 640, .runtimeId = 3, .container = C::Inventory, .quantity = 3};
	backpackCount = 1;
	OnGrid(&widget, 0x600000001);
	if (natives || withdrawals != 1 || !ui || g_chord.runtimeId) return 22;
	ui(nullptr, uiToken);  // nothing arrived yet
	if (sent.runtimeId || !g_stage.deadline) return 23;
	backpack[1] = {.classId = 640, .runtimeId = 11, .container = C::Inventory, .x = 1, .quantity = 50};
	backpackCount = 2;
	panels = false;  // the stash closed before the send: nothing goes to the Cube
	ui(nullptr, uiToken);
	if (sent.runtimeId || g_stage.deadline) return 26;
	panels = true;
	backpackCount = 1;
	if (OnActivate(nullptr, &event, nullptr) != Decision::Continue) return 27;
	OnGrid(&widget, 0x600000001);
	ui(nullptr, uiToken);
	backpackCount = 2;
	ui(nullptr, uiToken);
	if (sent.runtimeId != 11 || sent.quantity != 50 || g_stage.deadline) return 24;
	if (OnActivate(nullptr, &event, nullptr) != Decision::Continue) return 28;
	alignas(8) static uint8_t cell[0x700] {};  // an empty stack-tab cell
	g_activate = [](void*, uint64_t) noexcept {};
	OnActivateCell(cell, 0);  // a stack-tab cell clears the chord
	if (g_chord.runtimeId) return 29;
	OnGrid(&widget, 0x600000001);  // a later plain A is D2R's
	return natives == 1 && withdrawals == 2 ? 0 : 25;
}

// #3824: a top-up still waiting when its game ends is discarded with it, and the next game's takes queue their own.
int TopUpNextGame() {
	using namespace pad_binds;
	d2r::sig::UnitClassOf.address = reinterpret_cast<uint64_t>(+[](void* item, const char*, int32_t) noexcept { return *static_cast<int32_t*>(item); });
	d2r::sig::UnitClassOf.state = sigscan::State::Ok;
	int32_t gem = 640, rune = 641;
	auto waiting = [] { return callback == TopUpNow && g_topUp.on; };
	backpackCount = 1;
	const auto before = scheduled;
	NoteTake(21, &gem);
	if (scheduled != before + 1 || !waiting()) return 30;
	callback(nullptr, queued);
	if (scheduled != before + 2 || !waiting()) return 31;  // still waits for the server's take
	g_refill.active = true;
	GameLeft(nullptr, nullptr, nullptr);
	if (g_topUp.on || g_refill.active) return 32;
	NoteTake(21, &gem);
	if (scheduled != before + 3 || !waiting()) return 33;
	GameLeft(nullptr, nullptr, nullptr);
	NoteTake(21, &rune);
	return scheduled == before + 4 && waiting() && g_topUp.classId == 641 ? 0 : 34;
}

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
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* out) noexcept {
		*out = 21;
		return Inventory::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle*) noexcept { return Inventory::Result::NotFound; };
	g_inventory = &inventory;
	threads.runOnUiThread = [](const PluginContext*, Threads::Callback fn, void* token) noexcept {
		ui = fn;
		uiToken = token;
		return Threads::Result::Success;
	};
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
	if (lookups != 2 || moves != 2) return 8;
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter*,
	                                    Inventory::ItemCallback visit, void* user) noexcept {
		for (unsigned i = 0; i < backpackCount; ++i) visit(ctx, &backpack[i], user);
		return Inventory::Result::Success;
	};
	const int guestCheck = Guest();
	return guestCheck ? guestCheck : TopUpNextGame();
}
