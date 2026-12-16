// The Invaders map event (invaders.cpp, #224, MS10): the portal's think and the invaders' drops.
#pragma once

#include "kill_owner.h"

#include <D2RLPlugin/api.h>

#include <cstddef>

// Registers the portal's think (monai row 120, class 1199) and the invaders' death drops; `report` gets one entry.
// Returns 1 when it is on.
auto InstallInvaders(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// Live counters for the status command.
auto InvadersCounters(char* out, size_t size) noexcept -> void;
// Removes a dead InvaderPortal or LucionSpawner from the game once it reaches the dead mode, so HD stops drawing its
// portal (both draw the invaderportal unit); no-op without the SDK thread service.
auto QueueRemoveDeadPortal(d2r::Game* game, d2r::Unit* unit) noexcept -> void;

// As in DropMendelnLoot, the monster itself supplies a valid TC source when no player owns the kill.
inline auto InvaderDropSource(d2r::Game* game, d2r::Unit* monster, const D2RL::Lifecycle::MonsterDeathEvent& event) noexcept
	-> d2r::Unit* {
	auto* player = pd2::lan::PlayerOwner(game, event.killer);
	return player != nullptr ? player : monster;
}
