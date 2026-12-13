#pragma once

#include "transfer.h"
#include "guest_stash.h"
#include <array>

namespace hotkeys::binds {

// ItemInfo has no dimensions and a one-unit stack also reports quantity one.
// The build reads every base, including ineligible items that still occupy space.
struct Base {
	int width, height;
	bool ordinary, stack;
};
constexpr Base Lookup(uint32_t code) noexcept {
	switch (code) {
#include "guest_item_grid.inc"
	default: return {};
	}
}

struct Grid {
	int offset, width, height;

	constexpr bool Contains(int x, int y, Base base) const noexcept {
		return base.width > 0 && base.height > 0 && x >= 0 && y >= 0 &&
		       x <= width - base.width && y <= height - base.height;
	}
	constexpr int End() const noexcept { return offset + width * height; }
	constexpr int Index(int x, int y) const noexcept { return offset + y * width + x; }
};
constexpr Grid Stash {0, 10, 10}, Pack {Stash.End(), 10, 8}, Cube {Pack.End(), 4, 4};

// Only use the host's freshly resolved item. A tall item can straddle the padlock.
constexpr int BottomRow(const items::ItemInfo& item) noexcept {
	const auto grid = item.container == C::Inventory ? Pack : Cube;
	const auto base = Lookup(item.code);
	return grid.Contains(item.x, item.y, base) ? item.y + base.height - 1 : -1;
}

constexpr bool CanStage(const items::ItemInfo& item, uint64_t cell) noexcept {
	const auto base = Lookup(item.code);
	const auto x = uint32_t(cell), y = uint32_t(cell >> 32);
	return (item.container == C::PersonalStash ||
	        (item.container == C::SharedStash && item.sharedStashPage < pd2::affinity::FirstReservedPage)) &&
	       // a stack moves whole only: past 50 the host's capped Cube split would leave the rest in the backpack
	       item.runtimeId && (base.stack ? item.quantity >= 1 && item.quantity <= pd2::affinity::WithdrawMax : item.quantity == 1) &&
	       item.code != Box && base.ordinary &&
	       Stash.Contains(item.x, item.y, base) && x - uint32_t(item.x) < uint32_t(base.width) &&
	       y - uint32_t(item.y) < uint32_t(base.height) && guest_stash::Ordinary(item.container, item.code, 0);
}

struct Identity {
	uint32_t id, code, classId, seed, itemSeed;
	items::Quality quality;
	int32_t quantity;
	bool operator==(const Identity&) const = default;
};
constexpr Identity Identify(const items::ItemInfo& item) noexcept {
	return {item.runtimeId, item.code, item.classId, item.generationSeed, item.itemSeed, item.quality, item.quantity};
}

// Copy identities only. Enumeration order may change, but every occupied cell
// except the one moving item must survive the stock withdrawal unchanged.
struct Snapshot {
	std::array<Identity, Cube.End()> cells {};
	items::ItemInfo target {};
	unsigned boxes = 0;
	bool invalid = false;

	void Observe(const items::ItemInfo& item, const items::ItemInfo& source) noexcept {
		const bool backpack = item.container == C::Inventory;
		const bool cube = item.container == C::Cube;
		const bool stored = item.container == source.container &&
		    (source.container != C::SharedStash || item.sharedStashPage == source.sharedStashPage);
		if (item.runtimeId == source.runtimeId) {
			if (target.runtimeId || (!stored && !backpack) || Identify(item) != Identify(source) ||
			    (stored && (item.x != source.x || item.y != source.y))) invalid = true;
			target = item;
		}
		if (!backpack && !cube && !stored) return;
		if (backpack && item.code == Box) ++boxes;
		const auto grid = cube ? Cube : backpack ? Pack : Stash;
		const auto base = Lookup(item.code);
		if (!item.runtimeId || !grid.Contains(item.x, item.y, base) || (cube && item.code == Box)) {
			invalid = true;
			return;
		}
		for (int y = item.y; y < item.y + base.height; ++y) {
			for (int x = item.x; x < item.x + base.width; ++x) {
				auto& slot = cells[grid.Index(x, y)];
				if (slot.id) invalid = true;
				slot = Identify(item);
			}
		}
	}

	bool Fits(Grid grid, Base base) const noexcept {
		for (int y = 0; y <= grid.height - base.height; ++y) {
			for (int x = 0; x <= grid.width - base.width; ++x) {
				bool free = true;
				for (int j = 0; j < base.height && free; ++j)
					for (int i = 0; i < base.width; ++i)
						if (cells[grid.Index(x + i, y + j)].id) free = false;
				if (free) return true;
			}
		}
		return false;
	}

	bool Ready(const items::ItemInfo& source) noexcept {
		if (invalid || boxes != 1 || !target.runtimeId) return false;
		const auto grid = target.container == C::Inventory ? Pack : Stash;
		const auto base = Lookup(source.code);
		for (int y = 0; y < base.height; ++y)
			for (int x = 0; x < base.width; ++x)
				cells[grid.Index(target.x + x, target.y + y)] = {};
		return Fits(Pack, base) && Fits(Cube, base);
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
