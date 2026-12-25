// Ormus' Gidbinn ring is corrupted (#1950). PD2 redirects 1.13c's one quest item call in the Gidbinn reward (D2Game
// +0xe97d7, the rare `rin `) to ProjectDiablo.dll 0x10372150, which makes the item, then runs its normal Corruption roll
// (0x103649d0, flag 0) on it. D2R makes the ring in a deferred event's execute (0x5e9ba0 in build 93847: FindUnit, then
// QuestCreateItem(game, player, 'rin ', ilvl, quality 6, drop 1)) whose tail returns QuestCreateItem's result, so the
// wrapped execute returns the ring. The signature pins the whole function, that tail included.
// No SDK service reports a quest reward or exposes the ground item's pre-broadcast step.
#include "ormus_ring.h"

#include "corruption_roll.h"
#include "pd2_engine.h"
#include "sig_hook.h"

#include <D2RLPlugin/item.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int ClosureGuid = 0x08;  // the execute's closure: +8 player guid, +0x10 game
constexpr int ClosureGame = 0x10;
constexpr int ItemModeStored = 0;

constexpr char RingPattern[] =
    "40 53 48 83 ec 30 44 8b 41 08 48 8b d9 48 8b 49 10 33 d2 e8 ?? ?? ?? ?? 48 85 c0 74 26 44 8b 4b 18 "
    "41 b8 72 69 6e 20 48 8b 4b 10 48 8b d0 c7 44 24 28 01 00 00 00 c7 44 24 20 06 00 00 00 e8 ?? ?? ?? ?? "
    "48 83 c4 30 5b c3";
constexpr uint8_t RingEntry[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x30};

// 93847: QuestCreateItem -> DropOnFloor (0x43dd00) -> 0x535c60 (game, item). This last call
// walks clients with the item's room in view and sends each the initial ground item (#2140).
constexpr char BroadcastPattern[] =
    "41 56 41 57 48 83 ec 38 4c 8b fa e8 ?? ?? ?? ?? 4c 8b f0 48 85 c0 0f 84 c8 00 00 00 "
    "48 89 5c 24 50 48 8b c8 48 89 6c 24 58 48 89 74 24 30 48 89 7c 24 28 4c 89 64 24 20";
constexpr uint8_t BroadcastEntry[] = {0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xec, 0x38};

using RingFn = Unit* (*)(void* closure, void* arg) noexcept;
using BroadcastFn = void (*)(Game*, Unit*) noexcept;
using FindUnitFn = Unit* (*)(Game* game, int32_t type, uint32_t id) noexcept;

RingFn g_original = nullptr;
BroadcastFn g_broadcast = nullptr;
thread_local Game* g_pendingGrant = nullptr;
std::atomic<uint32_t> g_rings {0};

auto BroadcastGroundItem(Game* game, Unit* item) noexcept -> void {
	if (g_pendingGrant != nullptr && game == g_pendingGrant && item != nullptr &&
	    d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item) == D2RL::Items::MakeItemCode("rin")) {
		g_pendingGrant = nullptr;
		if (CorruptFreshItem(game, item)) {
			g_rings.fetch_add(1, std::memory_order_relaxed);
		}
	}
	g_broadcast(game, item);
}

auto OrmusRing(void* closure, void* arg) noexcept -> Unit* {
	auto* game = closure != nullptr ? At<Game*>(closure, ClosureGame) : nullptr;
	// The execute makes just one ring synchronously. Consume the grant before the floor send,
	// leaving pickup and later drops to D2R. Restore any enclosing grant even on a failed reward.
	Game* previous = g_pendingGrant;
	g_pendingGrant = game;
	Unit* ring = g_original(closure, arg);
	const bool pending = g_pendingGrant != nullptr;
	g_pendingGrant = previous;
	using namespace d2r::rva;
	if (!pending || ring == nullptr || At<int32_t>(ring, UnitMode) != ItemModeStored || !CorruptFreshItem(game, ring)) {
		return ring;
	}
	g_rings.fetch_add(1, std::memory_order_relaxed);
	// The roll changed the server's ring only: resend it to its owner as the Desecration brick does (item flag 1).
	Unit* player = d2r::Engine<FindUnitFn>(d2r::sig::FindUnit)(game, 0, At<uint32_t>(closure, ClosureGuid));
	if (player != nullptr) {
		d2r::Engine<void (*)(Game*, Unit*, Unit*, uint32_t, uint32_t, int32_t, uint8_t, uint8_t, uint32_t) noexcept>(d2r::sig::SendItem)(
		    game, player, ring, 1, 0, ItemModeStored, d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(ring),
		    d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemStorePage)(ring),
		    d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(ring));
	}
	return ring;
}

}  // namespace

auto InstallOrmusRing(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const bool on = d2r::sig::FindUnit.state == sigscan::State::Ok && d2r::sig::ItemPage.state == sigscan::State::Ok &&
	                d2r::sig::UnitPackedXY.state == sigscan::State::Ok && d2r::sig::ItemCode.state == sigscan::State::Ok &&
	                sigscan::HookBySignature(context, "OrmusGroundItem", BroadcastPattern, 0, BroadcastEntry,
	                                         sizeof(BroadcastEntry), BroadcastGroundItem, &g_broadcast) &&
	                sigscan::HookBySignature(context, "OrmusRingExecute", RingPattern, 0, RingEntry, sizeof(RingEntry), OrmusRing,
	                                         &g_original);
	std::snprintf(report, reportSize, "ormus ring hook%s", on ? "" : " FAILED (signature)");
	return on ? 1 : 0;
}

auto OrmusRingCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "ormus ring: %u corrupted", g_rings.load());
}
