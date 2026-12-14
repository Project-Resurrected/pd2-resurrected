// PD2's open wounds and crushing blow credits to the damage meter (#3386; ProjectDiablo.dll events 15 and 16).
#include "dps_credit_v1.h"

#include <cstdio>
#include <cstdlib>

namespace {

int g_failed = 0;

void Expect(int32_t got, int32_t want, const char* what) {
	if (got != want) {
		std::printf("FAIL %s: got %d, want %d\n", what, got, want);
		++g_failed;
	}
}

}  // namespace

int main() {
	using pd2r::dps::OpenWoundsCredit;
	const int32_t life = 100000 * 256;
	// A new list or a stack: 5 frames of the hit's own per-frame damage, (5 x damage) >> 8.
	Expect(OpenWoundsCredit(1483, false, 0, life), 28, "stack: 5 x 1483 / 256");
	Expect(OpenWoundsCredit(51, false, 0, life), 0, "stack: under one life point credits nothing");
	// At 3 stacks the hit only refreshes: damage x (125 - frames left) / 125 / 100.
	Expect(OpenWoundsCredit(25000, true, 25, life), 200, "refresh: 25000 x 100/125 / 100");
	Expect(OpenWoundsCredit(25000, true, 125, life), 0, "refresh of a full list: nothing");
	Expect(OpenWoundsCredit(25000, true, 0xFFFFFFF0u, life) <= 0, true, "refresh of an ended list (unsigned): nothing");
	// Never more than the target's life.
	Expect(OpenWoundsCredit(1483, false, 0, 10 * 256), 10, "capped at the target's life");
	Expect(OpenWoundsCredit(1483, false, 0, 0), 0, "a dead target: nothing");
	using pd2r::dps::CrushingBlowCredit;
	Expect(CrushingBlowCredit(256000.0, 1000000), 1000, "blow below the life left: the blow");
	Expect(CrushingBlowCredit(256000.0, 2560), 10, "life left below the blow: the life left");
	Expect(CrushingBlowCredit(256000.0, 0), 0, "a killing blow: nothing (PD2 reads the life after it)");
	Expect(CrushingBlowCredit(0.0, 1000000), 0, "no blow (100% damage resist): nothing");
	Expect(CrushingBlowCredit(511.9, 1000000), 1, "truncated");
	if (g_failed != 0) {
		return EXIT_FAILURE;
	}
	std::printf("dps_credit_check: ok\n");
	return EXIT_SUCCESS;
}
