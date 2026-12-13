// The Invaders map event (invaders.cpp, #224, MS10): the portal's think and the invaders' drops.
#pragma once

#include "quantity_drops.h"

#include <D2RLPlugin/api.h>

#include <cstddef>

// Registers the portal's think (monai row 120, class 1199) and the invaders' death drops; `report` gets one entry.
// Returns 1 when it is on.
auto InstallInvaders(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// Live counters for the status command.
auto InvadersCounters(char* out, size_t size) noexcept -> void;

// As in DropMendelnLoot, the monster itself supplies a valid TC source when no player owns the kill.
inline auto InvaderDropSource(d2r::Game* game, d2r::Unit* monster, const D2RL::Lifecycle::MonsterDeathEvent& event) noexcept
	-> d2r::Unit* {
	using D2RL::Lifecycle::UnitType;
	const auto type = event.killer.type;
	if ((type != UnitType::Player && type != UnitType::Monster && type != UnitType::Missile) ||
	    event.killer.id == D2RL::Lifecycle::InvalidUnitId) {
		return monster;
	}
	auto* player = KillerPlayer(game, event);
	return player != nullptr ? player : monster;
}
