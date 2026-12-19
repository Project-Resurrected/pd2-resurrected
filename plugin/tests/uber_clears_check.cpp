// Host self-check of core-rules/alpha/uber_clears.h (#3509): the five cases on all five encounters.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target uber_clears_check
#include "alpha/uber_clears.h"

#include <cstdio>
#include <cstring>

int main() {
	using namespace pd2::alpha;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	constexpr int32_t Town = 109;

	struct Encounter { const char* name; int32_t level, other; uint32_t lastRow; Uber uber; };
	// `other`: a second level of the same arena where there is one (Rathma), else the arena itself.
	const Encounter encounters[] = {
	    {"Uber Tristram", 136, 136, 709, Uber::Tristram}, {"Diablo Clone", 170, 170, 806, Uber::DiabloClone},
	    {"Rathma", 224, 226, 953, Uber::Rathma}, {"Lucion", 227, 227, 1129, Uber::Lucion},
	    {"Colossal Ancients", 137, 137, 747, Uber::Ancients}};
	char label[96];
	for (const auto& e : encounters) {
		const auto done = Completes(e.lastRow, e.other, true);
		ArenaWatch::Seen out {};
		std::snprintf(label, sizeof(label), "%s: completion on its last boss", e.name);
		check(label, done == e.uber);

		ArenaWatch w;
		w.See(e.level, "Solo", 1, true);
		std::snprintf(label, sizeof(label), "%s: one player alone gets credit", e.name);
		check(label, w.Complete(done, out) && out.who == "Solo" && out.local && out.unit == 1);

		w.See(e.level, "Solo", 1, true);
		w.See(Town, "Solo", 1, true);   // died or left
		w.See(e.other, "Solo", 7, true);  // back, even after leaving the game (a new unit, same verified identity)
		std::snprintf(label, sizeof(label), "%s: leave or die and re-enter keeps credit", e.name);
		check(label, w.Complete(done, out) && out.unit == 7);

		w.See(e.level, "unit:1:4", 4, false);  // an unverified guest, then its rejoin as a new unit
		w.See(e.level, "unit:1:9", 9, false);
		std::snprintf(label, sizeof(label), "%s: an unverified rejoin is a second player", e.name);
		check(label, !w.Complete(done, out));

		w.See(e.level, "Host", 1, true);
		w.See(Town, "Guest", 2, false);
		w.See(100, "Guest", 2, false);
		std::snprintf(label, sizeof(label), "%s: another player who never enters does not void", e.name);
		check(label, w.Complete(done, out) && out.who == "Host");

		w.See(e.level, "Host", 1, true);
		w.See(e.other, "Guest", 2, false);
		w.See(Town, "Guest", 2, false);  // gone before the kill
		std::snprintf(label, sizeof(label), "%s: a second player entering at any point voids", e.name);
		check(label, !w.Complete(done, out));

		w.See(e.level, "Guest", 2, false);  // challenger first, lands the last hit
		w.See(e.level, "Host", 1, true);
		w.See(e.level, "Guest", 2, false);
		std::snprintf(label, sizeof(label), "%s: co-op voids even when the challenger kills", e.name);
		check(label, !w.Complete(done, out));

		w.See(e.level, "Guest", 2, false);
		std::snprintf(label, sizeof(label), "%s: a guest soloist is named for delivery", e.name);
		check(label, w.Complete(done, out) && !out.local && out.unit == 2);
		w.See(Town, "Host", 1, true);  // the host waits in town for the whole fight
		w.See(e.level, "Guest", 2, false);
		w.See(Town, "Host", 1, true);
		std::snprintf(label, sizeof(label), "%s: a guest alone in the arena, host in town, gets the clear", e.name);
		check(label, w.Complete(done, out) && out.who == "Guest" && !out.local && out.unit == 2);
		std::snprintf(label, sizeof(label), "%s: the clear is not credited twice", e.name);
		check(label, !w.Complete(done, out));

		w.See(e.level, "Guest", 2, false);
		w.See(e.other, "Host", 1, true);  // the host steps into the arena, then back to town
		w.See(Town, "Host", 1, true);
		std::snprintf(label, sizeof(label), "%s: a host entering the guest's arena voids it for both", e.name);
		check(label, !w.Complete(done, out));

		std::snprintf(label, sizeof(label), "%s: nobody seen, no credit", e.name);
		check(label, !w.Complete(done, out));
	}

	check("each arena keeps its own players",
	      [] { ArenaWatch w; ArenaWatch::Seen o {}; w.See(136, "A", 1, true); w.See(227, "B", 2, false);
	           return w.Complete(Uber::Tristram, o) && w.Complete(Uber::Lucion, o) && !o.local; }());
	check("a boss outside its arena completes nothing",
	      Completes(806, 136, true) == Uber::None && Completes(1129, 170, true) == Uber::None &&
	          Completes(745, 120, true) == Uber::None && Completes(156, 136, true) == Uber::None);
	check("multi-boss encounters close only on the full set",
	      Completes(704, 136, false) == Uber::None && Completes(952, 225, false) == Uber::None &&
	          Completes(746, 137, false) == Uber::None);
	int32_t mask = 0;
	const bool first = CloseMask(mask, AncientBit(745), 7), again = CloseMask(mask, AncientBit(745), 7),
	           second = CloseMask(mask, AncientBit(747), 7), last = CloseMask(mask, AncientBit(746), 7),
	           after = CloseMask(mask, AncientBit(746), 7);
	check("Ancients close once, on the third", !first && !again && !second && last && !after);
	check("every encounter has its catalog key",
	      std::strcmp(ClearKeys[static_cast<int>(Uber::Ancients)], "clear:colossalancients") == 0 &&
	          std::strcmp(ClearKeys[static_cast<int>(Uber::Tristram)], "clear:ubertristram") == 0);

	std::printf("%s\n", fail ? "FAILED" : "ALL PASSED");
	return fail ? 1 : 0;
}
