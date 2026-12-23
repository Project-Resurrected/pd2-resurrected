// blaze_phasing: Blaze phases while active (PD2 Season 14, #3144)
#include "common.h"
#include "registry.h"

#include "phasing.h"

#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/threads.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace ph = pd2::phasing;

// While Blaze is active the caster has Phasing (wiki, All Sorceress Skills, Season 14). PD2 ties it to the cast and to
// the state, not to a stat (ProjectDiablo.dll, Ghidra addresses; docs/research/items/ir7-equipped-items.md):
// - srvdo 23 (Blaze, Energy Shield, Phasing SelfAura...) is PD2's 0x103aec60: 1.13c's srvdo 23, then 0x10380c50(unit, 1)
//   when it returned non-zero and the unit has a path;
// - unit event 12 (1.13c D2Game +0xfbba4, a tail call to D2Common #11093, which ends a unit's timed lists) is PD2's
//   0x10345ee0: states 13 (blaze) and 244 (phasing) are read before and after; phasing goes on if either is left, off
//   if one was there and neither is left. D2Client's call to #11093 (+0x2b29f) gets the same wrapper (0x103753e0).
// D2R's slot 23 is a D2RLoader thunk and its timed lists end in D2RCore (no SDK service reaches either), so the port
// wraps the slot (the cast) and, in place of the expiry wrapper, watches the unit once per game update while it is in
// state 13: the mask follows the state through expiry, a recast and death, and goes back once the state is gone unless
// an item still gives Phasing.
// shortcut: on for Blaze's state only, not every srvdo 23 cast; server only (deviation row "Phasing: path calls and
// state refresh").
using SrvDoFn = int64_t (*)(Game*, Unit*, int32_t, int32_t) noexcept;
constexpr int SrvDoPhasingSlot = 23;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
SrvDoFn g_srvDo23 = nullptr;
using ph::Watch;
std::mutex g_blazeWatchLock;
std::map<uintptr_t, Watch> g_blazeWatches;  // ph::UnitKey -> its watch

auto HasState(Unit* unit, int32_t state) noexcept -> bool {
	return d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(unit, state) != 0;
}

void WatchBlaze(const D2RL::PluginContext*, void* user) noexcept {
	const auto key = reinterpret_cast<uintptr_t>(user);
	Game* game = nullptr;
	Unit* unit = ph::KeyedUnit(key, &game);
	const bool blaze = unit != nullptr && HasState(unit, ph::StateBlaze);
	if (unit != nullptr) {
		ph::SetPhasing(unit, ph::Wanted(blaze, ph::PhasingFromItem(unit)));
	}
	{
		const std::lock_guard lock(g_blazeWatchLock);
		if (!blaze) {
			g_blazeWatches.erase(key);
			return;
		}
		g_blazeWatches[key] = {reinterpret_cast<uintptr_t>(game), At<int32_t>(game, d2r::rva::GameFrame)};
	}
	if (g_threads->runOnGameThread(g_context, WatchBlaze, user) != D2RL::Threads::Result::Success) {
		{
			const std::lock_guard lock(g_blazeWatchLock);
			g_blazeWatches.erase(key);  // the next cast queues it again
		}
		ph::SetPhasing(unit, ph::AfterQueueFailure(ph::PhasingFromItem(unit)));  // nothing would turn it off
	}
}

// srvdo 23 as PD2's 0x103aec60, for Blaze's state: the cast, then phasing on and the watch that turns it off.
// Monster srvdo 23 Blaze skills (PrimeBlaze, KanemithBossBlaze, MegademonBlazeBoss, UberTalicBlaze) phase too, as in PD2.
auto SrvDoPhasing(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	const int64_t result = g_srvDo23(game, unit, skillId, level);
	if (game == nullptr || unit == nullptr ||
	    !ph::OnAfterCast(result, At<uint8_t*>(unit, d2r::rva::UnitPath) != nullptr, HasState(unit, ph::StateBlaze))) {
		return result;
	}
	ph::SetPhasing(unit, true);
	const uintptr_t key = ph::UnitKey(game, unit);
	const Watch now {reinterpret_cast<uintptr_t>(game), At<int32_t>(game, d2r::rva::GameFrame)};
	{
		const std::lock_guard lock(g_blazeWatchLock);
		ph::PruneWatches(g_blazeWatches, [](uintptr_t watchKey) noexcept -> Watch {
			Game* liveGame = nullptr;
			if (ph::KeyedUnit(watchKey, &liveGame) == nullptr) {
				return {};
			}
			return {reinterpret_cast<uintptr_t>(liveGame), At<int32_t>(liveGame, d2r::rva::GameFrame)};
		});
		const auto found = g_blazeWatches.find(key);
		if (found != g_blazeWatches.end() &&
		    !ph::WatchIsStale(found->second.game, found->second.frame, now.game, now.frame)) {
			return result;  // a live watch already follows this unit
		}
		g_blazeWatches[key] = now;
	}
	if (g_threads->runOnGameThread(g_context, WatchBlaze, reinterpret_cast<void*>(key)) != D2RL::Threads::Result::Success) {
		{
			const std::lock_guard lock(g_blazeWatchLock);
			g_blazeWatches.erase(key);
		}
		ph::SetPhasing(unit, ph::AfterQueueFailure(ph::PhasingFromItem(unit)));  // nothing would turn it off
	}
	return result;
}

// The client's own player. The client predicts its player's path with that unit's own mask, so a server-only mask
// leaves the player blocked on screen (game check, 2026-12-09). PD2 wraps D2Client's timed-list call (#11093 at
// +0x2b29f) with 0x103753e0, which sets the client unit's mask from states 13 and 244 the way 0x10345ee0 does on the
// server. D2R's client timed lists end in D2RCore too, so the port reads the client player's states once per frame
// (the SDK's frame callback, UI thread) and sets its mask from Blaze's state or Phasing SelfAura's state (290, PD2
// 244: Spectral Plate).
// shortcut: the local player only, not other players' client units; upgrade when hosted games show other players
// rubber-banding.
void ClientPhasingFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	using namespace d2r::rva;
	Unit* player = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	if (player != nullptr) {
		ph::SetPhasing(player, ph::Wanted(HasState(player, ph::StateBlaze), HasState(player, ph::StatePhasing)));
	}
}

}  // namespace

auto InstallBlazePhasing(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	g_context = context;
	if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize)) {
		g_threads = nullptr;
	}
	// srvdo 23's slot keeps its current function and calls it; the watch needs the game thread and the keyed lookup
	bool blaze = false;
	if (d2r::sig::SrvDoTable.state == sigscan::State::Ok && g_threads != nullptr &&
	    d2r::sig::GameKey.state == sigscan::State::Ok && d2r::sig::GameById.state == sigscan::State::Ok) {
		const uint64_t slotRva = d2r::sig::SrvDoTable.rva + static_cast<uint64_t>(SrvDoPhasingSlot) * 8;
		uint64_t current = 0;
		std::memcpy(&current, reinterpret_cast<const void*>(context->exeBase + slotRva), sizeof(current));
		g_srvDo23 = reinterpret_cast<SrvDoFn>(current);
		blaze = current != 0 &&
		        context->PatchWriteU64(slotRva, &current, sizeof(current), reinterpret_cast<uint64_t>(&SrvDoPhasing));
	}
	// The client player's mask follows its phasing states each frame (Blaze and Spectral Plate)
	const D2RL::OverlayService* overlay = nullptr;
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = ClientPhasingFrame};
	D2RL::Overlay::CallbackHandle frameHandle = D2RL::Overlay::InvalidCallbackHandle;
	const bool client = context->QueryService(&overlay) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceRequiredSize) &&
	                    overlay->registerFrameCallback(context, &frame, &frameHandle) == D2RL::Overlay::Result::Success;
	std::snprintf(report, reportSize, "blaze phasing %s, client phasing %s",
	              blaze ? "on" : "FAILED (srvdo table, game lookup or threads)",
	              client ? "on" : "FAILED (overlay frame callback)");
	return blaze && client;
}

PD2R_RULE(InstallBlazePhasing, 540)
