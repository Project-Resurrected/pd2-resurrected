// The uber tier scaling reaches every level of an uber fight (#3750): Rathma's second and third are bound without the uber entry
// rules, and their bosses and adds spawned unscaled.
#include "uber_scaling.h"

#include <cstdio>

int main() {
	int failures = 0;
	const auto check = [&](const char* name, bool ok) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
		failures += ok ? 0 : 1;
	};
	for (const char* encounter : {"rathma1", "rathma2", "rathma3", "lucion"}) {
		const int32_t level = placements::LevelOf(encounter);
		check(encounter, level > 0 && ScalesUberMonsters(level));
	}
	check("only the first Rathma level has the uber entry rules",
	      placements::IsUberLevel(224) && !placements::IsUberLevel(225) && !placements::IsUberLevel(226));
	check("no act level is scaled", !ScalesUberMonsters(1) && !ScalesUberMonsters(109) && !ScalesUberMonsters(132) && !ScalesUberMonsters(-1));
	return failures;
}
