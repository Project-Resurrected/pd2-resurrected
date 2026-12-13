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
	return failures;
}
