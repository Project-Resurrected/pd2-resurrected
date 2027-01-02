#pragma once

#include "player_store.h"

namespace D2RL { struct PluginContext; }
namespace d2r { struct Game; struct Unit; }

namespace pd2::lan {

auto RegisterMonsterKills(const D2RL::PluginContext* context) noexcept -> bool;
void RecordPlayerDeath(d2r::Game* game, d2r::Unit* player) noexcept;
// Host game thread: a save was read into this game. Its mode is the game's, for a game without the local player.
void RememberMode(d2r::Game* game, persistence::ProgressMode mode) noexcept;
// Host game thread: notes every player in an Uber arena for the solo clear (#3509).
void SeeUberArenas(d2r::Game* game) noexcept;
auto MonsterKillsAvailable() noexcept -> bool;
auto PlayerDeathsAvailable() noexcept -> bool;

// Call on the authoritative game thread with a stable, once-per-game event ID for this counter.
auto RecordProgress(d2r::Game* game, uint32_t playerId, persistence::LanCounter counter,
                    uint32_t eventId, uint32_t amount) noexcept -> bool;

}  // namespace pd2::lan
