// PD2's uber tier scaling, state `uberscaling` (uber_scaling.cpp).
#pragma once

#include "maps/native_area.h"
#include "pd2_engine.h"
#include "placements.h"

// The levels whose spawns PD2 scales: every PD2 level (0x10371c30: its 137-210 without 202-206), so Rathma's second and third
// too, which are no uber level for the entry rules (#3750). The monster set in uber_scaling.cpp keeps ordinary maps out.
inline auto ScalesUberMonsters(int32_t level) noexcept -> bool {
	return placements::IsUberLevel(level) || native_area::IsMaterialDropLevel(level);
}

// PD2's 0x10371a70: a monster of the uber fights that spawns in a PD2 level is scaled once, by the open fight's tier
// and entry count. map_open.cpp's spawn hook calls it for every monster spawning in a level ScalesUberMonsters names.
auto ScaleUberMonster(d2r::Game* game, d2r::Unit* monster) noexcept -> void;
