#include "binds/receipt.h"
#include <cstdio>

using namespace hotkeys::binds;
using pd2::affinity::Code;
using Info = D2RL::Items::ItemInfo;

int main() {
	int failures = 0;
	auto check = [&](bool ok, const char* label) {
		if (!ok) { std::printf("FAIL %s\n", label); ++failures; }
	};
	constexpr uint64_t cell = (uint64_t{3} << 32) | 2;
	Info ring {.code = Code("rin"), .runtimeId = 12, .container = C::PersonalStash, .x = 2, .y = 3,
	           .quantity = 1, .generationSeed = 27};
	Info box {.code = Box, .runtimeId = 8, .container = C::Inventory, .x = 1, .y = 1};
	Info other {.code = Code("amu"), .runtimeId = 14, .container = C::Cube, .x = 1, .y = 2};
	check(CanStage(ring, cell) && !CanStage(ring, cell + 1), "actual cell");
	auto changed = ring;
	changed.code = Code("imma");
	check(!CanStage(changed, cell), "reserved");
	changed.code = Code("r01");
	check(!CanStage(changed, cell), "stack base");
	changed = ring;
	for (int quantity : {0, 2, 50, 51, 255}) {
		changed.quantity = quantity;
		check(!CanStage(changed, cell), "ambiguous or oversized");
	}
	ring.container = C::SharedStash;
	ring.sharedStashPage = UINT32_MAX;
	check(!CanStage(ring, cell), "unknown page");
	ring.sharedStashPage = pd2::affinity::MapsPage;
	check(!CanStage(ring, cell), "reserved page");
	ring.sharedStashPage = 2;
	check(CanStage(ring, cell), "ordinary shared");
	Receipt pending {{7, 9}, 42, 11, 1500, ring};
	check(pending.Live({7, 9}, 1499) && !pending.Live({7, 9}, 1500) && !pending.Live({8, 9}, 1) &&
	      !pending.Live({7, 10}, 1), "deadline, generation and epoch");
	auto snapshot = [&](Info target) {
		Snapshot s {};
		s.Observe(box, ring);
		s.Observe(other, ring);
		s.Observe(target, ring);
		return s;
	};
	pending.before = snapshot(ring);
	check(pending.before.Ready(ring), "preflight");
	auto now = snapshot(ring);
	check(pending.Next(now) == Step::Wait, "dispatch alone is not a receipt");
	changed = ring;
	++changed.sharedStashPage;
	now = snapshot(changed);
	check(pending.Next(now) == Step::Cancel, "changed shared page");
	changed = ring;
	++changed.x;
	now = snapshot(changed);
	check(pending.Next(now) == Step::Cancel, "source moved");
	Info arrived = ring;
	arrived.container = C::Inventory;
	arrived.x = 6;
	arrived.y = 0;
	now = snapshot(arrived);
	check(pending.Next(now) == Step::Send && now.target.x == 6 && now.target.y == 0, "fresh backpack position");
	now = snapshot(arrived);
	now.Observe(ring, ring);
	check(pending.Next(now) == Step::Cancel, "ambiguous duplicate");
	now = snapshot(arrived);
	now.boxes = 0;
	check(pending.Next(now) == Step::Cancel, "missing Cube");
	++other.x;
	now = snapshot(arrived);
	check(pending.Next(now) == Step::Cancel, "Cube rearranged");
	--other.x;
	changed = arrived;
	++changed.runtimeId;
	now = snapshot(changed);
	check(pending.Next(now) == Step::Cancel, "replacement with same code");
	changed = arrived;
	++changed.generationSeed;
	now = snapshot(changed);
	check(pending.Next(now) == Step::Cancel, "recycled ID");
	pending.sent = true;
	now = snapshot(arrived);
	check(pending.Next(now) == Step::Wait && now.target.container == C::Inventory, "no resend or rollback");
	for (auto code : {Box, Code("r01"), Code("imma"), Code("zzz")}) {
		changed = ring;
		changed.code = code;
		check(!CanStage(changed, cell), "container, stock-tab stack, reserved or unknown");
	}
	// #2130: a plain stash stack moves whole, up to the 50 a backpack stack holds
	for (auto code : {Code("r01s"), Code("key"), Code("ibk")}) {
		changed = ring;
		changed.code = code;
		for (int quantity : {0, 51, 255}) {
			changed.quantity = quantity;
			check(!CanStage(changed, cell), "empty or oversized stack");
		}
		for (int quantity : {1, 2, 50}) {
			changed.quantity = quantity;
			check(CanStage(changed, cell), "whole stack");
		}
	}
	ring.code = Code("qui");  // quilted armor, 2x3
	ring.x = 8;
	ring.y = 7;
	constexpr uint64_t corner = (uint64_t{9} << 32) | 9;
	check(CanStage(ring, corner) && !CanStage(ring, corner + 1) && !CanStage(ring, corner - 2), "inside footprint");
	changed = ring;
	++changed.x;
	check(!CanStage(changed, corner), "stash overflow");
	for (auto page : {C::PersonalStash, C::SharedStash}) {
		ring.container = page;
		pending = {{7, 9}, 42, 11, 1500, ring};
		pending.before = snapshot(ring);
		check(pending.before.Ready(ring), "armor preflight");
		arrived = ring;
		arrived.container = C::Inventory;
		arrived.y = 5;
		now = snapshot(arrived);
		check(pending.Next(now) == Step::Send, "whole armor receipt at backpack edge");
		++arrived.y;
		now = snapshot(arrived);
		check(pending.Next(now) == Step::Cancel, "backpack overflow");
		arrived.y = 2;
		check(BottomRow(arrived) == 4, "crosses padlock boundary");
		arrived.x = 0;
		now = snapshot(arrived);
		check(pending.Next(now) == Step::Cancel, "overlaps carried Cube");
	}
	other.x = 1;
	other.y = 1;
	other.code = Code("cap");
	now = snapshot(ring);
	check(!now.Ready(ring), "fragmented Cube");
	other.x = 3;
	now = snapshot(ring);
	check(now.invalid && BottomRow(other) < 0, "Cube overflow");
	other.x = 0;
	other.code = Box;
	now = snapshot(ring);
	check(now.invalid, "nested Cube");
	other.code = Code("amu");
	now = snapshot(ring);
	for (int y : {2, 5}) {
		for (int x = 3; x < 10; x += 2) {
			Info blocker {.code = Code("rin"), .runtimeId = uint32_t(100 + y * 10 + x), .container = C::Inventory, .x = x, .y = y};
			now.Observe(blocker, ring);
		}
	}
	Info blocker {.code = Code("rin"), .runtimeId = 99, .container = C::Inventory, .x = 1, .y = 5};
	now.Observe(blocker, ring);
	check(!now.invalid && !now.Ready(ring), "fragmented backpack");
	pending.before = snapshot(ring);
	check(pending.before.Ready(ring), "stable grids");
	arrived.x = 6;
	++box.generationSeed;
	now = snapshot(arrived);
	check(pending.Next(now) == Step::Cancel, "replaced carried Cube");
	--box.generationSeed;
	++other.quantity;
	now = snapshot(arrived);
	check(pending.Next(now) == Step::Cancel, "changed neighboring quantity");
	--other.quantity;
	++arrived.itemSeed;
	now = snapshot(arrived);
	check(pending.Next(now) == Step::Cancel, "changed item seed");
	return failures;
}
