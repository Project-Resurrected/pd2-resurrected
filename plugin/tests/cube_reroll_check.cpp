#include "cube_leftover.h"
#include "cube_reroll.h"

int main() {
	using namespace pd2::cubeleftover;
	using pd2::reroll::Inputs;
	const Inputs press {{10, 58}, {11, 3}, 2};
	Inputs inventory {};
	inventory.Add(true, 11, 3);
	inventory.Add(false, 10, 58);
	if (!press.Matches(inventory) || press.Matches({{20, 58}, {21, 3}, 2}) ||
	    press.Matches({{10, 58}, {12, 3}, 2}) || press.Matches({{12, 58}, {11, 3}, 2}) ||
	    press.Matches({{10, 57}, {11, 3}, 2}) || press.Matches({{10, 58}, {11, 2}, 2})) {
		return 1;
	}
	inventory.Add(true, 11, 3);
	if (press.Matches(inventory) || Inputs{{10, 1}, {}, 2}.Valid() || Inputs{{10, 1}, {11, 0}, 2}.Valid()) {
		return 2;
	}
	if (OwnerOf(1, 1, false) != Owner::Local || OwnerOf(2, 1, true) != Owner::Named ||
	    OwnerOf(2, 1, false) != Owner::Unknown || JobRuns(true, true, false) || JobRuns(true, false, true)) {
		return 3;
	}
	Gate<Inputs> gate;
	const uint32_t first = gate.Begin(1, 2, 0, press);
	if (first == 0 || gate.Begin(1, 2, 0, press) != 0) return 4;
	const uint32_t other = gate.Begin(2, 2, 0, inventory);  // the same unit id in another game (#2141)
	const auto taken = gate.Take(first);
	if (other == 0 || !taken || !taken->Matches(press) || gate.Take(first) || !gate.Take(other)) return 5;
	return 0;
}
