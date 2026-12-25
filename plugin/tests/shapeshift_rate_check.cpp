// Host self-check of common/shapeshift_rate.h (#3615): 1.13c's Werewolf and Werebear attack frames. Frame counts are animdata.d2's:
// Druid staff attack DZA1STF 17, wolf 40NU 9 and 40A1 13, bear TGNU 10 and TGA1 12.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target shapeshift_rate_check
#include "shapeshift_rate.h"

#include <cstdio>

namespace {

using namespace pd2::shapeshift;

struct Form {
	int32_t neutral, attack, speed;
};
constexpr Form Wolf {9, 13, 256}, Bear {10, 12, 224};

// The unit's rate as the setter builds it: 100 - weapon speed + skill IAS + the item IAS after its 120 / (120 + IAS) cut
constexpr auto UnitRate(int32_t speed, int32_t weaponIas, int32_t gearIas, int32_t skillIas) -> int32_t {
	const int32_t ias = weaponIas + gearIas;
	return 100 - speed + skillIas + 120 * ias / (120 + ias);
}

// An attack of n frames at rate r ends on tick ceil(256 n / r) - 1
constexpr auto Frames(const Form& form, int32_t speed, int32_t weaponIas, int32_t gearIas, int32_t skillIas) -> int32_t {
	const int32_t r = AttackRate(form.neutral, WeaponFrames(17, 256, weaponIas - speed), form.speed,
	                             UnitRate(speed, weaponIas, gearIas, skillIas));
	return (256 * form.attack + r - 1) / r - 1;
}

}  // namespace

int main() {
	int fail = 0;
	const auto check = [&](const char* name, int32_t got, int32_t want) {
		std::printf("%s  %s: %d (want %d)\n", got == want ? "PASS" : "FAIL", name, got, want);
		fail += got == want ? 0 : 1;
	};
	// weapon speed, weapon IAS / other gear IAS / skill IAS
	check("wolf 0, 0/0/0", Frames(Wolf, 0, 0, 0, 0), 24);
	check("wolf 0, 0/60/60", Frames(Wolf, 0, 0, 60, 60), 14);
	check("wolf 0, 40/20/60", Frames(Wolf, 0, 40, 20, 60), 9);
	check("wolf 20, 40/40/80", Frames(Wolf, 20, 40, 40, 80), 11);
	check("wolf -10, 80/40/80", Frames(Wolf, -10, 80, 40, 80), 6);
	check("bear 0, 0/0/0", Frames(Bear, 0, 0, 0, 0), 20);
	check("bear 0, 0/60/0", Frames(Bear, 0, 0, 60, 0), 14);
	check("bear -10, 80/40/80", Frames(Bear, -10, 80, 40, 80), 5);

	check("rate caps at 175", AttackRate(9, 17, 256, 250), AttackRate(9, 17, 256, 175));
	check("175 is not cut", AttackRate(9, 17, 256, 175), 135 * 175 / 100);
	check("rate floor 15", AttackRate(9, 17, 256, -40), 135 * 15 / 100);
	check("no weapon: 19 frames", AttackRate(9, NoWeaponFrames, 256, 100), 121);
	check("a weapon rate of 0 takes the form's own speed", AttackRate(10, WeaponFrames(17, 256, -100), 224, 100), 224);
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
