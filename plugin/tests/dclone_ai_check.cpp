// Diablo Clone's immunity puts back his own resists (#3751) and strips poison and open wounds (#4080).
#include "../core-events/dclone_ai.cpp"
#include "boss_resists.h"

// What the thinks need from other files; this check runs no think.
auto IdleWindow(Game*, Unit*, bool) noexcept -> bool { return false; }
auto ArenaSpotAt(int32_t, const char*, placements::Spot*) noexcept -> bool { return false; }
int strips = 0, stateSets = 0;  // immune calls, and the ones that also switch his state
bool stateOn = false;
auto ImmunityStates(Game*, Unit*, bool on, bool setState) noexcept -> int {
	strips += on ? 1 : 0;
	if (setState) {
		++stateSets;
		stateOn = on;
	}
	return 0;
}
auto RegisterNihlathakAi(const D2RL::PluginContext*) noexcept -> bool { return false; }
auto NihlathakAiCounts(uint32_t out[5]) noexcept -> void {}

int main() {
	alignas(8) static uint8_t game[0x3000], unit[0x400];
	const auto toggle = [](bool on) { SetImmune(reinterpret_cast<Game*>(game), reinterpret_cast<Unit*>(unit), on); };
	int failures = boss_resists::Failures("Diablo Clone", toggle);
	// Poison or open wounds can land between two thinks: PD2 strips them on every think he is immune
	strips = stateSets = 0;
	toggle(true);
	toggle(true);
	toggle(true);
	const bool every = strips == 3 && stateSets == 1 && stateOn;
	toggle(false);
	toggle(false);
	const bool off = strips == 3 && stateSets == 2 && !stateOn;
	std::printf("%s each immune think strips poison and open wounds, his state changes once\n%s no strip while he can be hurt\n",
	            every ? "PASS" : "FAIL", off ? "PASS" : "FAIL");
	return failures + !every + !off;
}
