// Host self-check of plugin/common/hand_layers.h (#3860): which weapon mastery's melee splash radius counts for the weapon in hand.
// The masteries' numbers are skills.txt's at level 20: One Handed min(lvl, 20) on 1han, Two Handed min(20 + lvl, 40) on 2han.
//   cmake --build plugin/build --config Release --target hand_layers_check
#include "hand_layers.h"

#include <cstdio>

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

using namespace pd2::hand_layers;

namespace {

constexpr int OneHandMastery = 20, TwoHandMastery = 40;

// The sum HandStatSum (core-rules item/books.cpp) makes for a weapon that is one-handed or two-handed (never both in weapons.txt)
constexpr auto Splash(bool twoHanded, Other other, bool dualWields) noexcept -> int {
	const Hands hands {.other = other, .twoHanded = twoHanded, .dualWields = dualWields};
	return (Counts(Layer::OneHand, !twoHanded, hands) ? OneHandMastery : 0) + (Counts(Layer::TwoHand, twoHanded, hands) ? TwoHandMastery : 0);
}

}  // namespace

int main() {
	CHECK("a one-handed weapon alone: One Handed", Splash(false, Other::Empty, true) == OneHandMastery);
	CHECK("a one-handed weapon and a shield: One Handed", Splash(false, Other::Another, true) == OneHandMastery);
	CHECK("a two-handed weapon in both hands: Two Handed", Splash(true, Other::Same, true) == TwoHandMastery);
	CHECK("a two-handed sword alone: Two Handed", Splash(true, Other::Empty, true) == TwoHandMastery);
	CHECK("a Barbarian's two-handed sword beside another weapon: One Handed only", Splash(true, Other::Another, true) == OneHandMastery);
	CHECK("a class that cannot hold two weapons: neither", Splash(true, Other::Another, false) == 0);
	CHECK("any other item type counts as it is", Counts(Layer::Other, true, {Other::Another, true, true}) &&
	                                                 !Counts(Layer::Other, false, {Other::Another, true, true}));
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
