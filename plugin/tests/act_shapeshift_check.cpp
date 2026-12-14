// Host self-check of plugin/common/act_shapeshift.h (#3385): PD2 0x10374da0's capture and recast decision.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target act_shapeshift_check
#include "act_shapeshift.h"

#include <cstdio>

namespace af = pd2::act_form;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

// A state's stat list as the engine keeps it: skill and level stats plus the frame it runs out
struct List {
	int32_t state, skill, level, expires;
};

// Lists the unit still holds; an expired form has none (its expiry freed it)
template <int N>
static auto CaptureFrom(const List (&lists)[N]) -> af::Form {
	return af::Capture(
	    [&](int32_t state) -> const List* {
		    for (const List& l : lists) {
			    if (l.state == state) {
				    return &l;
			    }
		    }
		    return nullptr;
	    },
	    [](const List* l, int32_t stat) { return stat == af::StatSkill ? l->skill : stat == af::StatLevel ? l->level : -1; });
}

static auto Same(af::Form a, af::Form b) -> bool {
	return a.skill == b.skill && a.level == b.level;
}

int main() {
	const List wolf[] = {{139, 223, 17, 5000}};
	CHECK("active wolf: Werewolf at its level", Same(CaptureFrom(wolf), {223, 17}) && af::Recast(CaptureFrom(wolf)));
	const List bear[] = {{140, 228, 9, 5000}};
	CHECK("active bear: Werebear at its level", Same(CaptureFrom(bear), {228, 9}) && af::Recast(CaptureFrom(bear)));
	const List vampire[] = {{176, 460, 30, 5000}};
	CHECK("active monsterset: Vampire Form", Same(CaptureFrom(vampire), {460, 30}) && af::Recast(CaptureFrom(vampire)));

	const List none[] = {{1, 1, 1, 5000}};
	CHECK("expired or no form: nothing recast", !af::Recast(CaptureFrom(none)));
	const List other[] = {{11, 50, 20, 5000}, {10, 40, 20, 5000}};
	CHECK("unrelated states are not recast", !af::Recast(CaptureFrom(other)));

	const List both[] = {{139, 223, 17, 5000}, {140, 228, 9, 5000}};
	CHECK("bear is checked before wolf, as in PD2", Same(CaptureFrom(both), {228, 9}));

	const List soon[] = {{139, 223, 17, 1}};
	const List late[] = {{139, 223, 17, 999999}};
	CHECK("remaining time is not carried: the recast is a full cast", Same(CaptureFrom(soon), CaptureFrom(late)));

	const List noLevel[] = {{139, 223, 0, 5000}};
	CHECK("level 0: no recast", !af::Recast(CaptureFrom(noLevel)));
	const List noSkill[] = {{139, 0, 17, 5000}};
	CHECK("skill 0: no recast", !af::Recast(CaptureFrom(noSkill)));

	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
