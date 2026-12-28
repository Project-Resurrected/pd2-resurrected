// Lucion's immunity puts back his own resists (#3751).
#include "../core-events/lucion_ai.cpp"
#include "boss_resists.h"

// What the thinks need from other files; this check runs no think.
auto ImmunityStates(Game*, Unit*, bool, bool) noexcept -> int { return 0; }
auto IdleWindow(Game*, Unit*, bool) noexcept -> bool { return false; }
auto ArenaSpotOf(const char*, const char*, placements::Spot*) noexcept -> bool { return false; }
auto SetDarkness(Game*, Unit*, bool) noexcept -> void {}
auto PlayLevelSound(Game*, int32_t, int32_t) noexcept -> void {}

int main() {
	alignas(8) static uint8_t game[0x3000], unit[0x400];
	return boss_resists::Failures("Lucion", [](bool on) {
		SetImmune(reinterpret_cast<Game*>(game), reinterpret_cast<Unit*>(unit), on, true);
	});
}
