// Host self-check of plugin/common/parry_roll.h (#1466): the cap, Lucion's third, the roll test.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target parry_roll_check
#include "parry_roll.h"

#include <cstdio>
#include <cstdlib>

namespace pp = pd2::parry;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	CHECK("no block chance, no parry", pp::Chance(0, false) == 0 && pp::Chance(-5, false) == 0);
	CHECK("chance passes through under the cap", pp::Chance(40, false) == 40);
	CHECK("chance is capped at 75", pp::Chance(120, false) == 75 && pp::Chance(75, false) == 75);
	CHECK("Lucion's hits: a third, cap first", pp::Chance(60, true) == 20 && pp::Chance(120, true) == 25);
	CHECK("roll 39 parries at 40, roll 40 does not", pp::Parries(40, 39) && !pp::Parries(40, 40));
	CHECK("roll uses % 100", pp::Parries(40, 139) && !pp::Parries(40, 140));
	CHECK("chance 0 never parries", !pp::Parries(0, 0));
	int hits = 0;
	for (uint32_t r = 0; r < 100; ++r) hits += pp::Parries(pp::Chance(200, false), r) ? 1 : 0;
	CHECK("capped chance parries 75 of 100 rolls", hits == 75);
	CHECK("claws: player walk and run are D2R's skipped modes", pp::D2RSkipsBlock(0, 2) && pp::D2RSkipsBlock(0, 3) && !pp::D2RSkipsBlock(0, 1) && !pp::D2RSkipsBlock(0, 0xf));
	CHECK("claws: monster walk and run (0xf) are skipped", pp::D2RSkipsBlock(1, 2) && pp::D2RSkipsBlock(1, 0xf) && !pp::D2RSkipsBlock(1, 3));
	CHECK("class 5 rolls in any mode, class 13 only where D2R skips", pp::RollsPd2Block(5, 0, 1) && pp::RollsPd2Block(13, 0, 3) && !pp::RollsPd2Block(13, 0, 1) && !pp::RollsPd2Block(2, 0, 3));
	pp::AvoidWindow w;  // no-avoid window (#1482): an avoid at frame 100 blocks 101-103, frame 104 may avoid again
	constexpr pp::AvoidWindow::Player a {1, 10, 7}, b {1, 11, 7};
	CHECK("fresh player is not blocked", !w.Blocked(a, 100));
	w.Set(a, 100);
	CHECK("the avoid's own frame is refused too", w.Blocked(a, 100));
	CHECK("frames 101-103 are blocked", w.Blocked(a, 101) && w.Blocked(a, 102) && w.Blocked(a, 103));
	CHECK("another player is not blocked", !w.Blocked({1, 10, 8}, 101));
	CHECK("another game at the same address can roll at frame 101", !w.Blocked(b, 101));
	CHECK("another game with the same game ID can roll at frame 101", !w.Blocked({2, 10, 7}, 101));
	w.Set(b, 101);
	CHECK("each game keeps its own deadline", w.Blocked(a, 103) && !w.Blocked(a, 104) && w.Blocked(b, 104) && !w.Blocked(b, 105));
	CHECK("a large frame rollback invalidates the window", !w.Blocked(a, 3));
	w.Set(a, 103);
	CHECK("a new avoid moves the window", w.Blocked(a, 106) && !w.Blocked(a, 107));
	for (uint32_t i = 1; i <= 40; ++i) w.Set({1, 10, i}, 500);  // more players than slots: still bounded, newest kept
	CHECK("full table keeps the newest", w.Blocked({1, 10, 40}, 501));
	pp::AvoidWindow sequential;
	sequential.Set(a, 100);
	CHECK("same session refuses the repeat at 101", sequential.Blocked(a, 101));
	sequential.SessionChanged();
	CHECK("a fresh session can reuse the entire player key at 101", !sequential.Blocked(a, 101));
	sequential.Set(a, 101);
	CHECK("the new session has its own four frames", sequential.Blocked(a, 104) && !sequential.Blocked(a, 105));
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
