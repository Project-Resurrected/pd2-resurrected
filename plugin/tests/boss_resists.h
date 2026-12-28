// A boss with its own resists and stat lists on top (the uber tier's damage resist, a curse), for the checks of the three
// uber immunities (#3751): however often the immunity comes and goes, the boss's own resists stay what they were.
#pragma once

#include "pd2_engine.h"

#include <cstdint>
#include <cstdio>
#include <map>

namespace boss_resists {

inline constexpr int32_t Stats[] = {39, 43, 41, 45, 37, 36};  // fire, cold, lightning, poison, magic, damage resist
inline std::map<int32_t, int32_t> own, lists;
inline std::map<uint32_t, int32_t> counters;

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

inline void BindAll() {
	Bind(d2r::sig::UnitStat, +[](d2r::Unit*, int32_t stat, int32_t) noexcept -> int32_t { return own[stat] + lists[stat]; });
	Bind(d2r::sig::UnitBaseStat, +[](d2r::Unit*, int32_t stat, int32_t) noexcept -> int32_t { return own[stat]; });
	Bind(d2r::sig::SetUnitStat, +[](d2r::Unit*, int32_t stat, int32_t value, int32_t) noexcept { own[stat] = value; });
	Bind(d2r::sig::GameCounter, +[](uint8_t*, uint32_t* key) noexcept -> int32_t* { return &counters[*key]; });
	Bind(d2r::sig::SetStateBit, +[](d2r::Unit*, int32_t, int32_t) noexcept {});
	Bind(d2r::sig::SetStateGfxFlag, +[](d2r::Unit*, int32_t, int32_t) noexcept {});
}

// toggle(on): the boss's own switch. Returns the number of failed checks.
template <class Toggle>
int Failures(const char* boss, Toggle toggle) {
	BindAll();
	own.clear(), lists.clear(), counters.clear();
	for (const int32_t s : Stats) own[s] = 50 + s;
	lists[36] = 21;   // eight entries into the arena: 3 x 7
	lists[39] = -60;  // Lower Resist while the immunity starts
	const auto before = own;
	int failures = 0;
	for (int phase = 1; phase <= 3; ++phase) {
		toggle(true);
		bool raised = true;
		for (const int32_t s : Stats) raised = raised && own[s] == 200;
		toggle(false);
		bool same = true;
		for (const int32_t s : Stats) same = same && own[s] == before.at(s);
		if (!raised || !same) std::printf("FAIL %s, immune phase %d: %s\n", boss, phase, raised ? "his own resists changed" : "not immune");
		failures += !raised || !same;
	}
	if (!failures) std::printf("PASS %s keeps his own resists\n", boss);
	return failures;
}

}  // namespace boss_resists
