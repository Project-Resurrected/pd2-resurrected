#pragma once

#include "player_persistence.h"
#include "lan_identity.h"
#include "set_home.h"
#include "cosmetics/choices.h"

#include <cstddef>
#include <utility>

namespace d2r { struct Game; struct Unit; }
namespace D2RL { struct ThreadService; }

namespace pd2::playtime {

struct CharacterTimes {
	int64_t playedSeconds;
	std::optional<int64_t> createdUnixSeconds;
};

auto ReadCharacterTimes(persistence::CharacterKey key) noexcept -> std::optional<CharacterTimes>;
void FormatPlayed(int64_t seconds, char* text, size_t capacity) noexcept;
void FormatAge(std::optional<int64_t> created, char* text, size_t capacity) noexcept;
using RunReads = void (*)(const D2RL::PluginContext*) noexcept;
auto Start(const D2RL::PluginContext* context, const D2RL::ThreadService* threads, RunReads read) noexcept -> bool;
void Stop() noexcept;
void GameLeft() noexcept;
// Whether the local player is in this game
auto IsLocalGame(d2r::Game* game) noexcept -> bool;
void LocalReady(uint32_t unitId) noexcept;
auto CosmeticIdentity() noexcept -> persistence::HomeIdentity;
// The bound character and its read choices; nothing while unbound or while a saved change is read back.
auto LoadedCosmetics() noexcept -> std::optional<std::pair<persistence::HomeIdentity, CosmeticChoices>>;
void RefreshCosmetics() noexcept;
auto IsReplicaSession() noexcept -> bool;
auto RequestReplicaBinding(const D2RL::PluginContext* context) noexcept -> bool;
void ReceiveReplicaBinding(const lan::TimeBinding& binding) noexcept;
struct ReplicaCharacter {
	persistence::HomeIdentity identity;
	char name[sethome::NameBytes];
	persistence::ProgressMode mode;
};
auto ReadReplicaCharacter() noexcept -> ReplicaCharacter;
auto ReadAccountStats(persistence::ProgressMode mode, persistence::CharacterKey key) noexcept
    -> std::optional<persistence::AccountTotals>;
auto ReadReplicaTimes() noexcept -> std::optional<CharacterTimes>;
void RememberLocal(d2r::Game* game, d2r::Unit* unit, const persistence::HomeIdentity& identity,
                   int64_t fileCreatedUnixSeconds, persistence::ProgressMode mode) noexcept;
auto ResolveLocalProgress(d2r::Game* game, uint32_t unitId, persistence::LanWrite& write) noexcept -> bool;
// The host or single-player character's mode and unit in `game` (any game when null); Unknown when none is bound.
auto LocalMode(d2r::Game* game, uint32_t* unitId) noexcept -> persistence::ProgressMode;

}  // namespace pd2::playtime
