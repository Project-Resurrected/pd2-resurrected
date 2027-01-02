// PD2's corruption in one press (ProjectDiablo.dll 0x366f40; docs/research/items/ir6-cube-rules.md). A corruption takes two
// rows: a roll row gives the item a hidden `corruptor` value and hands the Worldstone Shard back, then an outcome row
// (op 16 on that value) applies the corruption and takes the shard. PD2 runs the cube again right after a roll row,
// so both fire in one press. D2R runs one row per press; this hook on the executor runs the search and the executor
// once more after a roll row, under PD2's gate (0x364960): the cube holds a Worldstone Shard (`wss ` or `cwss`) and
// none of them is corrupted.
//
// PD2 tags the roll rows with its `ladder` column (2), which the merge cuts. They are the rows whose output carries a
// `corruptnum` mod with a range (1-1000 or 1-3000): exactly PD2's 24 tagged rows, checked against PD2's cubemain.
//
// PD2's Demonic Cube reroll (op 31, 0x3669b0) remakes a unique or set item from its own row and takes one Demonic Cube
// off the stack. On an op-31 row this hook does that through the PluginSDK instead of D2R's executor: one item
// transaction takes one Demonic Cube and the old item and makes the new one in the cube (with socketed items, the old
// item goes only once they are in the new one, #2770), on the old item's base, row,
// item level, sockets, socketed items, ethereal and identified state, quantity and durability, as PD2 keeps them. D2R's own
// once-per-game rule is skipped (AllowDuplicateUnique), as PD2's 0x103841d0 does. The executor is the hook point only
// because the SDK has no cube event. The SDK refuses item changes inside it (Busy) and names the local player only on
// the UI thread, so we keep that handle at LocalPlayerReady and resolve guest handles on the next game update.
//
// The merge ships the op-31 rows switched off, so D2R never runs them itself; this file switches them on after each
// table load, and only when its hook and the SDK services are in.
#include "cube_rules.h"
#include "part_registry.h"
#include "cube_stacks.h"
#include "cube_leftover.h"
#include "game_number.h"
#include "cube_reroll.h"

#include "pd2_engine.h"
#include "socket_rules.h"
#include "log.h"
#include "property_ids.h"

#include <D2RLPlugin/game_rules.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t StatCorrupted = 413;   // merged itemstatcost corrupted (PD2's 360)
constexpr uint32_t CodeShard = 0x20737377, CodeCubeShard = 0x73737763;  // 'wss ', 'cwss'
constexpr uint8_t OpReroll = 31;
constexpr uint32_t CodeDemonicCube = D2RL::Items::MakeItemCode("imrn");
constexpr uint32_t DataFlags = 4;  // 0x300a90 holds four data-table banks
constexpr int OutputMods = 5;

struct SearchResult {
	int32_t row;
	uint8_t found;
};

// The search's out: one {item, int32, int32} entry per output, the executor's last argument
struct MatchOut {
	uint64_t words[6];
};

using ExecutorFn = uint64_t (*)(Game* game, Unit* player, const uint8_t* record, MatchOut* out) noexcept;
using SearchFn = void (*)(SearchResult* result, Game* game, Unit* player, MatchOut* out) noexcept;

ExecutorFn g_executorOriginal = nullptr;
std::atomic<uint32_t> g_rollRows {0};
std::atomic<uint32_t> g_onePress {0};
std::atomic<uint32_t> g_rerolls {0};
const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::GameRuleService* g_rules = nullptr;
bool g_rerollReady = false;  // the hook and every service the reroll needs are in

// Calls `visit(item)` for each item in the player's cube until it returns false. Native, because it runs inside the
// executor on the pressing player's unit, and the SDK names only the local player, on the UI thread.
template <class Visit>
auto ForCubeItems(Unit* player, Visit visit) noexcept -> void {
	using namespace d2r::rva;
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return;
	}
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	for (Unit* item = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); item != nullptr;
	     item = next(item)) {
		if (d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item) == CubePageCube && !visit(item)) {
			return;
		}
	}
}

auto IsRollRow(const uint8_t* record) noexcept -> bool {
	using namespace d2r::rva;
	for (int m = 0; m < OutputMods; ++m) {
		const uint8_t* mod = record + CubeOutMods + m * CubeModSize;
		const int32_t prop = At<int32_t>(mod, 0);
		if (prop == -1) {
			return false;
		}
		static const int32_t propCorruptNum = propids::Resolve("corruptnum");  // by code (#1371); -1 never matches here
		if (prop == propCorruptNum && At<int16_t>(mod, 6) != At<int16_t>(mod, 8)) {
			return true;
		}
	}
	return false;
}

// PD2's 0x364960: a Worldstone Shard is in the cube and none in it is corrupted.
auto ShardReady(Unit* player) noexcept -> bool {
	bool shard = false, corrupted = false;
	ForCubeItems(player, [&](Unit* item) noexcept {
		const uint32_t code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item);
		if (code == CodeShard || code == CodeCubeShard) {
			shard = true;
			corrupted = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatCorrupted, 0) != 0;
		}
		return !corrupted;
	});
	return shard && !corrupted;
}

namespace items = D2RL::Items;

struct CubeScan {
	items::ItemInfo target {};
	items::ItemInfo cubes {};
	pd2::reroll::Inputs inputs {};
};

auto ScanCube(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* scan = static_cast<CubeScan*>(user);
	scan->inputs.Add(item->code == CodeDemonicCube, item->runtimeId, item->quantity);
	if (item->code == CodeDemonicCube) {
		scan->cubes = *item;
	} else if (item->quality == items::Quality::Set || item->quality == items::Quality::Unique) {
		scan->target = *item;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

// The SDK refuses a quantity on an item that does not stack (InvalidArgument), and ItemInfo gives such an item
// quantity 1, the same as a stack of one.
auto Stacks(const items::ItemInfo& item) noexcept -> bool {
	uint32_t maximum = 0;
	return g_rules->getTotalMaxStack(g_context, item.handle, &maximum) == D2RL::GameRules::Result::Success && maximum > 1;
}

// The old item as a new roll of the same row: everything PD2's 0x3669b0 carries over (top of file).
auto RerollSpec(const items::ItemInfo& old) noexcept -> items::ItemCreateSpec {
	// The flag is for Unique rows only; set items have no once-per-game rule.
	return {.structSize = items::ItemCreateSpecSize,
	        .flags = old.quality == items::Quality::Unique ? items::ItemCreateFlagBit(items::ItemCreateFlag::AllowDuplicateUnique) : 0,
	        .code = old.code,
	        .quality = old.quality,
	        .qualityRecordId = static_cast<uint32_t>(old.qualityRecordId),
	        .itemLevel = old.itemLevel,
	        .seedMode = items::SeedMode::Random,
	        .quantity = Stacks(old) ? static_cast<uint32_t>(old.quantity) : items::DefaultValue,
	        .durability = old.maximumDurability > 0 ? static_cast<uint32_t>(old.durability) : items::DefaultValue,
	        .socketCount = old.socketCount,
	        .stateFlags = old.stateFlags & items::AllItemStates,
	        .destination = {.structSize = items::ItemDestinationSize,
	                        .container = items::ItemContainer::Cube,
	                        .placement = items::Placement::Automatic}};
}

// The old item's socketed items move to the new one, as PD2's 0x3669b0 moves them. Native: the SDK's socket policies
// only refuse or destroy them, and has no move for them. The item pointers come from editNativeItem.
constexpr int MaxSocketed = 6;
// The widest `sock` range in the tables has 3 values, so 32 misses in a row come about once in 400,000 presses. A count
// the row can never roll (a fixed `sock`, sockets added some other way) spends all 32 tries, then is refused as before.
constexpr int MaxSocketRolls = 32;

struct Socketed {
	Unit* items[MaxSocketed] {};
	int count = 0;
	bool ok = false;
};

// Takes them out (inventory and stat list); takes none when there are more than MaxSocketed.
void TakeSocketed(const D2RL::PluginContext*, void* native, void* user) noexcept {
	using namespace d2r::rva;
	auto& taken = *static_cast<Socketed*>(user);
	auto* item = static_cast<Unit*>(native);
	if (void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(item, __FILE__, __LINE__)) {
		const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
		for (Unit* s = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); s != nullptr; s = next(s)) {
			if (taken.count == MaxSocketed) {
				return;
			}
			taken.items[taken.count++] = s;
		}
	}
	for (int i = 0; i < taken.count; ++i) {
		d2r::Engine<void (*)(Unit*, Unit*) noexcept>(d2r::sig::StatListUnlink)(nullptr, taken.items[i]);
		d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::InventoryRemove)(taken.items[i]);
	}
	taken.ok = true;
}

// Counts them natively: ItemInfo.socketedItemCount reads 0 for the ones PutSocketed places (#2770) and for a reloaded
// runeword (toolkit knowledge/runeword-stat-list.md), so a second press would destroy them with the old item.
void CountSocketed(const D2RL::PluginContext*, void* native, void* user) noexcept {
	using namespace d2r::rva;
	auto& count = *static_cast<int*>(user);
	if (void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(static_cast<Unit*>(native), __FILE__, __LINE__)) {
		const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
		for (Unit* s = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); s != nullptr; s = next(s)) {
			++count;
		}
	}
}

struct Recipient {
	Game* game;
	Unit* player;
};

void Send(Recipient to, Unit* item, uint32_t itemFlags, uint32_t commandFlags) noexcept {
	using namespace d2r::rva;
	d2r::Engine<void (*)(Game*, Unit*, Unit*, uint32_t, uint32_t, int32_t, uint8_t, uint8_t, uint32_t) noexcept>(d2r::sig::SendItem)(
		to.game, to.player, item, itemFlags, commandFlags, At<int32_t>(item, UnitMode),
		d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item), d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemStorePage)(item),
		d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(item));
}

struct PutBack {
	const Socketed* taken;
	Recipient to;  // the client saw them leave (the new item); a put-back into the old item tells it nothing
	int placed = 0;
	Socketed rest;  // the ones the parent refused, in order
};

// Into the parent's sockets in their old order, as 0x46eb00 places them, with its SocketFillerMods step (pd2_engine.h):
// the take-out's InventoryRemove leaves a gem or rune without its magic list (#2689; freed on loader 1.4), so its gems.txt
// mods are applied again (#2312). A jewel keeps its own list; the same call only links it. Through #450's hook, so the
// filler is marked compact and the next save and load apply its mods once.
void PutSocketed(const D2RL::PluginContext*, void* native, void* user) noexcept {
	using namespace d2r::rva;
	auto& put = *static_cast<PutBack*>(user);
	auto* parent = static_cast<Unit*>(native);
	const auto inventoryOf = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory);
	if (inventoryOf(parent, __FILE__, __LINE__) == nullptr) {
		d2r::Engine<void (*)(Unit*) noexcept>(d2r::sig::CreateInventory)(parent);
	}
	void* inventory = inventoryOf(parent, __FILE__, __LINE__);
	for (int i = 0; i < put.taken->count; ++i) {
		Unit* s = put.taken->items[i];
		if (inventory == nullptr || d2r::Engine<int32_t (*)(void*, Unit*, int32_t) noexcept>(d2r::sig::PlaceInSocket)(inventory, s, 1) == 0) {
			put.rest.items[put.rest.count++] = s;
			continue;
		}
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetObjectMode)(s, ItemModeSocketed);
		d2r::Engine<void (*)(Unit*, uint8_t) noexcept>(d2r::sig::SetItemStorePage)(s, 0);
		d2r::Engine<void (*)(Unit*, uint8_t) noexcept>(d2r::sig::SetItemPage)(s, 0xff);
		d2r::Engine<void (*)(uint8_t, Unit*, Unit*, int32_t) noexcept>(d2r::sig::SocketFillerMods)(
			d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(parent), s, parent, 0);
		++put.placed;
		MarkSocketedCompact(s);  // the hook may be off (bytes differ); gems socketed before #450 still need the flag
		if (put.to.player != nullptr) {
			Send(put.to, s, 0, 2);
		}
	}
	if (put.to.player != nullptr) {
		Send(put.to, parent, 1, 0);
	}
}

// Returns the ones the parent did not take: all of them when the SDK refuses the edit.
auto Put(D2RL::ItemHandle parent, const Socketed& taken, Recipient to) noexcept -> Socketed {
	PutBack put {.taken = &taken, .to = to};
	if (taken.count > 0 && g_items->editNativeItem(g_context, parent, PutSocketed, &put) != items::Result::Success) {
		return taken;
	}
	return put.rest;
}

// One transaction, tried again while the SDK refuses a socket count the row's own `sock` range missed: a row with a
// range rolls it, and the SDK refuses an exact count that roll missed (Unsupported, #2769; editItem cannot change it
// either). A refused transaction changes nothing, so each try rolls anew.
auto Make(D2RL::PlayerHandle player, const items::TransactionInput* inputs, uint32_t inputCount, const items::ItemCreateSpec& spec,
          D2RL::ItemHandle& made) noexcept -> items::Result {
	const items::Transaction transaction {.structSize = items::TransactionSize,
	                                      .player = player,
	                                      .inputCount = inputCount,
	                                      .outputCount = 1,
	                                      .inputs = inputs,
	                                      .outputs = &spec,
	                                      .outputItems = &made,
	                                      .outputCapacity = 1};
	items::Result status;
	int tries = 0;
	do {
		items::TransactionResult result {.structSize = items::TransactionResultSize};
		status = g_items->executeTransaction(g_context, &transaction, &result);
	} while (status == items::Result::Unsupported && spec.socketCount > 0 && ++tries < MaxSocketRolls);
	if (status == items::Result::Unsupported && spec.socketCount > 0) {
		plog::Info("reroll: refused, the row did not roll %u sockets in %d tries", spec.socketCount, MaxSocketRolls);
	}
	return status;
}

// An item with socketed items (#2770). The new item is made first, paid with one Demonic Cube, while the old one still
// holds them, so a refused press changes nothing. They then move into the new item; any it refuses go back into the old
// one, which is destroyed only when it is empty, so no step leaves a socketed item outside an item.
void RerollSocketed(Recipient to, D2RL::PlayerHandle player, const items::ItemInfo& old, D2RL::ItemHandle cubes, items::ItemCreateSpec spec) noexcept {
	const items::TransactionInput pay[] {{.item = cubes, .quantity = 1, .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty}};
	D2RL::ItemHandle newItem = D2RL::InvalidItemHandle;
	items::Result status = Make(player, pay, 1, spec, newItem);
	if (status != items::Result::Success && status != items::Result::Unsupported) {
		// the old item still fills the cube: the inventory holds the new one until the old one is gone
		spec.destination.container = items::ItemContainer::Inventory;
		status = Make(player, pay, 1, spec, newItem);
	}
	if (status != items::Result::Success) {
		plog::Info("reroll: refused (%u), no room for the new item?", static_cast<uint32_t>(status));
		return;
	}
	Socketed taken;
	if (g_items->editNativeItem(g_context, old.handle, TakeSocketed, &taken) != items::Result::Success || !taken.ok) {
		// none left the old item (TakeSocketed takes none past MaxSocketed); the player keeps both, the cube is spent
		plog::Warn("reroll: could not take out the socketed items; the old item stays beside the new one");
		return;
	}
	const Socketed rest = Put(newItem, taken, to);
	if (rest.count > 0) {
		// shortcut: the player keeps the old item with the refused ones and the new item with the rest (no loss, one
		// extra item); unlikely, since the new item has exactly the old one's sockets. Upgrade to an undo if ever seen.
		const Socketed lost = Put(old.handle, rest, {});
		plog::Warn("reroll: the new item refused %d of %d socketed items; the old item keeps them (%d not placed)", rest.count,
		           taken.count, lost.count);
		return;
	}
	if (g_items->destroyItem(g_context, player, old.handle, items::SocketedItemPolicy::RejectIfNotEmpty) != items::Result::Success) {
		plog::Warn("reroll: the old item could not be destroyed and stays beside the new one");
		return;
	}
	++g_rerolls;
	if (spec.destination.container == items::ItemContainer::Inventory) {
		const items::ExistingItemOperation move {.structSize = items::ExistingItemOperationSize,
		                                         .kind = items::ExistingItemOperationKind::Move,
		                                         .item = newItem,
		                                         .move = {.destination = {.structSize = items::ItemDestinationSize,
		                                                                  .container = items::ItemContainer::Cube,
		                                                                  .placement = items::Placement::Automatic}}};
		const items::ExistingItemTransaction into {.structSize = items::ExistingItemTransactionSize,
		                                           .player = player,
		                                           .operationCount = 1,
		                                           .operations = &move};
		items::ExistingItemTransactionResult moved {.structSize = items::ExistingItemTransactionResultSize};
		g_items->executeExistingItemTransaction(g_context, &into, &moved);  // refused: it stays in the inventory
	}
}

namespace cl = pd2::cubeleftover;

struct Press {
	uint32_t gameId;
	int32_t number;  // d2r::GameNumber
	uint32_t playerId;
	const uint8_t* record;
	cl::Owner owner;
	pd2::reroll::Inputs inputs;
};

cl::Gate<Press> g_gate;  // executor and job on the same game thread, never retain native units
std::atomic<D2RL::PlayerHandle> g_local {D2RL::InvalidPlayerHandle};

void OnSession(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	const bool ready = event && event->kind == D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady &&
	                   g_inventory->getLocalPlayer(context, &player) == D2RL::Inventory::Result::Success;
	g_local = ready ? player : D2RL::InvalidPlayerHandle;
}

auto NativeInputs(Unit* player) noexcept -> pd2::reroll::Inputs {
	using namespace d2r::rva;
	pd2::reroll::Inputs inputs {};
	ForCubeItems(player, [&](Unit* item) noexcept {
		const bool cube = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item) == CodeDemonicCube;
		const int32_t qty = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatQuantity, 0);
		inputs.Add(cube, At<uint32_t>(item, UnitIdField), cube || qty > 0 ? qty : 1);
		return inputs.count <= 2;
	});
	return inputs;
}

auto StillMatches(Game* game, Unit* player, const uint8_t* record, MatchOut& out) noexcept -> bool {
	SearchResult result {};
	d2r::Engine<SearchFn>(d2r::sig::CubeRecipeSearch)(&result, game, player, &out);
	return result.found != 0 &&
	       d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::CubeRecipe)(d2r::DataFlag(game), result.row) == record;
}

void ApplyReroll(const Press& press) noexcept {
	Game* game = nullptr;
	Unit* unit = CubePresser(press.gameId, press.number, press.playerId, game);
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (press.owner == cl::Owner::Local) {
		player = g_local.load();
	} else if (!RemotePlayerHandle(g_context, game, press.playerId, &player)) {
		return;
	}
	MatchOut out {};
	if (!cl::JobRuns(game != nullptr, unit != nullptr, player != D2RL::InvalidPlayerHandle) ||
	    !press.inputs.Matches(NativeInputs(unit)) || !StillMatches(game, unit, press.record, out)) {
		return;
	}
	CubeScan scan;
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize,
	                                          .containerMask = items::ContainerBit(items::ItemContainer::Cube)};
	if (const auto listed = g_inventory->forEachInventoryItem(g_context, player, &filter, ScanCube, &scan);
	    listed != D2RL::Inventory::Result::Success) {
		plog::Info("reroll: could not read the cube (%u)", static_cast<uint32_t>(listed));
		return;
	}
	const items::ItemInfo& old = scan.target;
	// A client-reported id alone cannot authorize a debit. Both SDK handles must
	// belong to the exact two items in the server presser's cube, even after a reconnect. The local player may leave meanwhile.
	if (!press.inputs.Matches(scan.inputs) || old.handle == D2RL::InvalidItemHandle ||
	    scan.cubes.handle == D2RL::InvalidItemHandle || (press.owner == cl::Owner::Local && g_local != player)) {
		return;
	}
	int socketed = 0;
	if (g_items->editNativeItem(g_context, old.handle, CountSocketed, &socketed) != items::Result::Success) {
		plog::Info("reroll: refused, could not read the socketed items");
		return;
	}
	if (socketed > MaxSocketed) {
		plog::Info("reroll: refused, %d socketed items (more than %d)", socketed, MaxSocketed);
		return;
	}
	if (socketed > 0) {
		RerollSocketed({game, unit}, player, old, scan.cubes.handle, RerollSpec(old));
		return;
	}
	const items::TransactionInput inputs[] {
		// The whole stack (ItemInfo gives 1 for an item that does not stack): a quantity below it only debits the old one.
		{.item = old.handle, .quantity = static_cast<uint32_t>(old.quantity), .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty},
		{.item = scan.cubes.handle, .quantity = 1, .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty}};
	D2RL::ItemHandle newItem = D2RL::InvalidItemHandle;
	if (Make(player, inputs, 2, RerollSpec(old), newItem) == items::Result::Success) {
		++g_rerolls;
	}
}

void RerollNow(const D2RL::PluginContext*, void* user) noexcept {
	if (const auto press = g_gate.Take(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(user)))) {
		ApplyReroll(*press);
	}
}

// The native executor never consumes op 31. Only the deferred host job can pay.
auto Reroll(Game* game, Unit* player, const uint8_t* record) noexcept -> uint64_t {
	if (!g_rerollReady || !CubeJobLookups()) {
		return 0;
	}
	const uint32_t id = At<uint32_t>(player, d2r::rva::UnitIdField);
	const auto owner = cl::OwnerOf(id, CubeLocalPlayerId(game), RemotePlayerNamed(id));
	const auto inputs = NativeInputs(player);
	if (owner == cl::Owner::Unknown || (owner == cl::Owner::Local && g_local == D2RL::InvalidPlayerHandle) || !inputs.Valid()) {
		return 0;
	}
	const int32_t number = d2r::GameNumber(game);
	const uint32_t ticket = g_gate.Begin(number, id, cl::Now(),
	                                     {At<uint16_t>(game, d2r::rva::GameIdField), number, id, record, owner, inputs});
	if (ticket == 0) {
		return 0;
	}
	if (g_threads->runOnGameThread(g_context, RerollNow, reinterpret_cast<void*>(static_cast<uintptr_t>(ticket))) !=
	    D2RL::Threads::Result::Success) {
		g_gate.Take(ticket);
	}
	return 0;
}

// PD2's quiver tiers (#1438): D2R's misc table has no normcode/ubercode/ultracode columns, so the cube's bas/exc/eli tests and
// "useitem,mod,exc|eli" see no tier for a quiver. The items record holds them for every item (normcode +0x84, ubercode +0x88,
// ultracode +0x8c, as weapons and armor); misc rows leave them 0, so this writes PD2's links after each table load.
// Native: the SDK's table views are read-only.
constexpr int ItUberCode = 0x88, ItUltraCode = 0x8c;
constexpr const char* QuiverTiers[2][3] = {{"aqv", "aqv2", "aqv3"}, {"cqv", "cqv2", "cqv3"}};

void LinkQuiverTiers() noexcept {
	using namespace d2r::rva;
	const D2RL::DataTableService* tables = nullptr;
	if (g_context->QueryService(&tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(tables, D2RL::DataTableServiceRequiredSize)) {
		plog::Warn("quiver tiers: no data table service");
		return;
	}
	int linked = 0;
	for (uint32_t flag = 0; flag < DataFlags; ++flag) {
		D2RL::DataTables::TableView view {.structSize = D2RL::DataTables::TableViewSize};
		if (d2r::Engine<void* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(flag) == nullptr ||
		    tables->getTable(g_context, static_cast<D2RL::DataTables::Bank>(flag), D2RL::DataTables::TableId::Items, &view) !=
		        D2RL::DataTables::Result::Success) {
			continue;
		}
		for (uint32_t i = 0; i < view.rowCount; ++i) {
			auto* row = const_cast<uint8_t*>(d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(flag, static_cast<int32_t>(i)));
			if (row == nullptr) {
				continue;
			}
			for (const auto& tier : QuiverTiers) {
				for (const char* code : tier) {
					if (At<uint32_t>(row, ItCode) == items::MakeItemCode(code[0], code[1], code[2], code[3] != 0 ? code[3] : ' ')) {
						*reinterpret_cast<uint32_t*>(row + ItNormCode) = items::MakeItemCode(tier[0][0], tier[0][1], tier[0][2]);
						*reinterpret_cast<uint32_t*>(row + ItUberCode) = items::MakeItemCode(tier[1][0], tier[1][1], tier[1][2], tier[1][3]);
						*reinterpret_cast<uint32_t*>(row + ItUltraCode) = items::MakeItemCode(tier[2][0], tier[2][1], tier[2][2], tier[2][3]);
						++linked;
					}
				}
			}
		}
	}
	if (linked < 10) {
		plog::Warn("quiver tiers: only %d of 10 records linked", linked);
	} else {
		plog::Info("quiver tiers: %d records linked", linked);
	}
}

// Switches the op-31 rows on after each table load (top of file). Native: the SDK's table views are read-only.
void __cdecl EnableRerollRows(const D2RL::PluginContext*, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	using namespace d2r::rva;
	int enabled = 0;
	for (uint32_t flag = 0; flag < DataFlags; ++flag) {
		if (d2r::Engine<void* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(flag) == nullptr) {
			continue;
		}
		const int32_t rows = d2r::Engine<int32_t (*)(uint32_t) noexcept>(d2r::sig::CubeRecipeCount)(flag);
		for (int32_t i = 0; i < rows; ++i) {
			auto* row = const_cast<uint8_t*>(d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::CubeRecipe)(flag, i));
			if (row != nullptr && row[CubeOp] == OpReroll) {
				row[CubeEnabled] = 1;
				++enabled;
			}
		}
	}
	plog::Info("reroll: %d demonic cube rows switched on", enabled);
	LinkQuiverTiers();
}

template <class Service>
auto Query(const D2RL::PluginContext* context, const Service*& service, bool (*has)(const Service*, uint32_t),
           uint32_t required) noexcept -> bool {
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, required)) {
		service = nullptr;
	}
	return service != nullptr;
}

// The executor hook's body past the reroll; cube_stacks' job runs it too (RunCubeRecipe)
auto Transmute(Game* game, Unit* player, const uint8_t* record, MatchOut* out) noexcept -> uint64_t {
	if (!KeepCubeLeftovers(game, player, record)) {
		return 0;
	}
	const uint64_t made = g_executorOriginal(game, player, record, out);
	if (game == nullptr || player == nullptr || record == nullptr || !IsRollRow(record)) {
		return made;
	}
	++g_rollRows;
	if (!ShardReady(player)) {
		return made;
	}
	// Through core-events' hook, so op 30 blocks still apply to the second search
	SearchResult result {};
	MatchOut again {};
	d2r::Engine<SearchFn>(d2r::sig::CubeRecipeSearch)(&result, game, player, &again);
	if (result.found == 0) {
		return made;
	}
	const uint8_t* outcome =
		d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::CubeRecipe)(d2r::DataFlag(game), result.row);
	if (outcome == nullptr) {
		return made;
	}
	if (!KeepCubeLeftovers(game, player, outcome)) {
		return made;
	}
	++g_onePress;
	g_executorOriginal(game, player, outcome, &again);
	return made;
}

auto CubeExecute(Game* game, Unit* player, const uint8_t* record, MatchOut* out) noexcept -> uint64_t {
	if (game != nullptr && player != nullptr && record != nullptr && record[d2r::rva::CubeOp] == OpReroll) {
		return Reroll(game, player, record);
	}
	return Transmute(game, player, record, out);
}

}  // namespace

auto RunCubeRecipe(Game* game, Unit* player, const uint8_t* record) noexcept -> bool {
	if (g_executorOriginal == nullptr) {
		return false;
	}
	// Through core-events' hook, as D2R's own press runs it
	MatchOut out {};
	if (!StillMatches(game, player, record, out)) {
		return false;
	}
	Transmute(game, player, record, &out);
	MakeCubeLeftovers();  // after the second corruption step: a wss leftover made sooner breaks its outcome row's match
	return true;
}

auto InstallCubeRules(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	using namespace d2r::rva;
	g_context = context;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const bool services = Query(context, g_items, D2RL::HasItemServiceField, D2RL::ItemServiceRequiredSize) &
	                      Query(context, g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRequiredSize) &
	                      Query(context, g_inventory, D2RL::HasInventoryServiceField, D2RL::InventoryServiceRequiredSize) &
	                      Query(context, g_rules, D2RL::HasGameRuleServiceField, D2RL::GameRuleServiceRequiredSize) &
	                      Query(context, lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRequiredSize);
	const bool hook = context->InstallInlineHook(d2r::sig::CubeExecutor.rva, CubeExecutorEntry, sizeof(CubeExecutorEntry),
	                                             CubeExecute, &g_executorOriginal);
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = EnableRerollRows};
	D2RL::Lifecycle::ListenerHandle listening = D2RL::Lifecycle::InvalidHandle;
	bool session = hook && services;
	for (const auto kind : {D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
		const D2RL::Lifecycle::GameplayEventListener event {
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = kind, .callback = OnSession};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		session = session && lifecycle->registerGameplayEventListener(context, &event, &handle) == D2RL::Lifecycle::Result::Success;
	}
	g_rerollReady = session &&
	                lifecycle->registerDataTablesLoadedListener(context, &listener, &listening) == D2RL::Lifecycle::Result::Success;
	std::snprintf(report, reportSize, "corruption in one press, demonic cube reroll%s%s", hook ? "" : " FAILED (bytes differ)",
	              g_rerollReady ? "" : " (reroll off: its rows stay off; a service or the table listener is missing)");
	return hook ? 1 : 0;
}

auto CubeRuleCount() noexcept -> int {
	return 1;
}

auto CubeRuleCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "corruption roll rows %u, one-press outcomes %u, rerolls %u", g_rollRows.load(),
	              g_onePress.load(), g_rerolls.load());
}

namespace {

parts::PartReg g_part(60, "cube", parts::Counted<InstallCubeRules, CubeRuleCount>);
parts::CountersReg g_counters(40, CubeRuleCounters);

}  // namespace
