// core-rules: the four mutually exclusive PD2 cosmetic marker states.
#pragma once

#include "pd2_engine.h"

#include <atomic>

namespace pd2::aura {

// PD2 209, 218 and 239, translated by states.txt name to PD2R. The choices are LanCounter IDs.
constexpr int MaxLevelState = 256;
constexpr int GenesisState = 291;  // PD2R display only, synchronized with nearby and newly joined players
constexpr int WingsState = 292;  // PD2R display only (#3534 prototype), independent of the four markers
inline std::atomic<bool> WingsPrototype {false};  // dev: `core-rules wings on|off`, the local player only
struct Boss { int choice; int state; const char* name; };
constexpr Boss Bosses[] = {{4, 255, "dclone"}, {6, 264, "rathma"}, {8, 285, "lucion"}};

// Sets or clears one display state; the graphics bit signals the change, removal included.
inline void SetDisplay(d2r::Unit* player, int state, bool on) noexcept {
	if ((d2r::Engine<int (*)(d2r::Unit*, int) noexcept>(d2r::sig::UnitHasState)(player, state) != 0) == on) return;
	d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(d2r::sig::SetStateBit)(player, state, on);
	d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(d2r::sig::SetStateGfxFlag)(player, state, 1);
}

// Back-mounted Wings: its own state, so a backlight choice never sets or clears it.
inline void Wings(d2r::Game* game, d2r::Unit* player, bool on) noexcept {
	using namespace d2r::rva;
	const auto* tables = d2r::Engine<const uint8_t* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(d2r::DataFlag(game));
	if (tables && d2r::At<uint64_t>(tables, TablesStateCount) > WingsState) SetDisplay(player, WingsState, on);
}

// The character's own choice only: an unknown one (-1) changes nothing, so no level 99 player gets a backlight they did
// not pick. MaxLevel (0) shows the level 99 aura at level 99; a boss choice its marker; None and Chronicle (D2R's own
// state 218, sent by the client) show neither. No SDK service sets a bare state. As in D2R's 0x56bfe0 the graphics bit
// signals a change, including removal. Never clear a gameplay state or the entire graphics mask.
inline void Apply(d2r::Game* game, d2r::Unit* player, int choice, bool genesis) noexcept {
	using namespace d2r::rva;
	if (choice < 0) return;
	const auto* tables = d2r::Engine<const uint8_t* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(d2r::DataFlag(game));
	if (!tables || d2r::At<uint64_t>(tables, TablesStateCount) <= Bosses[2].state) return;
	const auto set = [&](int state, bool on) { SetDisplay(player, state, on); };
	if (d2r::At<uint64_t>(tables, TablesStateCount) > GenesisState) set(GenesisState, genesis);
	for (auto boss : Bosses) set(boss.state, choice == boss.choice);
	set(MaxLevelState, choice == 0 && d2r::Engine<int (*)(d2r::Unit*, int, int) noexcept>(d2r::sig::UnitStat)(player, 12, 0) >= 99);
}

}  // namespace pd2::aura
