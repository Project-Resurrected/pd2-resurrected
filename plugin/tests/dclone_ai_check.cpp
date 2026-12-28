// Diablo Clone's immunity puts back his own resists (#3751).
#include "../core-events/dclone_ai.cpp"
#include "boss_resists.h"

// What the thinks need from other files; this check runs no think.
auto IdleWindow(Game*, Unit*, bool) noexcept -> bool { return false; }
auto ArenaSpotAt(int32_t, const char*, placements::Spot*) noexcept -> bool { return false; }
auto RegisterNihlathakAi(const D2RL::PluginContext*) noexcept -> bool { return false; }
auto NihlathakAiCounts(uint32_t out[5]) noexcept -> void {}

int main() {
	alignas(8) static uint8_t game[0x3000], unit[0x400];
	return boss_resists::Failures("Diablo Clone", [](bool on) {
		SetImmune(reinterpret_cast<Game*>(game), reinterpret_cast<Unit*>(unit), on);
	});
}
