#include "lucion_dash.h"

#include <cstdio>

int main() {
	pd2::lucion::ClientDashes dashes;
	int unit = 0, velocities = 0, starts = 0, landings = 0;
	auto frame = [&](uint16_t target, bool active = true, bool arrived = false) {
		dashes.frame(&unit, target, 80, active, arrived, [&] { ++velocities; },
		             [&] { ++starts; }, [&] { ++landings; });
	};
	frame(100);
	frame(100);
	if (velocities != 1 || starts != 1 || landings) return 1;
	dashes.gameLeft();  // No landing. The allocator and path both repeat in the next game.
	frame(100);
	if (velocities != 2 || starts != 2 || landings) {
		std::printf("After rejoin: %d velocities, %d starts, %d landings\n", velocities, starts, landings);
		return 2;
	}
	frame(100);
	if (velocities != 2 || starts != 2 || landings) return 3;
	frame(101);
	frame(101);
	if (velocities != 3 || starts != 3 || landings) return 4;
	frame(101, false, true);
	frame(101, false, true);
	if (landings != 1) return 5;
	frame(101);
	if (velocities != 4 || starts != 4 || landings != 1) return 6;
	dashes.gameLeft();
	frame(101, false, true);
	return landings == 1 ? 0 : 7;
}
