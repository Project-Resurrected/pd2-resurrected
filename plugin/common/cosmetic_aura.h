// core-rules: the four mutually exclusive PD2 cosmetic marker states.
#pragma once

#include "pd2_engine.h"

namespace pd2::aura {

// PD2 209, 218 and 239, translated by states.txt name to PD2R. The choices are LanCounter IDs.
constexpr int MaxLevelState = 256;
constexpr int GenesisState = 291;  // PD2R display only, synchronized with nearby and newly joined players
constexpr int AngelicState = 292;  // PD2R display only, as GenesisState
constexpr int WingsState = 293;    // PD2R display only, as GenesisState: on its own beside every backlight
// PD2R's overlay.txt row angelic_wings. States 291-293 carry no overlay, so the host's marker alone draws nothing: each
// client adds the look itself, for a player it has verified (chronicle.cpp DrawLooks, #3603).
constexpr int WingsOverlay = 367;
struct Boss { int choice; int state; const char* name; };
constexpr Boss Bosses[] = {{4, 255, "dclone"}, {6, 264, "rathma"}, {8, 285, "lucion"}};

// The character's own choice only: an unknown one (-1) changes nothing, so no level 99 player gets a backlight they did
// not pick. MaxLevel (0) shows the level 99 aura at level 99; a boss choice its marker; None and Chronicle (D2R's own
// state 218, sent by the client) show neither. No SDK service sets a bare state. As in D2R's 0x56bfe0 the graphics bit
// signals a change, including removal. Never clear a gameplay state or the entire graphics mask.
inline void Apply(d2r::Game* game, d2r::Unit* player, int choice, bool genesis, bool angelic = false, bool wings = false) noexcept {
	using namespace d2r::rva;
	if (choice < 0) return;
	const auto* tables = d2r::Engine<const uint8_t* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(d2r::DataFlag(game));
	if (!tables || d2r::At<uint64_t>(tables, TablesStateCount) <= Bosses[2].state) return;
	const auto has = d2r::Engine<int (*)(d2r::Unit*, int) noexcept>(d2r::sig::UnitHasState);
	const auto set = [&](int state, bool on) {
		if ((has(player, state) != 0) == on) return;
		d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(d2r::sig::SetStateBit)(player, state, on);
		d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(d2r::sig::SetStateGfxFlag)(player, state, 1);
	};
	if (d2r::At<uint64_t>(tables, TablesStateCount) > GenesisState) set(GenesisState, genesis);
	if (d2r::At<uint64_t>(tables, TablesStateCount) > AngelicState) set(AngelicState, angelic);
	if (d2r::At<uint64_t>(tables, TablesStateCount) > WingsState) set(WingsState, wings);
	for (auto boss : Bosses) set(boss.state, choice == boss.choice);
	set(MaxLevelState, choice == 0 && d2r::Engine<int (*)(d2r::Unit*, int, int) noexcept>(d2r::sig::UnitStat)(player, 12, 0) >= 99);
}

}  // namespace pd2::aura
