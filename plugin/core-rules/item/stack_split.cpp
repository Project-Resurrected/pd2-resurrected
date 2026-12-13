// Ctrl + grid placement, adapted from Stack Manager's GridClick and SplitPort.
// ItemInteractionService excludes cursor gestures. Intercept the held-item grid
// click before D2R places the whole stack. Only the game thread changes items.
// The SDK handles local/host authority. No custom wire commands or save formats.
#include "shared.h"
#include "../buy_stacks.h"
#include "stack_split_network.h"
#include "stash_home.h"
#include "../../core-ui/stack_split.h"

#include <D2RLPlugin/inventory.h>
#include <memory>

namespace pd2::directsplit {
namespace {
namespace it = D2RL::Items;
namespace inv = D2RL::Inventory;
using C = it::ItemContainer;
using Info = it::ItemInfo;
using Click = void (*)(void*, const int32_t*) noexcept;
using Owner = Unit* (*)(void*) noexcept;
using AtCell = Unit* (*)(void*, const int32_t*) noexcept;
const D2RL::PluginContext* ctx;
const D2RL::ItemService* items;
const D2RL::InventoryService* inventory;
const D2RL::ThreadService* threads;
Click original;
Owner widgetOwner, cursorOf;
AtCell atCell;
std::atomic<bool> suspended {false};
std::atomic<bool> warned {false};

struct Job {
	D2RL::PlayerHandle player;
	Request request;
	it::ItemDestination cell;
	int32_t limit;
};

bool Cursor(D2RL::PlayerHandle player, Info& info) noexcept {
	D2RL::ItemHandle handle = D2RL::InvalidItemHandle;
	info = {.structSize = it::ItemInfoSize};
	return inventory->getCursorItem(ctx, player, &handle) == inv::Result::Success &&
	       items->getItemInfo(ctx, handle, &info) == it::Result::Success && info.container == C::Cursor;
}

bool Ordinary(const Info& item) noexcept {
	return item.quality == it::Quality::Normal && !item.socketCount && !item.socketedItemCount &&
	       item.code != it::MakeItemCode("gld") && !pd2::mapstack::IsMapCode(item.code);
}

struct Port {
	const Job& job;
	Info source {}, target {};

	bool Held(uint32_t id, uint32_t code, int32_t quantity) noexcept {
		return Cursor(job.player, source) && source.runtimeId == id && source.code == code &&
		       Ordinary(source) && source.quantity == quantity;
	}
	bool InCell(const Info& item) const noexcept {
		const auto& cell = job.cell;
		return item.container == cell.container && (cell.container != C::SharedStash || item.sharedStashPage == cell.sharedStashPage) &&
		       item.x == static_cast<int32_t>(cell.x) && item.y == static_cast<int32_t>(cell.y) &&
		       item.code == job.request.code && Ordinary(item);
	}
	static inv::IterationAction Find(const D2RL::PluginContext*, const Info* info, void* data) noexcept {
		auto& port = *static_cast<Port*>(data);
		if (info->runtimeId != port.job.request.target || !port.InCell(*info)) return inv::IterationAction::Continue;
		port.target = *info;
		return inv::IterationAction::Stop;
	}
	static void ReadQuantity(const D2RL::PluginContext*, void* unit, void* data) noexcept {
		*static_cast<int32_t*>(data) = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
		    static_cast<Unit*>(unit), d2r::rva::StatQuantity, 0);
	}
	int32_t TargetCount() noexcept {
		if (target.handle == D2RL::InvalidItemHandle || !target.structSize) {
			if (!job.request.target) return -1;
			const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = it::ContainerBit(job.cell.container)};
			if (inventory->forEachInventoryItem(ctx, job.player, &filter, Find, this) != inv::Result::Success ||
			    !target.structSize) return -1;
		}
		Info fresh {.structSize = it::ItemInfoSize};
		if (items->getItemInfo(ctx, target.handle, &fresh) != it::Result::Success || !InCell(fresh) ||
		    fresh.runtimeId == job.request.id || (job.request.target && fresh.runtimeId != job.request.target)) return -1;
		if (fresh.container == C::SharedStash && fresh.quantity == 0 &&
		    items->editNativeItem(ctx, target.handle, ReadQuantity, &fresh.quantity) != it::Result::Success) return -1;
		return fresh.quantity;
	}
	int32_t Limit() const noexcept { return job.limit; }
	bool Set(D2RL::ItemHandle handle, int32_t amount) const noexcept {
		const it::ItemEdit edit {.structSize = it::ItemEditSize, .fields = it::EditFieldBit(it::EditField::Quantity),
		                         .quantity = static_cast<uint32_t>(amount)};
		return items->editItem(ctx, job.player, handle, &edit) == it::Result::Success;
	}
	bool SetHeld(int32_t n) const noexcept { return Set(source.handle, n); }
	bool SetTarget(int32_t n) const noexcept { return Set(target.handle, n); }

	bool ExchangeOne() noexcept {
		const it::TransactionInput input {.item = source.handle, .quantity = 1};
		const it::ItemCreateSpec output {.structSize = it::ItemCreateSpecSize, .code = source.code,
		                                 .quality = source.quality, .qualityRecordId = it::RandomQualityRecord,
		                                 .itemLevel = source.itemLevel ? source.itemLevel : 1, .seedMode = it::SeedMode::Random,
		                                 .quantity = 1, .durability = it::DefaultValue,
		                                 .stateFlags = source.stateFlags, .destination = job.cell};
		target = {.structSize = it::ItemInfoSize, .handle = D2RL::InvalidItemHandle};
		const it::Transaction tx {.structSize = it::TransactionSize, .player = job.player, .inputCount = 1, .outputCount = 1,
		                          .inputs = &input, .outputs = &output, .outputItems = &target.handle, .outputCapacity = 1};
		it::TransactionResult result {.structSize = it::TransactionResultSize};
		const auto status = items->executeTransaction(ctx, &tx, &result);
		if (status != it::Result::Success && !warned.exchange(true))
			plog::Warn("direct split exchange refused (SDK %u, grid %u)", static_cast<unsigned>(status), static_cast<unsigned>(job.cell.container));
		return status == it::Result::Success;
	}
};

// The SDK exposes neither type ancestry nor the engine's stack equality
// predicate. Keep both native pointers inside their game-thread callbacks.
struct Inspect {
	Port& port;
	Unit* held {};
	int32_t limit {};
	static void Target(const D2RL::PluginContext*, void* raw, void* data) noexcept {
		auto& check = *static_cast<Inspect*>(data);
		auto* other = static_cast<Unit*>(raw);
		if (other && g_stackEqualOriginal && g_stackEqualOriginal(check.held, other))
			check.limit = ItemMaxStack(other);
	}
	static void Source(const D2RL::PluginContext*, void* raw, void* data) noexcept {
		auto& check = *static_cast<Inspect*>(data);
		auto* unit = static_cast<Unit*>(raw);
		const auto isType = [unit](int32_t type) {
			return d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(unit, type) != 0;
		};
		if (!unit || stack_split::RefusedByType(isType) || isType(d2r::rva::ItemTypeMap) ||
		    check.port.source.quantity > ItemMaxStack(unit)) return;
		if (!check.port.job.request.target) {
			check.limit = ItemMaxStack(unit);
			return;
		}
		check.held = unit;
		if (items->editNativeItem(ctx, check.port.target.handle, Target, data) != it::Result::Success) check.limit = 0;
		check.held = nullptr;
	}
};

Result GuestTransfer(D2RL::PlayerHandle player, const Intent& intent) noexcept {
	if (intent.grid == C::SharedStash && !D2RL::HasItemServiceCapability(items, it::ItemServiceCapability::SharedStashWrite))
		return Result::Rejected;
	Job job {.player = player, .request = intent.seen,
	         .cell = {.structSize = it::ItemDestinationSize, .container = intent.grid, .placement = it::Placement::Exact,
	                  .x = intent.x, .y = intent.y, .sharedStashPage = intent.page}};
	Port port {job};
	if (!port.Held(intent.seen.id, intent.seen.code, intent.seen.quantity) ||
	    !stack_split::Splittable(port.source.code, port.source.quantity) ||
	    (intent.seen.target && port.TargetCount() != intent.targetCount)) return Result::Rejected;
	Inspect check {port};
	if (items->editNativeItem(ctx, port.source.handle, Inspect::Source, &check) != it::Result::Success ||
	    check.limit < 2) return Result::Rejected;
	job.limit = check.limit;
	job.request.quantity = port.source.quantity;
	const auto result = TransferOne(job.request, port);
	if (result == Result::IntegrityFailure || result == Result::RefreshFailed)
		plog::Warn("guest stack split suspended for this peer: %s",
		           result == Result::RefreshFailed ? "cursor refresh failed after commit" : "could not verify item counts");
	return result;
}

void Apply(const D2RL::PluginContext*, void* data) noexcept {
	const std::unique_ptr<Job> job(static_cast<Job*>(data));
	if (suspended.load()) return;
	Port port {*job};
	const auto result = TransferOne(job->request, port);
	if (result == Result::IntegrityFailure) {
		suspended = true;
		plog::Warn("direct split suspended: could not verify cursor or destination (source %u)", job->request.id);
	} else if (result == Result::RefreshFailed) {
		suspended = true;
		plog::Warn("direct split committed but cursor refresh failed; suspended");
	} else if (result == Result::Rejected && !warned.exchange(true)) {
		plog::Warn("direct split declined (stale cursor, destination or SDK refusal); no whole-stack retry");
	}
}

// Same tab numbering as inventory_lock.cpp::SharedPageOf. Leave special storage
// pages, advanced stash and remove-only tabs to their own placement policies.
bool Destination(Unit* player, void* bag, Unit* owner, uint8_t page, it::ItemDestination& cell) noexcept {
	if (owner == player) {
		if (page == 0) cell.container = C::Inventory;
		else if (page == 3) cell.container = C::Cube;
		else if (page == 4) cell.container = C::PersonalStash;
		else return false;
		return true;
	}
	if (!owner || page != 4 || At<uint32_t>(bag, 0) != 0x1020304 ||
	    !D2RL::HasItemServiceCapability(items, it::ItemServiceCapability::SharedStashWrite)) return false;
	uint32_t tab = 0, visited = 0;
	for (auto* node = At<const uint8_t*>(bag, 0x68); node && visited < 256; node = At<const uint8_t*>(node, 0x10), ++visited) {
		if (At<uint8_t>(node, 0x0a)) continue;
		if (At<uint32_t>(node, 0) == At<uint32_t>(owner, d2r::rva::UnitIdField)) {
			if (At<uint8_t>(node, 8) || tab >= pd2::affinity::FirstReservedPage) return false;
			cell.container = C::SharedStash;
			cell.sharedStashPage = tab;
			return true;
		}
		++tab;
	}
	return false;
}

bool TryPlace(void* grid, const int32_t* xy) noexcept {
	if (suspended.load() || !grid || !xy || !(GetAsyncKeyState(VK_CONTROL) & 0x8000) ||
	    xy[0] < 0 || xy[1] < 0 || xy[0] > 255 || xy[1] > 255) return false;
	Job job {};
	Info held {};
	if (inventory->getLocalPlayer(ctx, &job.player) != inv::Result::Success || !Cursor(job.player, held) ||
	    !held.runtimeId || !Ordinary(held) || !stack_split::Splittable(held.code, held.quantity)) return false;
	auto* player = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
	    d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	if (!player) return false;
	auto* bag = d2r::Engine<void* (*)(Unit*, const char*, int) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (!bag) return false;
	auto* source = cursorOf(bag);
	if (!source || At<uint32_t>(source, d2r::rva::UnitIdField) != held.runtimeId) return false;
	const auto isType = [source](int32_t type) { return d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(source, type) != 0; };
	if (stack_split::RefusedByType(isType) || isType(d2r::rva::ItemTypeMap)) return false;
	job.cell = {.structSize = it::ItemDestinationSize, .placement = it::Placement::Exact,
	            .x = static_cast<uint32_t>(xy[0]), .y = static_cast<uint32_t>(xy[1])};
	if (!Destination(player, bag, widgetOwner(grid), At<uint8_t>(grid, 0x630), job.cell)) return false;
	job.request = {held.runtimeId, held.code, held.quantity, 0};
	auto* target = atCell(grid, xy);
	if (target) {
		// Shared counts can be reported as zero by the SDK. Do not guess or debit against an unread count.
		if (job.cell.container == C::SharedStash || !g_stackEqualOriginal || !g_stackEqualOriginal(source, target)) return false;
		job.limit = ItemMaxStack(target);
		job.request.target = At<uint32_t>(target, d2r::rva::UnitIdField);
		if (!job.request.target || job.limit < 2 || held.quantity > ItemMaxStack(source)) return false;
	}
	// Pass only values to the game thread. A stale rapid click cannot debit the next stack.
	auto* pending = new (std::nothrow) Job(job);
	if (!pending) return true;
	const auto queued = threads->runOnGameThread(ctx, Apply, pending);
	if (queued == D2RL::Threads::Result::Success) return true;
	delete pending;
	if (queued != D2RL::Threads::Result::Unavailable) return true;
	Intent intent {.seen = job.request, .grid = job.cell.container, .page = job.cell.sharedStashPage,
	               .x = job.cell.x, .y = job.cell.y};
	if (target) Port::ReadQuantity(ctx, target, &intent.targetCount);
	return SendSplit(intent);
}

void GridClick(void* grid, const int32_t* xy) noexcept {
	if (!TryPlace(grid, xy)) original(grid, xy);
}

template<class Fn>
bool Resolve(const char* pattern, Fn& fn) noexcept {
	uint64_t offset = 0;
	if (sigscan::ScanUnique(ctx->exeBase, pattern, 0, &offset) != 1) return false;
	fn = d2r::Engine<Fn>(offset);
	return true;
}

bool Install(const D2RL::PluginContext* context) noexcept {
	ctx = context;
	if (ctx->QueryService(&inventory) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(inventory, D2RL::InventoryServiceRequiredSize) ||
	    ctx->QueryService(&items) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(items, D2RL::ItemServiceRequiredSize) ||
	    ctx->QueryService(&threads) != D2RL::ServiceQueryResult::Success || !D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRequiredSize)) return false;
	for (auto* sig : {&d2r::sig::ClientPlayer, &d2r::sig::LocalPlayerSlot, &d2r::sig::UnitInventory, &d2r::sig::ItemIsType, &d2r::sig::UnitStat})
		if (sig->state != sigscan::State::Ok) return false;
	if (!Resolve("48 83 ec 28 44 8b 81 c4 05 00 00 41 83 f8 ff 75 10 83 b9 c8 05 00 00 06 75 07 33 c0 48 83 c4 28", widgetOwner) ||
	    !Resolve("48 89 5c 24 20 56 41 56 41 57 48 83 ec 40 4c 8b fa 48 8b f1 33 db e8 ?? ?? ?? ?? 4c 8b f0 48", atCell) ||
	    !Resolve("40 53 48 83 ec 20 48 8b d9 48 85 c9 75 1b 88 4c 24 30 48 8d 4c 24 30 e8 ?? ?? ?? ?? 84 c0 74 2d cc 33 c0 48 83 c4 20 5b c3 "
	             "81 39 04 03 02 01 74 24 48 8d 4c 24 30 c6 44 24 30 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 81 3b 04 03 02 01 74 08 33 c0 48 83 c4 20 5b c3 48 8b 43 40", cursorOf)) return false;
	constexpr uint8_t entry[] = {0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
	const bool installed = sigscan::HookBySignature(ctx, "DirectStackGridClick",
	    "48 89 5c 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8d 6c 24 f0 48 81 ec 10 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 08 48 8b f2 48 8b f9 e8",
	    0, entry, sizeof(entry), GridClick, &original);
	if (installed) InstallChannel(ctx, threads, GuestTransfer);
	return installed;
}
}  // namespace
}  // namespace pd2::directsplit

static void InstallDirectSplit(const D2RL::PluginContext* context, pd2r::ItemReport& report) noexcept {
	report(pd2::directsplit::Install(context), "direct stack placement", " unavailable (using UI fallback)");
}
PD2R_ITEM_RULE(InstallDirectSplit, 240)
