// core-events/maps/dropped_unique.h: a named unique can be made again after it dropped, and the game's mask is as before.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target dropped_unique_check
#include "maps/dropped_unique.h"

#include <cstdio>

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	alignas(8) static uint8_t bytes[d2r::rva::GameUniquesDropped + 0x200] {};
	auto* game = reinterpret_cast<d2r::Game*>(bytes);
	auto* mask = reinterpret_cast<uint32_t*>(bytes + d2r::rva::GameUniquesDropped);
	// D2R's unique roll (0x443910): refuses a row whose bit is set, else sets it
	const auto roll = [&](int32_t row) {
		uint32_t& word = mask[row >> 5];
		const uint32_t bit = 1u << (row & 31);
		const bool made = (word & bit) == 0;
		word |= bit;
		return made;
	};
	const auto make = [&](int32_t row) {
		const DroppedUniqueHold hold {game, row};
		return roll(row);
	};
	for (const int32_t row : {0, 31, 32, 392, 399, 520}) {
		mask[row >> 5] = 0xffffffffu;
		check("a dropped unique is refused without the hold", !roll(row));
		check("a dropped unique is made", make(row));
		check("its bit and its neighbours' stay set", mask[row >> 5] == 0xffffffffu);
		mask[row >> 5] = 0;
		check("an undropped unique is made", make(row));
		check("no bit is left set, so it can still drop", mask[row >> 5] == 0);
	}
	std::printf("%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
