// LB + RB + A on a stack in a stash or stack tab sends the stack to the Cube (#1472), at most its max stack (#2899). The pad's A activates the focused
// item (ItemInteractionService, UI thread, before D2R acts); the move is a game-thread transaction on the server unit, found by code and id as in stack_split.
// Its stack-tab Activate hook also tops up an inventory stack after a mouse Ctrl+click out of a stack tab (#1775).
// shortcut: the SDK emits no shop, merc or "Move 5" event, so those three PD2 binds are not here (docs/controller.md).
#include "pad_binds.h"
#include "part_registry.h"

#include "controller_split.h"
#include "hotkeys.h"
#include "log.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"
#include "stash_home.h"
#include "stash_tabs.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <mutex>
#include <cstdio>

namespace pad_binds {

namespace {

namespace items = D2RL::Items;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;

struct Job {
	D2RL::PlayerHandle player;
	uint32_t code;
	uint32_t runtimeId;
	items::ItemContainer container;
	int32_t quantity;
	D2RL::ItemHandle found = D2RL::InvalidItemHandle;
};
Job g_job {};
std::mutex g_guard;
uintptr_t g_nextTicket {}, g_pending {};

// The SDK discards queued game work on a session change. Never reuse a callback's ticket.
void GameLeft(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	std::lock_guard lock(g_guard);
	g_pending = 0;
}

// The UI thread's handle is the client's unit, stale on the game thread (as in stack_split.cpp): find the server's unit
// by its code and unit id, which the two share
auto FindItem(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto& job = *static_cast<Job*>(user);
	if (item->code == job.code && item->runtimeId == job.runtimeId) {
		job.found = item->handle;
		return D2RL::Inventory::IterationAction::Stop;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

void MoveNow(const D2RL::PluginContext*, void* token) noexcept {
	Job job {};
	{
		std::lock_guard lock(g_guard);
		if (!token || g_pending != reinterpret_cast<uintptr_t>(token)) return;
		job = g_job;
		g_pending = 0;
	}
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize, .containerMask = items::ContainerBit(job.container)};
	g_inventory->forEachInventoryItem(g_context, job.player, &filter, FindItem, &job);
	const auto found = job.found;
	if (found == D2RL::InvalidItemHandle) {
		plog::Info("padbinds: stack of %d to the Cube failed: item not found", job.quantity);
		return;
	}
	// #2899: a stash tab's stack past its max stack sends only the max (hotkeys::CubeSplit, shared with Ctrl+Shift+right click)
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	items::Result split = items::Result::Success;
	if (g_items->getItemInfo(g_context, found, &info) != items::Result::Success) return;
	if (hotkeys::CubeSplit(job.player, info, &split, true)) {
		if (split != items::Result::Success) plog::Warn("padbinds: stack of %d to the Cube failed (%u)", job.quantity, static_cast<uint32_t>(split));
		return;
	}
	items::ExistingItemOperation op {};
	op.structSize = items::ExistingItemOperationSize;
	op.kind = items::ExistingItemOperationKind::Move;
	op.item = found;
	op.move.destination = {.structSize = items::ItemDestinationSize, .container = items::ItemContainer::Cube, .placement = items::Placement::Automatic};
	const items::ExistingItemTransaction transaction {
		.structSize = items::ExistingItemTransactionSize, .player = job.player, .operationCount = 1, .operations = &op};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	const items::Result status = g_items->executeExistingItemTransaction(g_context, &transaction, &result);
	if (status != items::Result::Success) {
		plog::Warn("padbinds: stack of %d to the Cube failed (%u)", job.quantity, static_cast<uint32_t>(status));
	}
}

auto __cdecl OnActivate(const D2RL::PluginContext*, const D2RL::ItemInteractions::ItemInteractionEvent* event, void*) noexcept
	-> D2RL::ItemInteractions::Decision {
	using D2RL::ItemInteractions::Decision;
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (event->action != D2RL::ItemInteractions::Action::Activate ||
	    event->inputSource != D2RL::ItemInteractions::InputSource::Controller || !controller_split::ModifierAndRbHeld()) {
		return Decision::Continue;
	}
	// #2131: only a successful guest send owns this activation. Local grids keep native A.
	if (event->container == items::ItemContainer::Inventory || event->container == items::ItemContainer::Cube) {
		if (g_items->getItemInfo(g_context, event->item, &info) != items::Result::Success ||
		    info.container != event->container) return Decision::Continue;
		return hotkeys::SendGuestTransfer(pd2::hotkey_gate::Act::Cube, info) ? Decision::Consume : Decision::Continue;
	}
	stash_tabs::CancelBaseStep();
	if (g_items->getItemInfo(g_context, event->item, &info) != items::Result::Success ||
	    !pd2::affinity::PadCubeCandidate(info.code, info.quantity, event->container == items::ItemContainer::SharedStash,
	                                     info.quality == items::Quality::Normal)) {
		return Decision::Continue;
	}
	// Once claimed, never let a repeat or a failed queue also take the stack to hand (#1772).
	uintptr_t ticket;
	{
		std::lock_guard lock(g_guard);
		if (g_pending) return Decision::Consume;
		g_job = {event->player, info.code, info.runtimeId, event->container, info.quantity};
		g_pending = ticket = ++g_nextTicket;
	}
	if (g_threads->runOnGameThread(g_context, MoveNow, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		std::lock_guard lock(g_guard);
		if (g_pending == ticket) g_pending = 0;
	}
	return Decision::Consume;
}

// A on a Runes, Gems or other stack-tab cell never reaches the item interaction events: D2R's AdvancedStashSlotWidget::Activate
// (93847 0x2cf760, widget, focus) moves the item itself. No SDK service covers it, so it is hooked by signature here (#1515).
using ActivateFn = void (*)(void*, uint64_t) noexcept;
ActivateFn g_activate = nullptr;
constexpr uint8_t ActivateEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57};
// 93847 0x2cf590 (widget, unused, mode 0 = inventory, 3 = Cube, count): the bulk move D2R's hold-Y calls
using BulkFn = void (*)(void*, void*, uint8_t, uint8_t) noexcept;
BulkFn g_bulk = nullptr;
// #1775: Ctrl+click on a stack-tab cell (0x2cf760's Ctrl branch: vtable 0xd8, mode 0) takes one out as a new single into a free
// inventory cell (stash_stacks.cpp: D2R's withdraw lowers the slot count by one) and never tops up an inventory stack. So the
// click notes the inventory's items and the slot item's class; the next game updates merge a new item of that class onto the
// first inventory item of it that editItem lets take it (misc.txt maxstack, 50 for every stack-tab stackable), then destroy it.
// Only counts change: the stack takes the sum, read back natively (#1628: ItemInfo.quantity misreads PD2 stackables), before
// the single goes; a failed destroy puts the stack's count back. The SDK sees no stack tab, so it cannot do the take itself.
// shortcut: a click on another tab's class while one is pending drops the first's top-up (its single stays in its cell).
using KeyFn = int (*)(int) noexcept;  // D2R's "is this virtual key down" (93847 0x120a100), as 0x2cf760 reads Ctrl and Shift
KeyFn g_key = nullptr;
constexpr uint32_t MaxCarried = 128;   // an inventory holds at most 10 x 8 items
constexpr uint32_t TopUpUpdates = 50;  // game updates (25 a second) the top-up waits for the server's take
struct TopUp {
	bool on = false;
	uint32_t classId = 0;
	uint32_t updates = 0;
	uint32_t count = 0;
	uint32_t arrived = 0;  // new singles of the class seen since the take
	uint32_t ids[MaxCarried] {};  // the inventory's items before the take; a merged-into or tried item joins them
};
TopUp g_topUp;
SRWLOCK g_topUpLock = SRWLOCK_INIT;

// #2185: D2R's bulk take (0x2cf590) is a loop of single withdraws that stops at the first one without a free cell, so one call moves
// at most (free cells / item size). After a top-up pass has merged the singles, the rest is asked for again (bounded rounds).
constexpr uint32_t MaxRefillRounds = 50;
struct Refill {
	bool active = false;
	void* widget = nullptr;
	uint32_t wanted = 0, got = 0, rounds = 0, classId = 0;
};
Refill g_refill;  // under g_topUpLock
void NoteTake(D2RL::PlayerHandle player, void* slotItem) noexcept;
constexpr size_t WidgetItem = 0x608;

constexpr auto Listed(const uint32_t* ids, uint32_t count, uint32_t id) noexcept -> bool {
	for (uint32_t i = 0; i < count; ++i) {
		if (ids[i] == id) {
			return true;
		}
	}
	return false;
}
constexpr uint32_t ListedTest[] = {7, 9};
static_assert(Listed(ListedTest, 2, 9) && !Listed(ListedTest, 2, 8) && !Listed(ListedTest, 0, 7));

constexpr D2RL::Inventory::ItemFilter InventoryOnly {.structSize = D2RL::Inventory::ItemFilterSize,
                                                     .containerMask = items::ContainerBit(items::ItemContainer::Inventory)};

auto NoteId(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* snap = static_cast<TopUp*>(user);
	if (snap->count < MaxCarried) {
		snap->ids[snap->count++] = item->runtimeId;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

struct Carried {
	uint32_t classId;
	uint32_t count = 0;
	items::ItemInfo item[MaxCarried];
};
auto NoteClass(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* carried = static_cast<Carried*>(user);
	if (item->classId == carried->classId && carried->count < MaxCarried) {
		carried->item[carried->count++] = *item;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

void ReadQuantity(const D2RL::PluginContext*, void* native, void* user) noexcept {
	*static_cast<int32_t*>(user) =
	    d2r::Engine<int32_t (*)(d2r::Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(static_cast<d2r::Unit*>(native), 70, 0);
}
auto Quantity(D2RL::ItemHandle item) noexcept -> int32_t {
	int32_t count = 0;
	return g_items->editNativeItem(g_context, item, ReadQuantity, &count) == items::Result::Success ? count : 0;
}
auto SetQuantity(D2RL::PlayerHandle player, D2RL::ItemHandle item, int32_t count) noexcept -> bool {
	const items::ItemEdit edit {.structSize = items::ItemEditSize, .fields = items::EditFieldBit(items::EditField::Quantity),
	                            .quantity = static_cast<uint32_t>(count)};
	return g_items->editItem(g_context, player, item, &edit) == items::Result::Success && Quantity(item) == count;
}

// The single onto a stack; true when it is gone into the stack
auto Merge(D2RL::PlayerHandle player, const items::ItemInfo& single, const items::ItemInfo& stack) noexcept -> bool {
	const int32_t have = Quantity(stack.handle), add = Quantity(single.handle);
	if (have < 1 || add < 1 || !SetQuantity(player, stack.handle, have + add)) {
		if (have >= 1 && Quantity(stack.handle) != have && !SetQuantity(player, stack.handle, have)) {
			plog::Warn("padbinds: top-up of %08x: the stack's count could not be put back to %d", stack.code, have);
		}
		return false;  // past maxstack (editItem refuses) or unread: the next stack, or it stays in its cell
	}
	const items::Result gone = g_items->destroyItem(g_context, player, single.handle, items::SocketedItemPolicy::RejectIfNotEmpty);
	if (gone != items::Result::Success) {
		const bool back = SetQuantity(player, stack.handle, have);
		(back ? plog::Info : plog::Warn)("padbinds: top-up of %08x: destroy failed (%u), the stack %s %d", stack.code,
		                                 static_cast<uint32_t>(gone), back ? "is back to" : "COULD NOT be put back to", have);
		return false;
	}
	return true;
}

void Reissue(const D2RL::PluginContext*, void*) noexcept;

// Game thread: each update until TopUpUpdates pass, a new item of the class merges onto a stack of it
void TopUpNow(const D2RL::PluginContext*, void*) noexcept {
	AcquireSRWLockExclusive(&g_topUpLock);
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	static Carried carried;  // game thread only; too big for the stack
	carried.classId = g_topUp.classId;
	carried.count = 0;
	if (g_topUp.on && g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
	    g_inventory->forEachInventoryItem(g_context, player, &InventoryOnly, NoteClass, &carried) == D2RL::Inventory::Result::Success) {
		for (uint32_t i = 0; i < carried.count; ++i) {
			const items::ItemInfo& single = carried.item[i];
			if (Listed(g_topUp.ids, g_topUp.count, single.runtimeId)) {
				continue;
			}
			++g_topUp.arrived;
			bool merged = false;
			for (uint32_t j = 0; j < carried.count && !merged; ++j) {
				const items::ItemInfo& stack = carried.item[j];
				merged = j != i && Listed(g_topUp.ids, g_topUp.count, stack.runtimeId) && Merge(player, single, stack);
			}
			if (!merged && g_topUp.count < MaxCarried) {
				g_topUp.ids[g_topUp.count++] = single.runtimeId;  // a stack now, for the next single
			}
		}
	}
	if (g_topUp.on && ++g_topUp.updates < TopUpUpdates) {
		g_topUp.on = g_threads->runOnGameThread(g_context, TopUpNow, nullptr) == D2RL::Threads::Result::Success;
	} else {
		g_topUp.on = false;
		if (g_refill.active) {
			g_refill.got += g_topUp.arrived;
			// no new item this round, or all of them, or too many rounds: stop (the counts stay as they are)
			g_refill.active = g_refill.got < g_refill.wanted && g_topUp.arrived > 0 && ++g_refill.rounds <= MaxRefillRounds &&
			                  g_threads->runOnUiThread(g_context, Reissue, nullptr) == D2RL::Threads::Result::Success;
		}
	}
	ReleaseSRWLockExclusive(&g_topUpLock);
}

// UI thread, before D2R's Ctrl+click take of the slot's item
void NoteTake(D2RL::PlayerHandle player, void* slotItem) noexcept {
	static TopUp snap;  // UI thread only
	snap = {};
	snap.on = true;
	snap.classId = static_cast<uint32_t>(
	    d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::UnitClassOf)(slotItem, __FILE__, __LINE__));
	if (g_inventory->forEachInventoryItem(g_context, player, &InventoryOnly, NoteId, &snap) != D2RL::Inventory::Result::Success) {
		return;
	}
	AcquireSRWLockExclusive(&g_topUpLock);
	if (g_topUp.on && g_topUp.classId == snap.classId) {
		g_topUp.updates = 0;  // another take of the same class: wait for it too
	} else {
		const bool queued = g_topUp.on;
		g_topUp = snap;
		if (!queued) {
			g_topUp.on = g_threads->runOnGameThread(g_context, TopUpNow, nullptr) == D2RL::Threads::Result::Success;
		}
	}
	ReleaseSRWLockExclusive(&g_topUpLock);
}

// UI thread: ask the slot for what the last round left (the widget can be gone: its item is re-read before every call)
auto Readable(const void* p, size_t size) noexcept -> bool {
	MEMORY_BASIC_INFORMATION info {};
	return p != nullptr && VirtualQuery(p, &info, sizeof info) == sizeof info && info.State == MEM_COMMIT &&
	       (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0 &&
	       static_cast<const char*>(p) + size <= static_cast<const char*>(info.BaseAddress) + info.RegionSize;
}

void Reissue(const D2RL::PluginContext*, void*) noexcept {
	AcquireSRWLockExclusive(&g_topUpLock);
	void* const widget = g_refill.active ? g_refill.widget : nullptr;
	const uint32_t remaining = g_refill.wanted - g_refill.got, classId = g_refill.classId;
	ReleaseSRWLockExclusive(&g_topUpLock);
	void* slotItem = nullptr;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle cursor = D2RL::InvalidItemHandle;
	int32_t count = 0;
	if (widget != nullptr && Readable(static_cast<char*>(widget) + WidgetItem, sizeof(void*))) {
		slotItem = *reinterpret_cast<void**>(static_cast<char*>(widget) + WidgetItem);
	}
	if (slotItem != nullptr && g_bulk != nullptr && Readable(slotItem, 0x100) &&
	    static_cast<uint32_t>(d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::UnitClassOf)(slotItem, __FILE__, __LINE__)) == classId &&
	    g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
	    g_inventory->getCursorItem(g_context, player, &cursor) == D2RL::Inventory::Result::NotFound) {
		count = d2r::Engine<int32_t (*)(d2r::Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(static_cast<d2r::Unit*>(slotItem), 70, 0);
	}
	if (count < 1) {
		AcquireSRWLockExclusive(&g_topUpLock);
		g_refill.active = false;
		ReleaseSRWLockExclusive(&g_topUpLock);
		return;
	}
	NoteTake(player, slotItem);
	g_bulk(widget, nullptr, 0, static_cast<uint8_t>(static_cast<uint32_t>(count) < remaining ? count : remaining));
}

// #2185: take min(50, count) of the slot's stack (the same take as hold-Y's: mode 0, inventory). It withdraws singles and stops when
// one has no free cell, so Reissue asks again after the top-up has merged them. False (nothing done) when the count or take is unavailable.
bool TakeStack(void* widget, void* slotItem, D2RL::PlayerHandle player) noexcept {
	if (g_bulk == nullptr || d2r::sig::UnitStat.rva == 0 || d2r::sig::UnitClassOf.rva == 0) {
		return false;
	}
	const int32_t count = d2r::Engine<int32_t (*)(d2r::Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(static_cast<d2r::Unit*>(slotItem), 70, 0);
	if (count < 1) {
		return false;
	}
	const uint32_t wanted = count < 50 ? count : 50;
	AcquireSRWLockExclusive(&g_topUpLock);
	g_refill = {.active = true, .widget = widget, .wanted = wanted, .got = 0, .rounds = 1,
	             .classId = static_cast<uint32_t>(d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::UnitClassOf)(
	                 slotItem, __FILE__, __LINE__))};
	ReleaseSRWLockExclusive(&g_topUpLock);
	NoteTake(player, slotItem);
	g_bulk(widget, nullptr, 0, static_cast<uint8_t>(wanted));
	return true;
}

void OnActivateCell(void* widget, uint64_t focus) noexcept {
	void* const slotItem = *reinterpret_cast<void**>(static_cast<char*>(widget) + WidgetItem);
	if (g_key != nullptr && slotItem != nullptr && d2r::sig::UnitClassOf.rva != 0 && d2r::sig::UnitStat.rva != 0 && g_key(0x11) != 0 &&
	    g_key(0x10) == 0) {
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::ItemHandle cursor = D2RL::InvalidItemHandle;
		if (g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
		    g_inventory->getCursorItem(g_context, player, &cursor) == D2RL::Inventory::Result::NotFound) {
			if (TakeStack(widget, slotItem, player)) {
				return;
			}
			NoteTake(player, slotItem);
		}
	}
	if (g_bulk != nullptr && slotItem != nullptr) {
		const bool whole = controller_split::ModifierAndRbHeld();
		if (whole || controller_split::RbAloneHeld()) {
			D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
			D2RL::ItemHandle cursor = D2RL::InvalidItemHandle;
			// With an item on the cursor A places it: stock path. Only NotFound means an empty cursor; any other error is stock too.
			// A mouse click on a stack cell while RB is held also takes this path (shortcut: not told apart from the pad's A).
			if (g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
			    g_inventory->getCursorItem(g_context, player, &cursor) == D2RL::Inventory::Result::NotFound) {
				g_bulk(widget, nullptr, whole ? 3 : 0, whole ? pd2::affinity::WithdrawMax : 5);  // #2899: at most 50 leave a 255 cell
				return;
			}
		}
	}
	g_activate(widget, focus);
}

// #2180: Shift+right click on a stack-tab cell did nothing: the slot widget's right click (93847 0x2ce2c0, vtable 0x108) only acts with
// Ctrl held, and the hotkeys' grid hook never sees this widget. With the stash bind on Shift+right, it takes up to 50 out as Ctrl+click does
// (TakeStack, else vtable 0xd8 mode 0 for one, with the same inventory top-up).
using SlotRightFn = void (*)(void*) noexcept;
SlotRightFn g_slotRight = nullptr;
constexpr uint8_t SlotRightEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x83, 0xec, 0x30};
constexpr size_t SlotTake = 0xd8;

void OnSlotRightClick(void* widget) noexcept {
	void* const slotItem = *reinterpret_cast<void**>(static_cast<char*>(widget) + WidgetItem);
	if (g_key != nullptr && slotItem != nullptr && hotkeys::StashBindIsShiftRight() && g_key(0x10) != 0 && g_key(0x11) == 0 &&
	    g_key(0x12) == 0) {
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::ItemHandle cursor = D2RL::InvalidItemHandle;
		if (g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
		    g_inventory->getCursorItem(g_context, player, &cursor) == D2RL::Inventory::Result::NotFound) {
			if (TakeStack(widget, slotItem, player)) {
				return;
			}
			if (d2r::sig::UnitClassOf.rva != 0 && d2r::sig::UnitStat.rva != 0) {
				NoteTake(player, slotItem);
			}
			uint64_t cell = 0;
			reinterpret_cast<void (*)(void*, uint64_t*, char) noexcept>((*static_cast<void***>(widget))[SlotTake / sizeof(void*)])(widget, &cell, 0);
			return;
		}
	}
	g_slotRight(widget);
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::ItemInteractionService* interactions = nullptr;
	if (context->QueryService(&interactions) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceRequiredSize) ||
	    context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceSplitStackFieldEnd) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (an item, item interaction, inventory or thread service is missing)");
		return;
	}
	namespace life = D2RL::Lifecycle;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const life::GameplayEventListener left {.structSize = life::GameplayEventListenerSize,
	    .kind = life::GameplayEventKind::GameLeft, .callback = GameLeft};
	life::ListenerHandle leftHandle {};
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    lifecycle->registerGameplayEventListener(context, &left, &leftHandle) != life::Result::Success) {
		std::snprintf(report, size, "FAILED (no game leave listener)");
		return;
	}
	// Inventory, Cube, personal stash and custom pages. Shared stash needs explicit support.
	uint32_t mask = D2RL::ItemInteractions::DefaultContainerMask;
	if (D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceSupportedContainerMaskFieldEnd)) {
		mask |= interactions->supportedContainerMask & items::ContainerBit(items::ItemContainer::SharedStash);
	}
	const D2RL::ItemInteractions::ItemInteractionListener listener {
		.structSize = D2RL::ItemInteractions::ItemInteractionListenerSize,
		.priority = 100,
		.callback = OnActivate,
		.containerMask = mask};
	D2RL::ItemInteractions::ListenerHandle handle = D2RL::ItemInteractions::InvalidHandle;
	if (interactions->registerListener(context, &listener, &handle) != D2RL::ItemInteractions::Result::Success) {
		std::snprintf(report, size, "FAILED (no item interaction listener)");
		return;
	}
	uint64_t bulk = 0;
	const bool hooked =
	    sigscan::ScanUnique(context->exeBase,
	                        "48 89 5c 24 10 48 89 6c 24 18 48 89 74 24 20 57 48 83 ec 30 48 8b b1 08 06 00 00", 0, &bulk) == 1 &&
	    sigscan::HookBySignature(context, "StackTabActivate", "48 89 5c 24 18 48 89 54 24 10 55 56 57 41 56 41 57", 0, ActivateEntry,
	                             sizeof ActivateEntry, OnActivateCell, &g_activate);
	if (!sigscan::HookBySignature(context, "StackTabRightClick",
	                              "48 89 5c 24 18 55 56 57 48 83 ec 30 48 8b b1 08 06 00 00 48 8b d9 48 8b ce e8 ?? ?? ?? ?? bd 03 00 00 00", 0,
	                              SlotRightEntry, sizeof SlotRightEntry, OnSlotRightClick, &g_slotRight)) {
		plog::Warn("padbinds: Shift+right click on a stack tab cell is off (signature not found)");
	}
	if (hooked) {
		g_bulk = reinterpret_cast<BulkFn>(context->exeBase + bulk);
	} else {
		plog::Warn("padbinds: stack tab RB + A and the Ctrl+click top-up are off (signature not found)");
	}
	uint64_t key = 0;
	if (sigscan::ScanUnique(context->exeBase, "48 83 ec 28 ff 15 ?? ?? ?? ?? c1 e8 0f", 0, &key) == 1) {
		g_key = reinterpret_cast<KeyFn>(context->exeBase + key);
	}
	if (g_key == nullptr || d2r::sig::UnitClassOf.rva == 0 || d2r::sig::UnitStat.rva == 0) {
		plog::Warn("padbinds: Ctrl+click out of a stack tab does not top up inventory stacks (signature not found)");
	}
	std::snprintf(report, size, "LB + RB + A sends the stack under the pad focus to the Cube (up to its max stack)");
}

}  // namespace pad_binds

namespace {

parts::PartReg g_part(20, "padbinds", false, pad_binds::Install);  // pad chords on an item: LB + RB + A sends a whole stack to the Cube (#1472)

}  // namespace
