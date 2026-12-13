// The Sacrifice Altar's panel (#1192). PD2's altar takes a corrupted amulet through a panel; this is the D2R version,
// built only on SDK services: a 1x1 custom player page (InventoryService) bound to the grid of a left panel
// (PanelService, layout files/data/global/ui/layouts/core-maps/SacrificeAltarhd.json), the buttons caught as UI messages
// (SharedEventService), and the item work as item transactions (ItemService).
//
// Pad focus (#1456): a world open skips D2R's controller steps, so after the open the frame callback repeats what the
// stash panel does when it opens in pad mode (BankPanel open handler, 93847 0x23cc40), by signature, and B closes the
// panel through its own vtable copy (AltarOnMessage). docs/research/controller/altar-world-focus.md.
//
// Flow: the altar's operate (lucion.cpp) opens the panel. Confirm moves the amulet from the page to the inventory, runs
// Desecrate on it there (lucion.cpp; a failed roll makes the brick) and closes every panel. The X and Escape just
// close the panel: a frame watcher returns any amulet left on the page, which also covers a save-and-exit with the
// slot filled.
// TCP guests use the same page. Only the host grants a panel and executes its item transactions.
#include "altar_panel.h"

#include "altar_page.h"
#include "ubers/altar_session.h"

#include "pd2_engine.h"
#include "log.h"
#include "lucion.h"
#include "sig.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <new>

#include <windows.h>

namespace {

namespace items = D2RL::Items;
namespace inv = D2RL::Inventory;
namespace life = D2RL::Lifecycle;
namespace panels = D2RL::Panels;
using d2r::At;

constexpr char PanelId[] = "SacrificeAltar";
constexpr char SlotName[] = "core-maps/AltarSlot";
constexpr char ConfirmText[] = "core-maps/AltarConfirm";
constexpr uint32_t WatchFrames = 30;

constexpr char FullPanelName[] = "core-maps/SacrificeAltar";
constexpr uint32_t FocusWaitFrames = 120;

// D2R's own pieces of the stash's pad open, found by signature (93847 RVAs for reference only). Any miss leaves the
// panel without pad focus, as before.
// 93847: 0x858050, void (panel): the focus manager takes the open panel
sigscan::Entry FocusPanel {"PanelFocus", "altar", sigscan::Kind::Code, 0, 0,
                           "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 48 83 c4 20 5b e9 ?? ?? ?? ?? cc cc 48 89 5c 24 10"};
// 93847: 0x846170, void* (name): PanelManager::FetchPanel
sigscan::Entry FetchPanel {"PanelFetch", "altar", sigscan::Kind::Code, 0, 0, "48 8b d1 48 8b 0d ?? ?? ?? ?? 48 85 c9 0f 85 ?? ?? ?? ??"};
// 93847: 0x8d540, void (): clears the held movement and button state
sigscan::Entry ResetInput {"InputReset", "altar", sigscan::Kind::Code, 0, 0,
                           "8b 0d ?? ?? ?? ?? 33 c0 89 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 88 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 88 05 ?? ?? ?? ?? c7 05 ?? ?? ?? ?? 10 00 00 00 c7 05 ?? ?? ?? ?? 10 00 00 00 e9 ?? ?? ?? ??"};
// 93847: 0x77e10, bool (): the pad is the input in use
sigscan::Entry PadMode {"PadMode", "altar", sigscan::Kind::Code, 0, 0, "48 83 ec 28 e8 ?? ?? ?? ?? 80 b8 c8 0d 00 00 00 75 10"};
// 93847: 0x857c00, void (panel): clears the panel's focus (the UI switcher does it to the old panel)
sigscan::Entry ClearFocus {"PanelFocusClear", "altar", sigscan::Kind::Code, 0, 0,
                           "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 48 83 c4 20 5b e9 ?? ?? ?? ?? cc cc 48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 49 8b f8"};
// 93847: 0x846020, void* (): the focus manager; its +0x198 is the focused panel
sigscan::Entry FocusManager {"FocusManager", "altar", sigscan::Kind::Code, 0, 0,
                             "48 83 ec 28 48 8b 05 ?? ?? ?? ?? 48 85 c0 75 1a 48 8d 4c 24 30 88 44 24 30 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b 05 ?? ?? ?? ?? 48 8b 80 d0 00 00 00"};
// 93847: 0x1f6e50 (overlay, int), 0x1f5d60 (overlay), 0x1f5a80 (overlay, legend): the ControllerOverlay's refresh calls
sigscan::Entry OverlayA {"OverlayA", "altar", sigscan::Kind::Code, 0, 0, "48 89 74 24 10 57 48 83 ec 20 8b f2 48 8d 15 ?? ?? ?? ??"};
sigscan::Entry OverlayB {"OverlayB", "altar", sigscan::Kind::Code, 0, 0, "40 56 57 41 57 48 83 ec 20 48 8b f1"};
sigscan::Entry OverlayC {"OverlayC", "altar", sigscan::Kind::Code, 0, 0,
                         "40 55 57 41 56 48 8b ec 48 81 ec 80 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 f8"};
// 93847: 0x868230, void (focus manager, widget): focuses the widget and its panel
sigscan::Entry FocusWidget {"WidgetFocus", "altar", sigscan::Kind::Code, 0, 0,
                            "48 89 5c 24 18 56 48 83 ec 20 48 8b da 48 8b f1 48 85 d2 75 1e 48 8d 4c 24 38 88 54 24 38 e8 ?? ?? ?? ?? 84 c0 74 43 cc"};
// 93847: 0x855c90, void* (widget, name): the named child widget, searched down the tree
sigscan::Entry FindChild {"WidgetFind", "altar", sigscan::Kind::Code, 0, 0,
                          "40 53 55 56 57 41 54 48 83 ec 20 4c 89 7c 24 68 48 8b f2 48 8b f9 e8 ?? ?? ?? ?? 44 0f b6 80 18 01 00 00"};
// 93847: 0x8460d0, bool (): the message being dispatched is already handled
sigscan::Entry MessageHandled {"MessageHandled", "altar", sigscan::Kind::Code, 0, 0,
                               "48 8b 05 ?? ?? ?? ?? 48 85 c0 74 08 0f b6 80 b8 00 00 00 c3 c3"};
// 93847: 0x843fc0, void (): marks the message being dispatched handled
sigscan::Entry MarkHandled {"MessageMarkHandled", "altar", sigscan::Kind::Code, 0, 0,
                            "48 8b 05 ?? ?? ?? ?? 48 85 c0 74 07 c6 80 b8 00 00 00 01 c3"};
sigscan::Entry* const FocusSigs[] = {&FocusPanel, &FetchPanel,  &ResetInput,  &PadMode,        &ClearFocus,  &FocusManager, &OverlayA,
                                     &OverlayB,   &OverlayC,    &FocusWidget, &FindChild,      &MessageHandled, &MarkHandled};
bool g_focusSigs = false;
bool g_focusPending = false;  // UI thread only
uint32_t g_focusWait = 0;
uint32_t g_focusReady = 0;  // frames both panels have been active
uint32_t g_focusStage = 0;  // 0: overlay not asked for yet, 1: waiting for it
void* g_focusedPanel = nullptr;
bool g_padOpen = false;     // UI thread: a pad open asked for the ControllerOverlay, so a close must undo it

const D2RL::PluginContext* g_context = nullptr;
const D2RL::PanelService* g_panels = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
D2RL::Panels::RegistrationHandle g_panel = D2RL::Panels::InvalidHandle;
const uint32_t AmuletCode = items::MakeItemCode('a', 'm', 'u');

using Use = altar::Grant;
struct Job {
	uintptr_t serial {};
	event_players::Session session {};
	Use use {};
	altar::Peer peer {};
	uint16_t message {};
	altar::Command cmd {};
};
std::array<Job, 32> g_jobs {};

struct Selection {
	Use use;
	D2RL::PlayerHandle player;
	uintptr_t serial;
	uint32_t runtimeId = UINT32_MAX;
	bool confirmQueued = false;
};

struct ReturnRequest {
	D2RL::PlayerHandle player;
	uint32_t runtimeId;
	uintptr_t serial;
};

// Queue payloads carry serials so a canceled task cannot pick up a later request.
std::mutex g_requestMutex;
uintptr_t g_nextSerial = 0;
Selection g_selection {};
ReturnRequest g_return {};
std::atomic<uint64_t> g_session {0};
uint32_t g_localPlayerId = life::InvalidUnitId;  // UI thread only
uint32_t g_frames = 0;
std::atomic<uint32_t> g_opened {0}, g_confirmed {0}, g_returned {0};
// Read only by the explicit status command. No logging from the watcher.
std::atomic<uint32_t> g_closedChecks {0}, g_seen {0}, g_returnRuns {0}, g_moves {0};
std::atomic<int> g_lastQueue {-1}, g_lastMove {-1};

auto CurrentSelection() noexcept -> Selection {
	const std::lock_guard lock {g_requestMutex};
	return g_selection;
}

void InvalidateSelection() noexcept {
	Selection selected;
	{
		const std::lock_guard lock {g_requestMutex};
		selected = g_selection;
		g_selection = {};
	}
	if (selected.use.ticket && !selected.confirmQueued) {
		const altar::Command cancel {selected.use.ticket};
		event_players::Send(0, altar::Cancel, &cancel, sizeof cancel);
	}
}

auto PanelState() noexcept -> panels::PresentationState {
	panels::PanelInfo info {.structSize = panels::PanelInfoSize};
	return g_panels->getPanelInfo(g_context, g_panel, &info) == panels::Result::Success
		? info.presentationState : panels::PresentationState::Unknown;
}

void OnSession(const D2RL::PluginContext*, const life::GameplayEvent* event, void*) noexcept {
	const bool left = event->kind == life::GameplayEventKind::GameLeft;
	g_session.store(left ? 0 : event->sessionGeneration);
	g_localPlayerId = left ? life::InvalidUnitId : event->playerId;
	const std::lock_guard lock {g_requestMutex};
	g_selection = {};
	g_jobs = {};
	g_return = {};
}

// The amulet on a custom page. charm-inv's page holds charms only, so the amulet code finds ours.
auto FindAmulet(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> inv::IterationAction {
	if (item->code == AmuletCode) {
		*static_cast<items::ItemInfo*>(user) = *item;
		return inv::IterationAction::Stop;
	}
	return inv::IterationAction::Continue;
}

auto SlotInfo(D2RL::PlayerHandle player) noexcept -> items::ItemInfo {
	items::ItemInfo amulet {};
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize,
	                              .containerMask = items::ContainerBit(items::ItemContainer::CustomPage)};
	if (g_inventory->forEachInventoryItem(g_context, player, &filter, FindAmulet, &amulet) != inv::Result::Success) return {};
	return amulet;
}

// Game thread: the amulet back into the inventory, same handle and identity
auto MoveToInventory(D2RL::PlayerHandle player, D2RL::ItemHandle item) noexcept -> bool {
	items::ExistingItemOperation op {};
	op.structSize = items::ExistingItemOperationSize;
	op.kind = items::ExistingItemOperationKind::Move;
	op.item = item;
	op.move.destination = {.structSize = items::ItemDestinationSize,
	                       .container = items::ItemContainer::Inventory,
	                       .placement = items::Placement::Automatic};
	const items::ExistingItemTransaction transaction {
		.structSize = items::ExistingItemTransactionSize, .player = player, .operationCount = 1, .operations = &op};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	const items::Result status = g_items->executeExistingItemTransaction(g_context, &transaction, &result);
	++g_moves;
	g_lastMove = static_cast<int>(status);
	return status == items::Result::Success;
}

// UI thread, after a pad open: what the stash's close does in pad mode (0x23c2e0), the panel's focus cleared and the
// ControllerOverlay closed, whichever way the altar closed (confirm, B, X or Escape)
void PadCleanup() noexcept {
	if (!g_padOpen) {
		return;
	}
	g_padOpen = false;
	if (void* panel = reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(FullPanelName)) {
		reinterpret_cast<void (*)(void*) noexcept>(ClearFocus.address)(panel);
	}
	const D2RL::Widgets::UiAction close {.structSize = D2RL::Widgets::UiActionSize,
	                                     .target = "PanelManager",
	                                     .command = "ClosePanel",
	                                     .text = "ControllerOverlay"};
	g_widgets->dispatchUiAction(g_context, &close);
}

// UI thread: every panel closed (the altar's, and an inventory that was open before it)
void CloseAll() noexcept {
	InvalidateSelection();
	g_panels->closePanel(g_context, g_panel);
	const D2RL::Widgets::UiAction close {.structSize = D2RL::Widgets::UiActionSize,
	                                     .target = "PlayerInventoryPanelMessage",
	                                     .command = "Close",
	                                     .text = ""};
	const auto status = g_widgets->dispatchUiAction(g_context, &close);
	PadCleanup();
}

void ReleaseConfirm(uintptr_t serial) noexcept {
	const std::lock_guard lock {g_requestMutex};
	if (g_selection.serial == serial) {
		g_selection.confirmQueued = false;
	}
}

void CloseConfirmed(const D2RL::PluginContext*, void* user) noexcept {
	const Selection selected = CurrentSelection();
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (selected.serial == reinterpret_cast<uintptr_t>(user) && selected.use.session == g_session.load() &&
	    PanelState() == panels::PresentationState::Open &&
	    g_inventory->getLocalPlayer(g_context, &player) == inv::Result::Success && player == selected.player) {
		CloseAll();
	} else {
		ReleaseConfirm(reinterpret_cast<uintptr_t>(user));
	}
}

void QueueConfirmedClose(void* user) noexcept {
	if (g_threads->runOnUiThread(g_context, CloseConfirmed, user) != D2RL::Threads::Result::Success) {
		ReleaseConfirm(reinterpret_cast<uintptr_t>(user));
	}
}

struct Roll {
	d2r::Game* game;
	d2r::Unit* player;
	DesecrateResult result = DesecrateResult::Refused;
};

void RollNative(const D2RL::PluginContext*, void* native, void* user) noexcept {
	auto& roll = *static_cast<Roll*>(user);
	roll.result = Desecrate(roll.game, roll.player, static_cast<d2r::Unit*>(native));
}

// GameKey reads one aligned slot from the static game-key table. Only the game thread
// follows that key into the native game registry.
auto ReadGameKey(uint16_t id) noexcept -> uint64_t {
	return d2r::Engine<uint64_t (*)(uint16_t) noexcept>(d2r::sig::GameKey)(id);
}

auto ResolveGame(const Use& use) noexcept -> d2r::Game* {
	const uint64_t key = ReadGameKey(use.gameId);
	if (key == 0 || key != use.gameKey) {
		return nullptr;
	}
	auto* game = d2r::Engine<d2r::Game* (*)(uint64_t) noexcept>(d2r::sig::GameById)(key);
	return game != nullptr && At<uint16_t>(game, d2r::rva::GameIdField) == use.gameId ? game : nullptr;
}

// SDK peer resolution is available only in scheduled host game work. Match
// a carried item against the operating unit's native inventory, just as for stacks.
struct Witness {
	d2r::Game* game;
	void* inventory;
	bool found {};
};

auto CheckOwner(const D2RL::PluginContext*, const items::ItemInfo* info, void* user) noexcept -> inv::IterationAction {
	auto& proof = *static_cast<Witness*>(user);
	auto* item = d2r::Engine<d2r::Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(proof.game, 4, info->runtimeId);
	auto* data = item ? At<const uint8_t*>(item, d2r::rva::UnitData) : nullptr;
	proof.found = data && At<void*>(data, 0xa0) == proof.inventory;
	return proof.found ? inv::IterationAction::Stop : inv::IterationAction::Continue;
}

auto Holding(d2r::Game* game, d2r::Unit* unit, D2RL::PlayerHandle player,
             const items::ItemInfo* selected = nullptr) noexcept -> bool {
	using C = items::ItemContainer;
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize,
		.containerMask = items::ContainerBit(C::Inventory) | items::ContainerBit(C::Equipment) |
		                 items::ContainerBit(C::Cursor) | items::ContainerBit(C::CustomPage)};
	Witness proof {game, d2r::Engine<void* (*)(d2r::Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__)};
	if (!proof.inventory) return false;
	if (selected) {
		CheckOwner(g_context, selected, &proof);
		return proof.found;
	}
	return g_inventory->forEachInventoryItem(g_context, player, &filter, CheckOwner, &proof) == inv::Result::Success &&
	       proof.found;
}

void RollAmulet(d2r::Game* game, d2r::Unit* unit, D2RL::PlayerHandle player, D2RL::ItemHandle amulet) noexcept {
	Roll roll {game, unit};
	if (g_items->editNativeItem(g_context, amulet, RollNative, &roll) == items::Result::Success &&
	    roll.result == DesecrateResult::Failed) {
		BrickAmulet(game, unit, player, amulet);
	}
}

std::array<altar::Grant, 8> g_grants {};  // host game thread, indexed by peer slot
uint64_t g_ticket {};

void RemoteOperate(const Job& job, const event_players::Session& now) noexcept {
	auto use = job.use;
	auto* game = ResolveGame(use);
	auto* unit = game ? d2r::Engine<d2r::Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, use.playerId) : nullptr;
	if (!unit || use.playerId == now.localId || !AtSacrificeAltar(unit)) return;
	for (size_t i = 0; i < now.peers.size(); ++i) {
		const auto peer = now.peers[i];
		if (!job.session.Same(now, i)) continue;
		const auto player = event_players::Resolve(peer);
		if (!player || player == now.local || !Holding(game, unit, player)) continue;
		use.peer = peer;
		use.connection = now.connections[i];
		use.ticket = ++g_ticket;
		g_grants[i] = use;
		if (!event_players::Send(peer, altar::Open, &use.ticket, sizeof use.ticket)) g_grants[i] = {};
		return;
	}
}

void RunJob(const D2RL::PluginContext*, void* token) noexcept {
	Job job;
	{
		const std::lock_guard lock(g_requestMutex);
		for (auto& pending : g_jobs) {
			if (pending.serial == reinterpret_cast<uintptr_t>(token)) {
				job = pending;
				pending = {};
				break;
			}
		}
	}
	const auto now = event_players::Current();
	if (!job.serial || !now.generation || now.generation != job.session.generation || now.generation != g_session.load()) return;
	if (job.message == altar::Open) return RemoteOperate(job, now);
	for (size_t i = 0; i < now.peers.size(); ++i) {
		if (job.peer != now.peers[i] || !job.session.Same(now, i)) continue;
		const auto player = event_players::Resolve(job.peer);
		if (!player || player == now.local) return;
		auto& grant = g_grants[i];
		const auto slot = SlotInfo(player);
		if (job.message == altar::Recover) {
			// Saved custom pages belong to the player. Recovery never rolls an item.
			if (altar::ReturnItem(job.cmd.runtimeId, slot,
			    [&](auto item) { return MoveToInventory(player, item); })) ++g_returned;
			return;
		}
		if (!grant.Take(now.generation, now.connections[i], job.peer, job.cmd.ticket) || !slot.handle) return;
		if (job.message == altar::Cancel) {
			if (MoveToInventory(player, slot.handle)) ++g_returned;
			return;
		}
		auto* game = ResolveGame(grant);
		auto* unit = game ? d2r::Engine<d2r::Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, grant.playerId) : nullptr;
		if (!unit || !AtSacrificeAltar(unit) || !Holding(game, unit, player, &slot)) return;
		altar::ConfirmItem(job.cmd.runtimeId, slot,
		    [&](auto item) { return MoveToInventory(player, item); },
		    [&](auto item) { ++g_confirmed; RollAmulet(game, unit, player, item); });
		return;
	}
}

// Bounded storage also covers game work discarded by the loader at game leave.
void Schedule(Job job) noexcept {
	job.session = event_players::Current();
	if (!job.session.generation || job.session.generation != g_session.load()) return;
	{
		const std::lock_guard lock(g_requestMutex);
		for (auto& pending : g_jobs) {
			if (pending.serial) continue;
			job.serial = ++g_nextSerial;
			pending = job;
			break;
		}
	}
	if (job.serial && g_threads->runOnGameThread(g_context, RunJob, reinterpret_cast<void*>(job.serial)) != D2RL::Threads::Result::Success) {
		const std::lock_guard lock(g_requestMutex);
		for (auto& pending : g_jobs) if (pending.serial == job.serial) pending = {};
	}
}

// Game thread: confirm
void ConfirmAltar(const D2RL::PluginContext*, void* user) noexcept {
	const Selection selected = CurrentSelection();
	if (selected.serial != reinterpret_cast<uintptr_t>(user) || selected.use.session != g_session.load()) {
		return;
	}
	const auto player = selected.player;
	auto* game = ResolveGame(selected.use);
	auto* unit = game != nullptr
		? d2r::Engine<d2r::Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, selected.use.playerId)
		: nullptr;
	if (unit == nullptr) {
		QueueConfirmedClose(user);
		return;
	}
	++g_confirmed;
	const auto slot = SlotInfo(player);
	if (CurrentSelection().serial == selected.serial && selected.use.session == g_session.load()) {
		altar::ConfirmItem(selected.runtimeId, slot,
		    [&](auto item) { return MoveToInventory(player, item); },
		    [&](auto item) { RollAmulet(game, unit, player, item); });
	}
	QueueConfirmedClose(user);
}

// Game thread: X, Escape, a replaced panel or a rejoin left the amulet on the page
void ReturnAltarItem(const D2RL::PluginContext*, void* user) noexcept {
	const auto serial = reinterpret_cast<uintptr_t>(user);
	ReturnRequest request;
	{
		const std::lock_guard lock {g_requestMutex};
		if (g_return.serial != serial) {
			return;
		}
		request = g_return;
	}
	++g_returnRuns;
	const auto current = SlotInfo(request.player);
	{
		const std::lock_guard lock {g_requestMutex};
		if (g_return.serial != serial) {
			return;
		}
	}
	const bool moved = altar::ReturnItem(request.runtimeId, current,
	    [&](auto item) { return MoveToInventory(request.player, item); });
	{
		const std::lock_guard lock {g_requestMutex};
		if (g_return.serial == serial) {
			g_return = {};
		}
	}
	// With a full inventory the item stays on the saved page. Retry on the next watch.
	if (moved) ++g_returned;
}

auto OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
	-> D2RL::SharedEvents::UiMessageAction {
	using Action = D2RL::SharedEvents::UiMessageAction;
	if (event == nullptr || event->target == nullptr || event->command == nullptr || event->text == nullptr ||
	    std::strcmp(event->target, "PanelManager") != 0) {
		return Action::Continue;
	}
	if (std::strcmp(event->command, "TogglePanel") == 0 && std::strcmp(event->text, FullPanelName) == 0 &&
	    PanelState() == panels::PresentationState::Open) {
		InvalidateSelection();
	}
	if (std::strcmp(event->command, "OpenPanel") != 0 || std::strcmp(event->text, ConfirmText) != 0) {
		return Action::Continue;
	}
	const Selection selected = CurrentSelection();
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (selected.serial == 0 || selected.confirmQueued || selected.use.session != g_session.load() ||
	    PanelState() != panels::PresentationState::Open ||
	    g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success || player != selected.player) {
		return Action::Consume;
	}
	const auto slot = SlotInfo(player);
	if (selected.use.ticket && !slot.handle) {
		CloseAll();
		return Action::Consume;
	}
	{
		const std::lock_guard lock {g_requestMutex};
		if (g_selection.serial != selected.serial || g_selection.confirmQueued) {
			return Action::Consume;
		}
		g_selection.runtimeId = altar::SlotId(slot);
		g_selection.confirmQueued = true;
	}
	if (selected.use.ticket) {
		const altar::Command cmd {selected.use.ticket, slot.runtimeId};
		if (event_players::Send(0, altar::Confirm, &cmd, sizeof cmd)) CloseAll();
		else ReleaseConfirm(selected.serial);
		return Action::Consume;
	}
	if (g_threads->runOnGameThread(g_context, ConfirmAltar, reinterpret_cast<void*>(selected.serial)) !=
	    D2RL::Threads::Result::Success) {
		ReleaseConfirm(selected.serial);
		plog::Info("altar: confirm could not be queued");
	}
	return Action::Consume;
}

// B on the pad. D2R's own panels close themselves on the controller action "back" (0x17) in their OnMessage (BankPanel
// 0x23caa0, UISwitcher 0x27df80); the SDK's panel is a plain Panel whose OnMessage (Widget's, 0x856b00) only passes
// messages to its children, so B did nothing. No SDK service sees pad buttons, so the altar panel object alone gets a
// copy of its vtable with OnMessage (slot 4) wrapped; no game code is patched and every other panel keeps D2R's.
constexpr uint64_t InputMessageHash = 0x4ae067c6248b6042;           // "InputMessage", the message's first field
constexpr uint64_t ControllerActionBeginHash = 0x1e439768f7dd4594;  // "ControllerActionBegin", field 0x11
constexpr int BackAction = 0x17;
constexpr size_t VtableMax = 256;
void* g_vtable[VtableMax + 1] = {};  // [0] the RTTI slot before the table
void** g_panelVtable = nullptr;      // the panel's own vtable, copied into g_vtable
using OnMessageFn = void (*)(void*, const uint64_t*) noexcept;
OnMessageFn g_onMessage = nullptr;
std::atomic<bool> g_padClose {false};

void AltarOnMessage(void* panel, const uint64_t* message) noexcept {
	g_onMessage(panel, message);
	if (message != nullptr && message[0] == InputMessageHash && message[0x11] == ControllerActionBeginHash) {
		const auto* action = reinterpret_cast<const uint8_t*>(message[0x22]);
		if (action != nullptr && At<int>(action, 0x10) == BackAction && action[0x18] == 0 &&
		    !reinterpret_cast<bool (*)() noexcept>(MessageHandled.address)() &&
		    reinterpret_cast<bool (*)() noexcept>(PadMode.address)()) {
			InvalidateSelection();
			g_padClose.store(true);  // closed on the next frame, not inside the panel's own message
			reinterpret_cast<void (*)() noexcept>(MarkHandled.address)();  // as BankPanel does after its close
		}
	}
}

auto Executable(void* p) noexcept -> bool {
	MEMORY_BASIC_INFORMATION info {};
	return p != nullptr && VirtualQuery(p, &info, sizeof info) == sizeof info && info.State == MEM_COMMIT &&
	       (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

// UI thread: gives the open altar panel the vtable copy (once per panel object)
void WrapOnMessage(void* panel) noexcept {
	void**& vtable = *static_cast<void***>(panel);
	if (vtable == g_vtable + 1) {
		return;
	}
	if (g_panelVtable != nullptr && g_panelVtable != vtable) {
		plog::Info("altar: panel vtable changed (%p, was %p), B not handled", static_cast<void*>(vtable), static_cast<void*>(g_panelVtable));
		return;
	}
	size_t n = 0;
	while (n < VtableMax && Executable(vtable[n])) {
		++n;
	}
	if (n <= 4) {
		plog::Info("altar: panel vtable has %zu methods, B not handled", n);
		return;
	}
	g_panelVtable = vtable;
	g_vtable[0] = vtable[-1];
	std::memcpy(g_vtable + 1, vtable, n * sizeof(void*));
	g_onMessage = reinterpret_cast<OnMessageFn>(vtable[4]);
	g_vtable[1 + 4] = reinterpret_cast<void*>(&AltarOnMessage);
	vtable = g_vtable + 1;
}

// UI thread: B pressed while the altar panel was open
void PadClose() noexcept {
	CloseAll();
}

// UI thread, each frame while a pad open waits, in the stash's order (0x23cc40): the inventory is up, the input reset,
// the ControllerOverlay opened, then (once it is up) its frame and tabs refreshed and the panel focused. The focus
// manager picks the panel's first focusable widget (0x857d70); should it pick none, D-pad input goes to the neighbouring
// panel, so the altar slot is then focused as a widget (0x868230).
void FocusAltarPanel() noexcept {
	auto fetch = reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address);
	auto active = [](void* p) { return p != nullptr && At<uint8_t>(p, 0x51) != 0; };
	if (++g_focusWait > FocusWaitFrames || !reinterpret_cast<bool (*)() noexcept>(PadMode.address)()) {
		g_focusPending = false;
		plog::Info("altar: pad focus stopped at stage %u after %u frames", g_focusStage, g_focusWait);
		return;
	}
	void* panel = fetch(FullPanelName);
	void* inventory = fetch("PlayerInventoryExpansionLayout");
	if (!active(inventory)) {
		inventory = fetch("PlayerInventoryOriginalLayout");
	}
	if (!active(panel) || !active(inventory)) {
		g_focusReady = 0;
		return;
	}
	if (++g_focusReady < 2) {  // one more frame, so the inventory's own open has finished
		return;
	}
	g_focusedPanel = panel;
	void* overlay = fetch("ControllerOverlay");
	if (g_focusStage == 0) {
		g_focusStage = 1;
		g_padOpen = true;
		reinterpret_cast<void (*)() noexcept>(ResetInput.address)();
		if (!active(overlay)) {  // the stash sends it unconditionally; skipped when up so a second open adds nothing
			const D2RL::Widgets::UiAction open {.structSize = D2RL::Widgets::UiActionSize,
			                                    .target = "PanelManager",
			                                    .command = "OpenPanel",
			                                    .text = "ControllerOverlay"};
			g_widgets->dispatchUiAction(g_context, &open);
		}
		return;
	}
	if (!active(overlay) && ++g_focusStage < 10) {  // shortcut: the overlay is waited for 10 frames, then the focus goes on without it
		return;
	}
	g_focusPending = false;
	if (overlay != nullptr) {
		reinterpret_cast<void (*)(void*, int) noexcept>(OverlayA.address)(overlay, At<int>(overlay, 0x438));  // two-panel frame
		reinterpret_cast<void (*)(void*) noexcept>(OverlayB.address)(overlay);
		reinterpret_cast<void (*)(void*, int) noexcept>(OverlayC.address)(overlay, 1);  // the inventory tab; the altar has none
	}
	reinterpret_cast<void (*)(void*) noexcept>(ClearFocus.address)(inventory);
	*reinterpret_cast<void**>(static_cast<char*>(panel) + 0x160) = nullptr;  // the panel's remembered widget (0x858070): every open starts on the slot, so DOWN is the confirm
	reinterpret_cast<void (*)(void*) noexcept>(FocusPanel.address)(panel);
	WrapOnMessage(panel);
	void* manager = reinterpret_cast<void* (*)() noexcept>(FocusManager.address)();
	void* slot = reinterpret_cast<void* (*)(void*, const char*) noexcept>(FindChild.address)(panel, SlotName);
	if (manager != nullptr && slot != nullptr && At<void*>(slot, 0x550) == panel &&  // +0x550: a widget's panel
	    (At<void*>(manager, 0x188) != panel || At<void*>(manager, 0x190) == nullptr)) {
		reinterpret_cast<void (*)(void*, void*) noexcept>(FocusWidget.address)(manager, slot);
	}
}

// UI thread, every WatchFrames frames: a closed panel with an amulet still on the page returns it
void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	const auto state = PanelState();
	if (g_padClose.exchange(false) && state == panels::PresentationState::Open) {
		PadClose();
		return;
	}
	if (state == panels::PresentationState::Closed) {
		InvalidateSelection();
		if (!g_focusPending) {
			PadCleanup();
		}
	}
	if (g_focusPending) {
		FocusAltarPanel();
	}
	if (++g_frames % WatchFrames != 0 || state != panels::PresentationState::Closed) {
		return;
	}
	++g_closedChecks;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success) {
		return;
	}
	const auto slot = SlotInfo(player);
	if (altar::SlotId(slot) == UINT32_MAX) {
		return;
	}
	++g_seen;
	uintptr_t serial;
	{
		const std::lock_guard lock {g_requestMutex};
		// The loader can discard game work on session change. A stale handle cannot suppress a new return.
		if (g_return.player == player) {
			return;
		}
		serial = ++g_nextSerial;
		g_return = {player, slot.runtimeId, serial};
	}
	const auto queued = g_threads->runOnGameThread(g_context, ReturnAltarItem, reinterpret_cast<void*>(serial));
	g_lastQueue = static_cast<int>(queued);
	if (queued == D2RL::Threads::Result::Success) return;
	{
		const std::lock_guard lock {g_requestMutex};
		if (g_return.serial != serial) return;
		g_return = {};
	}
	if (altar::Remote(queued)) {
		const altar::Command cmd {0, slot.runtimeId};
		event_players::Send(0, altar::Recover, &cmd, sizeof cmd);
	}
}

// UI thread: the SDK names the local player only here; opens the panel for the player who used the altar
void PickPlayer(const D2RL::PluginContext*, void* user) noexcept {
	const std::unique_ptr<Use> use {static_cast<Use*>(user)};
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (use->session != g_session.load() || g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success) return;
	if (use->ticket) {
		const auto probe = g_threads->runOnGameThread(g_context, [](const D2RL::PluginContext*, void*) noexcept {}, nullptr);
		if (!altar::Remote(probe)) return;
	} else if (use->playerId != g_localPlayerId || ReadGameKey(use->gameId) != use->gameKey) {
		return;
	}
	{
		const std::lock_guard lock {g_requestMutex};
		g_selection = {*use, player, ++g_nextSerial};
		g_return = {};
	}
	g_padClose.store(false);
	const auto status = g_panels->openPanel(g_context, g_panel);
	if (status != panels::Result::Success) {
		InvalidateSelection();
	} else {
		++g_opened;
		const bool pad = g_focusSigs && reinterpret_cast<bool (*)() noexcept>(PadMode.address)();
		if (pad) {
			g_focusPending = true;
			g_focusWait = 0;
			g_focusReady = 0;
			g_focusStage = 0;
		}
	}
}

template <class Service>
auto Query(const D2RL::PluginContext* context, const Service*& service, bool (*has)(const Service*, uint32_t),
           uint32_t required) noexcept -> bool {
	return context->QueryService(&service) == D2RL::ServiceQueryResult::Success && has(service, required);
}

}  // namespace

void altar::Host(Peer peer, uint16_t message, const void* data, uint32_t size) noexcept {
	Command cmd {};
	if (!g_threads || !peer || !Decode(message, data, size, cmd)) return;
	Schedule({.peer = peer, .message = message, .cmd = cmd});
}

void altar::Client(uint16_t message, const void* data, uint32_t size) noexcept {
	if (!g_threads || message != Open || !data || size != sizeof(uint64_t)) return;
	uint64_t ticket;
	std::memcpy(&ticket, data, size);
	if (!ticket || !g_session.load()) return;
	auto* use = new (std::nothrow) Use {.session = g_session.load(), .ticket = ticket};
	if (use && g_threads->runOnUiThread(g_context, PickPlayer, use) != D2RL::Threads::Result::Success) delete use;
}

auto OpenAltarPanel(d2r::Game* game, d2r::Unit* player) noexcept -> void {
	if (g_threads == nullptr || g_panel == D2RL::Panels::InvalidHandle) {
		plog::Info("altar: used, no panel (the SDK panel services are off)");
		return;
	}
	const uint64_t session = g_session.load();
	const uint16_t id = At<uint16_t>(game, d2r::rva::GameIdField);
	const uint64_t key = ReadGameKey(id);
	if (session == 0 || key == 0) {
		return;
	}
	const Use request {session, key, id, At<uint32_t>(player, d2r::rva::UnitIdField)};
	const auto current = event_players::Current();
	if (current.generation == session && request.playerId != current.localId) {
		if (d2r::sig::UnitInventory.state == sigscan::State::Ok) Schedule({.use = request, .message = altar::Open});
		return;
	}
	auto* use = new (std::nothrow) Use {request};
	if (use == nullptr) {
		return;
	}
	if (g_threads->runOnUiThread(g_context, PickPlayer, use) != D2RL::Threads::Result::Success) {
		delete use;
		plog::Info("altar: the panel could not be queued");
	}
}

auto InstallAltarPanel(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	if (d2r::sig::GameKey.state != sigscan::State::Ok || d2r::sig::GameById.state != sigscan::State::Ok ||
	    d2r::sig::FindUnit.state != sigscan::State::Ok) {
		std::snprintf(report, reportSize, "off: altar game or player lookup signatures are missing");
		return 0;
	}
	const D2RL::SharedEventService* events = nullptr;
	const D2RL::OverlayService* overlay = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (!(Query(context, g_panels, D2RL::HasPanelServiceField, D2RL::PanelServiceRequiredSize) &&
	      Query(context, g_inventory, D2RL::HasInventoryServiceField, D2RL::InventoryServiceRequiredSize) &&
	      Query(context, g_items, D2RL::HasItemServiceField, D2RL::ItemServiceRequiredSize) &&
	      Query(context, g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRequiredSize) &&
	      Query(context, g_widgets, D2RL::HasWidgetServiceField, D2RL::WidgetServiceRequiredSize) &&
	      Query(context, events, D2RL::HasSharedEventServiceField, D2RL::SharedEventServiceRequiredSize) &&
	      Query(context, overlay, D2RL::HasOverlayServiceField, D2RL::OverlayServiceRequiredSize) &&
	      Query(context, lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRequiredSize))) {
		g_threads = nullptr;
		std::snprintf(report, reportSize, "off: an SDK altar service is missing");
		return 0;
	}
	g_context = context;
	sigscan::Resolve(FocusSigs, std::size(FocusSigs), context->exeBase, nullptr, 0);
	g_focusSigs = true;
	for (const sigscan::Entry* e : FocusSigs) {
		if (e->state != sigscan::State::Ok) {
			g_focusSigs = false;
			plog::Info("altar: signature %s %s, no pad focus", e->name, sigscan::StateText(e->state));
		}
	}
	const inv::PageRegistrationHandle page = AltarPage();
	const D2RL::Panels::PanelRegistration panel {.structSize = D2RL::Panels::PanelRegistrationSize,
	                                             .flags = D2RL::Panels::PanelFlags::GameplayLeftSlot | D2RL::Panels::PanelFlags::CloseOnEscape,
	                                             .localId = PanelId};
	const D2RL::SharedEvents::UiMessageListener listener {.structSize = D2RL::SharedEvents::UiMessageListenerSize,
	                                                      .callback = OnUiMessage};
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = OnFrame};
	D2RL::SharedEvents::ListenerHandle listenerHandle = D2RL::SharedEvents::InvalidHandle;
	D2RL::Overlay::CallbackHandle frameHandle = D2RL::Overlay::InvalidCallbackHandle;
	const auto fail = [&](const char* step, int code) {
		g_threads = nullptr;
		std::snprintf(report, reportSize, "off: %s was refused (result %d)", step, code);
		return 0;
	};
	for (const auto kind : {life::GameplayEventKind::LocalPlayerReady, life::GameplayEventKind::GameLeft}) {
		const life::GameplayEventListener session {.structSize = life::GameplayEventListenerSize,
		                                          .kind = kind, .callback = OnSession};
		life::ListenerHandle handle = life::InvalidHandle;
		if (const auto r = lifecycle->registerGameplayEventListener(context, &session, &handle);
		    r != life::Result::Success) return fail("registerGameplayEventListener", int(r));
	}
	if (page == inv::InvalidHandle) return fail("the altar page", 0);
	if (const auto r = g_panels->registerPanel(context, &panel, &g_panel); r != D2RL::Panels::Result::Success) return fail("registerPanel", int(r));
	const D2RL::Panels::PlayerPageGridBinding binding {.structSize = D2RL::Panels::PlayerPageGridBindingSize,
	                                                   .panel = g_panel,
	                                                   .page = page,
	                                                   .childName = SlotName};
	if (const auto r = g_panels->bindPlayerPageGrid(context, &binding); r != D2RL::Panels::Result::Success) return fail("bindPlayerPageGrid", int(r));
	if (const auto r = events->registerUiMessageListener(context, &listener, &listenerHandle); r != D2RL::SharedEvents::Result::Success) return fail("registerUiMessageListener", int(r));
	if (const auto r = overlay->registerFrameCallback(context, &frame, &frameHandle); r != D2RL::Overlay::Result::Success) return fail("registerFrameCallback", int(r));
	std::snprintf(report, reportSize, "Sacrifice Altar panel: page %s, panel core-maps/%s, slot %s", AltarPageId, PanelId, SlotName);
	return 1;
}

auto AltarCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "altar panel: %u opened, %u confirmed, %u amulets returned, closed checks %u, occupied %u, "
	              "last queue %d, local runs %u, moves %u, last move %d", g_opened.load(), g_confirmed.load(),
	              g_returned.load(), g_closedChecks.load(), g_seen.load(), g_lastQueue.load(), g_returnRuns.load(),
	              g_moves.load(), g_lastMove.load());
}
