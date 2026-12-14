// Host self-check of plugin/common/level_xp.h (#2026): PD2's level-difference XP factor for levels 20-24.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target level_xp_check
#include "level_xp.h"

#include <cstdio>
#include <cstdlib>

namespace lx = pd2::level_xp;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

// PD2 0x103745d0 step by step, as its assembly does it (idiv, shl 8, sub 0x40, then the two bounds)
static auto Pd2Factor(int32_t p, int32_t m) -> int32_t {
	int32_t d = m - p;
	if (d > 10) d = 10;
	int32_t f = (3 * p) / (p + 4 * d + d);
	f = (f << 8) - 0x40;
	if (f < 0xd) return 0xd;
	return f > 0x100 ? 0x100 : f;
}

int main() {
	CHECK("levels 20-24 only", !lx::Applies(19, 30) && lx::Applies(20, 21) && lx::Applies(24, 34) && !lx::Applies(25, 30));
	CHECK("a higher monster only", !lx::Applies(22, 22) && !lx::Applies(22, 10) && lx::Applies(22, 23));
	CHECK("gap 1-2 keeps all XP", lx::Factor(20, 21) == 256 && lx::Factor(24, 26) == 256);
	CHECK("level 20: 192 from gap 3, 13 from gap 9", lx::Factor(20, 23) == 192 && lx::Factor(20, 28) == 192 && lx::Factor(20, 29) == 13);
	CHECK("level 22: 13 from gap 9", lx::Factor(22, 30) == 192 && lx::Factor(22, 31) == 13);
	CHECK("level 23: 13 only at gap 10", lx::Factor(23, 32) == 192 && lx::Factor(23, 33) == 13);
	CHECK("level 24: 13 only at gap 10", lx::Factor(24, 33) == 192 && lx::Factor(24, 34) == 13);
	CHECK("gap is capped at 10", lx::Factor(20, 99) == lx::Factor(20, 30) && lx::Factor(24, 99) == 13);
	CHECK("scale truncates", lx::Scale(20, 23, 1001) == 750 && lx::Scale(20, 29, 1000) == 50 && lx::Scale(20, 29, 19) == 0);
	CHECK("full factor returns the XP", lx::Scale(21, 22, 0x7fffff) == 0x7fffff);
	CHECK("hirelings get no factor at any level (#3383)", lx::RouteFor(false, 20, 23) == lx::Route::None &&
	                                                     lx::RouteFor(false, 50, 80) == lx::Route::None &&
	                                                     lx::RouteFor(false, 30, 1) == lx::Route::None);
	CHECK("players keep their route", lx::RouteFor(true, 20, 23) == lx::Route::Pd2 && lx::RouteFor(true, 25, 30) == lx::Route::Stock &&
	                                  lx::RouteFor(true, 22, 22) == lx::Route::Stock && lx::RouteFor(true, 19, 30) == lx::Route::Stock);
	int mismatches = 0;
	for (int32_t p = lx::FirstLevel; p <= lx::LastLevel; ++p) {
		for (int32_t m = p + 1; m <= 99; ++m) {
			mismatches += lx::Factor(p, m) == Pd2Factor(p, m) ? 0 : 1;
			for (int32_t xp : {1, 7, 255, 256, 1000, 123457, 0x7fffff}) {
				const double pd2 = static_cast<double>(xp) * Pd2Factor(p, m) / 256.0;  // 0x1037c530, cvttsd2si
				mismatches += lx::Scale(p, m, xp) == static_cast<int32_t>(pd2) ? 0 : 1;
			}
		}
	}
	CHECK("matches PD2's steps for every level 20-24 and monster level to 99", mismatches == 0);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
