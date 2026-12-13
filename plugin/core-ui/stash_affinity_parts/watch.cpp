// Local stash watch. Guest withdrawals run before native dispatch in inventory_lock.cpp.
// Moved verbatim from stash_affinity.cpp (#2198).
#include "shared.h"

namespace stash_affinity {

namespace detail {

void ResetPass() noexcept {
	g_pass.foundCount = 0;
	g_pass.reservedCount = 0;
	for (auto& page : g_pass.used) {
		for (uint32_t& row : page) {
			row = 0;
		}
	}
	for (auto& page : g_pass.at) {
		for (auto& row : page) {
			for (int32_t& cell : row) {
				cell = -1;
			}
		}
	}
}

void Update(const D2RL::PluginContext*, void* user) noexcept {
	const auto generation = reinterpret_cast<uintptr_t>(user);
	if (generation != g_generation.load()) {
		return;  // a newer game started its own watch
	}
	if (const auto queued = g_threads->runOnGameThread(g_context, Update, user); queued != D2RL::Threads::Result::Success) {
		if (!g_stopped.exchange(true)) {
			plog::Info("affinity: the watch stopped (%u) until the next game", static_cast<uint32_t>(queued));
		}
		return;
	}
	if (generation != g_seen) {  // a new game: runtime ids from the last one mean nothing here
		g_seen = generation;
		g_noted.count = 0;
		g_kept.count = 0;
		g_shown = 0;
		g_failLogged = {};
	}
	const uint32_t update = ++g_updates;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success) {
		g_noted.count = 0;
		return;
	}
	NotedList now;
	if (g_inventory->forEachInventoryItem(g_context, player, &InventoryOnly, NoteInventory, &now) != D2RL::Inventory::Result::Success) {
		return;
	}
	g_pass.gone.count = 0;
	for (uint32_t i = 0; i < g_noted.count; ++i) {
		bool kept = false;
		for (uint32_t j = 0; j < now.count && !kept; ++j) {
			kept = now.item[j].runtimeId == g_noted.item[i].runtimeId;
		}
		if (!kept) {
			g_pass.gone.item[g_pass.gone.count++] = g_noted.item[i];
		}
	}
	// stacks past WithdrawMax new in the inventory (#1763); kept ones that left it may be tried again later
	// with the stash closed they wait unnoted: a 50 on the cursor out of a panel was dropped by the next click (Slot5)
	NotedList big;
	NotedList kept;
	NotedList noted;
	const bool open = g_open.load();
	for (uint32_t j = 0; j < now.count; ++j) {
		const Noted& n = now.item[j];
		if (Listed(g_kept, n.runtimeId)) {
			kept.item[kept.count++] = n;
		} else if (!Listed(g_noted, n.runtimeId) && aff::StackCap(n.code) > aff::WithdrawMax && aff::Stacks(n.code) &&
		           Quantity(n.handle) > aff::WithdrawMax) {
			if (!open) {
				continue;
			}
			big.item[big.count++] = n;
		}
		noted.item[noted.count++] = n;
	}
	const uint32_t want = g_want.load();
	const bool swap = want != g_shown, tidy = open && update % TidyEvery == 0;
	if (g_pass.gone.count == 0 && !swap && !tidy && big.count == 0) {
		g_kept = kept;
		g_noted = noted;
		return;
	}
	ResetPass();
	if (g_inventory->forEachInventoryItem(g_context, player, &StashOnly, ReadStash, &g_pass) != D2RL::Inventory::Result::Success) {
		return;  // the lists stay: the next pass sees the same gone items and new stacks (#2620)
	}
	g_kept = kept;
	g_noted = noted;
	if (swap) {
		Swap(player, want);
	}
	for (uint32_t i = 0; i < g_pass.foundCount; ++i) {
		if (Route(player, g_pass.found[i])) {
			g_glow.fetch_or(aff::HomeOf(g_pass.found[i].code).category == aff::Category::Bossing ? GlowBossing : GlowMaps);
			if (const aff::Base b = aff::BaseOf(g_pass.found[i].code); b.tier >= 0) {
				g_mapGlow[b.tier].fetch_or(1u << b.index);
			}
		}
	}
	for (uint32_t i = 0; i < big.count; ++i) {
		Withdraw(player, big.item[i]);
	}
	if (tidy) {
		Tidy(player);
	}
}

void __cdecl StartWatch(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	const uintptr_t generation = ++g_generation;
	g_stopped = false;
	if (const auto queued = g_threads->runOnGameThread(context, Update, reinterpret_cast<void*>(generation));
	    queued != D2RL::Threads::Result::Success) {
		plog::Info("affinity: no game thread (%u): routing runs in single player and on the host only", static_cast<uint32_t>(queued));
	}
}

}  // namespace detail

}  // namespace stash_affinity
