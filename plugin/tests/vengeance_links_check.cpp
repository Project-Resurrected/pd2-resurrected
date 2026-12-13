#include "vengeance_links.h"

namespace d2r {
struct Game {};
struct Unit {};
}

int main() {
	using namespace pd2r::skills;
	d2r::Game retired, current;
	d2r::Unit victim, other;
	VengeanceLinks links;
	const VengeanceLink fresh {&victim, 7, &current, 0, 42, 111, 20, 2};
	for (uint32_t id : {7u, 8u}) {
		links.Reset(true);
		links.Add({&victim, id, &current, 0, 11, 111, 1, 1});
		links.Reset(false);
		if (links.Add(fresh) || links.Take(&current, &victim, id).unit) return 1;
		links.Reset(true);
		if (links.Take(&current, &victim, id).unit) return 2;  // game address reused

		for (int i = 0; i < 254; ++i) links.Add({&other, 9, &current, 0, 10, 111, 5, 1});
		links.Add({&victim, id, &retired, 0, 11, 111, 1, 1});
		links.Add({&victim, id, &current, 0, 12, 111, 1, 1});
		if (!links.Add(fresh)) return 3;  // slot zero
		const auto due = links.Take(&current, &victim, 7);
		if (due.game != &current || due.casterId != 42 || due.level != 20 || due.link != 2) return 4;
		if (links.Take(&current, &victim, 7).unit || links.Take(&current, &victim, id).unit) return 5;
		if (links.Take(&current, &other, 9).casterId != 10) return 6;
		links.Add(fresh);
		if (links.Take(&retired, &victim, id).casterId != 11) return 7;
		if (links.Take(&current, &victim, 8).unit) return 8;
	}
	return 0;
}
