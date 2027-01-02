// PD2's stack-aware cube matching: a stack counts as its quantity toward a recipe (cube_stacks.cpp).
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

// Installs the matcher hook and the numinputs patch; `report` gets one entry. Returns 1 when both are in.
auto InstallCubeStacks(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// Before D2R's executor runs `record`: a row that leaves units of a stack is queued to run whole in a game-thread job
// (#2658). False: run nothing now (deferred or refused). In that job: keeps the units for MakeCubeLeftovers, true.
auto KeepCubeLeftovers(d2r::Game* game, d2r::Unit* player, const uint8_t* record) noexcept -> bool;
// In cube_stacks' job, once the whole press ran (both corruption steps): makes the units KeepCubeLeftovers kept back (no-op outside the job).
auto MakeCubeLeftovers() noexcept -> void;
// cube_rules.cpp: the cube search again and, when it still finds `record`, the executor hook's body. False: nothing ran.
auto RunCubeRecipe(d2r::Game* game, d2r::Unit* player, const uint8_t* record) noexcept -> bool;
auto CubeStackCounters(char* out, size_t size) noexcept -> void;

// Shared by deferred stack recipes and Demonic Cube rerolls on the host.
auto CubeJobLookups() noexcept -> bool;
auto CubeLocalPlayerId(d2r::Game* game) noexcept -> uint32_t;  // 0xffffffff in a game without the local player
// The presser and the game it pressed in, by the game's id and d2r::GameNumber (an id alone comes back in a new game)
auto CubePresser(uint32_t gameId, int32_t number, uint32_t playerId, d2r::Game*& game) noexcept -> d2r::Unit*;
