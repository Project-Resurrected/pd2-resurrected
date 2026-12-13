#pragma once
#include "stack_split_transaction.h"
#include "stash_home.h"
#include <D2RLPlugin/item.h>

namespace pd2::directsplit {
// Channel compatibility covers the entire layout. Quantities are stale-click
// guards only. No player, handle, stack limit or transfer amount crosses the wire.
inline constexpr uint64_t SplitV1 = 0x5044325233363301ull;
struct Intent {
	uint64_t session, serial;
	Request seen;
	D2RL::Items::ItemContainer grid;
	uint32_t page, x, y;
	int32_t targetCount;
	uint32_t reserved;
	bool operator==(const Intent&) const = default;

	bool Valid() const noexcept {
		using Grid = D2RL::Items::ItemContainer;
		if (!session || !serial || reserved || !seen.id || !seen.code || seen.id == seen.target ||
		    seen.quantity < 2 || seen.quantity > 511 ||
		    (seen.target ? targetCount < 1 || targetCount >= 511 : targetCount != 0)) return false;
		// inventory.txt. The SDK enforces the player's actual grid, occupancy
		// and writable pages again at exact placement.
		switch (grid) {
		case Grid::Inventory: return !page && x < 10 && y < 8;
		case Grid::Cube: return !page && x < 4 && y < 4;
		case Grid::PersonalStash: return !page && x < 10 && y < 10;
		case Grid::SharedStash: return !seen.target && page < affinity::FirstReservedPage && x < 10 && y < 10;
		default: return false;
		}
	}
};
static_assert(sizeof(Intent) == 56);

// One high-water mark and one cached outcome per connected peer. An exact
// duplicate returns that outcome even if the player has since refilled the stack.
struct Session {
	uint64_t peer, token, player;
	Intent last;
	Result outcome;
	bool stopped;

	template<class Resolve, class Transfer>
	Result Receive(uint64_t sender, const Intent& intent, Resolve resolve, Transfer transfer) noexcept {
		if (!sender || peer != sender || token != intent.session || !intent.Valid()) return Result::Rejected;
		const auto current = resolve(sender);
		if (!current || (player && current != player)) return Result::Rejected;
		player = current;
		if (last == intent) return outcome;
		if (stopped || intent.serial <= last.serial) return Result::Rejected;
		last = intent;
		outcome = transfer(current, intent);
		stopped = outcome == Result::IntegrityFailure || outcome == Result::RefreshFailed;
		return outcome;
	}
};

template<class Send>
bool SendIfSupported(bool connected, const Intent& intent, Send send) noexcept {
	if (!connected || !intent.Valid()) return false;
	send(intent);
	return true; // even an ambiguous transport error must consume the grid click
}
}  // namespace pd2::directsplit
