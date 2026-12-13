#pragma once

#include "transfer.h"
#include "guest_stash.h"
#include <array>

namespace hotkeys::binds {

// These misc.txt bases are single-cell, non-stackable and have no stock tab.
constexpr bool CanStage(const items::ItemInfo& item, uint64_t cell) noexcept {
	using pd2::affinity::Code;
	return (item.container == C::PersonalStash ||
	        (item.container == C::SharedStash && item.sharedStashPage < pd2::affinity::FirstReservedPage)) &&
	       item.runtimeId && item.quantity == 1 && item.x >= 0 && item.x < 10 && item.y >= 0 && item.y < 10 &&
	       cell == (uint64_t(item.y) << 32 | uint32_t(item.x)) &&
	       (item.code == Code("amu") || item.code == Code("rin") || item.code == Code("jew")) &&
	       guest_stash::Ordinary(item.container, item.code, 0);
}

// Keep only copied identities. A joined client's widget and unit pointers must
// never cross a UI update. Ignore enumeration order, but reject a rearranged grid.
struct Snapshot {
	std::array<uint32_t, 100 + 80 + 16> cells {};
	items::ItemInfo target {};
	unsigned boxes = 0;
	bool invalid = false;

	void Observe(const items::ItemInfo& item, const items::ItemInfo& source) noexcept {
		const bool backpack = item.container == C::Inventory;
		const bool cube = item.container == C::Cube;
		const bool stored = item.container == source.container &&
		    (source.container != C::SharedStash || item.sharedStashPage == source.sharedStashPage);
		if (item.runtimeId == source.runtimeId) {
			if (target.runtimeId || (!stored && !backpack && !cube) || item.code != source.code ||
			    item.quantity != 1 || item.generationSeed != source.generationSeed || item.quality != source.quality ||
			    (stored && (item.x != source.x || item.y != source.y))) invalid = true;
			target = item;
		}
		if (!backpack && !cube && !stored) return;
		if (backpack && item.code == Box) ++boxes;
		if (!item.runtimeId || item.x < 0 || item.y < 0 || item.x >= (cube ? 4 : 10) ||
		    item.y >= (cube ? 4 : backpack ? 8 : 10)) {
			invalid = true;
			return;
		}
		auto& id = cells[(cube ? 180 : backpack ? 100 : 0) + item.y * (cube ? 4 : 10) + item.x];
		if (id) invalid = true;
		id = item.runtimeId;
	}

	bool Ready(const items::ItemInfo& source) noexcept {
		if (invalid || boxes != 1 || !target.runtimeId) return false;
		// Compare all other items across the transition, including the carried Cube.
		if (target.container == source.container) cells[target.y * 10 + target.x] = 0;
		else if (target.container == C::Inventory) cells[100 + target.y * 10 + target.x] = 0;
		else return false;
		return true;
	}
};

enum class Step { Cancel, Wait, Send };
struct Receipt {
	ConnectionId connection {};
	D2RL::PlayerHandle player {};
	uint64_t view {}, deadline {};
	items::ItemInfo source {};
	uint32_t ownerId {};
	Snapshot before {};
	bool sent = false;

	bool Live(ConnectionId current, uint64_t tick) const noexcept {
		return view && connection.epoch && connection == current && tick < deadline;
	}

	Step Next(Snapshot& now) const noexcept {
		if (!now.Ready(source) || now.cells != before.cells) return Step::Cancel;
		if (now.target.container == source.container) return sent ? Step::Cancel : Step::Wait;
		return sent ? Step::Wait : Step::Send;
	}
};
}  // namespace hotkeys::binds
