// core-events, core-rules: the four mutually exclusive PD2 cosmetic marker states.
#pragma once

#include "pd2_engine.h"

namespace pd2::aura {

// PD2 209, 218 and 239, translated by states.txt name to PD2R. The choices are LanCounter IDs.
constexpr int MaxLevelState = 256;
struct Boss { int choice; int state; const char* name; };
constexpr Boss Bosses[] = {{4, 255, "dclone"}, {6, 264, "rathma"}, {8, 285, "lucion"}};

// A missing preference keeps the old level-up listener from overriding a boss marker.
// No SDK service sets a bare state. As in D2R's 0x56bfe0 the graphics bit signals a change,
// including removal. Never clear a gameplay state or the entire graphics mask.
inline void Apply(d2r::Game* game, d2r::Unit* player, int choice = -1) noexcept {
	using namespace d2r::rva;
	const auto* tables = d2r::Engine<const uint8_t* (*)(uint32_t) noexcept>(DataTables)(d2r::DataFlag(game));
	if (!tables || d2r::At<uint64_t>(tables, TablesStateCount) <= Bosses[2].state) return;
	const auto has = d2r::Engine<int (*)(d2r::Unit*, int) noexcept>(UnitHasState);
	const auto set = [&](int state, bool on) {
		if ((has(player, state) != 0) == on) return;
		d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(SetStateBit)(player, state, on);
		d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(SetStateGfxFlag)(player, state, 1);
	};
	int selected = 0;
	for (auto boss : Bosses) {
		if (choice < 0 && has(player, boss.state)) return;
		if (choice == boss.choice) selected = boss.state;
		else if (choice >= 0) set(boss.state, false);
	}
	const bool eligible = d2r::Engine<int (*)(d2r::Unit*, int, int) noexcept>(UnitStat)(player, 12, 0) >= 99;
	if (eligible || selected) set(MaxLevelState, eligible && !selected);
	if (selected) set(selected, true);
}

}  // namespace pd2::aura
