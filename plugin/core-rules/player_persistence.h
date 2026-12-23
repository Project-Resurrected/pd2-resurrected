#pragma once

#include "player_store.h"
#include "alpha/challenge_facts.h"

#include <filesystem>
#include <string_view>


#include <cstdint>
#include <string>

namespace D2RL { struct PluginContext; }

namespace pd2::persistence {

struct HomeIdentity {
	char account[37];
	char key[80];
	auto View() const noexcept -> CharacterKey { return {account[0] ? account : "local", key}; }
};

struct HomeWrite {
	HomeIdentity identity;
	uint64_t generation;
	uint64_t gameKey;
	uint16_t gameId;
	uint32_t unitId;
	int act;
	uint32_t clientId;
	std::array<uint8_t, 16> ticket;
	int aura = -1;
	int portal = -1;
	int footsteps = -1;
	int back = -1;
};

struct LanWrite {
	HomeIdentity identity;
	ProgressSession session;
	LanCounter counter;
	uint64_t eventId;
	uint32_t amount;
	bool guest;
	std::optional<int64_t> createdUnixSeconds {};
	ProgressMode mode = ProgressMode::Unknown;
};

using HomeWriteComplete = void (*)(const HomeWrite&, bool committed) noexcept;

auto StartPlayerPersistence(const D2RL::PluginContext* context, HomeWriteComplete complete) noexcept -> bool;
void CheckpointPlayerPersistence() noexcept;
// Alpha League only (#3472): no-op unless PD2R_ALPHA_RUN opted this PD2RLeague process in.
void QueueSessionHint(bool inGame) noexcept;
// Season Challenges (#3507), same opt-in: one fact earned by the local character; written before the next "left".
auto ChallengeFactsOn() noexcept -> bool;
void RecordChallengeFact(ProgressMode mode, const char* key, uint64_t value) noexcept;
// Season Challenges panel (#3495), same opt-in: the Alpha save folder (empty when off), and both modes' facts of `season`
// merged (the files as found at start plus every fact earned since). Returns a version that grows with each fact; 0 when
// off. `merged` is left alone when the version is still `known`.
auto ChallengeFolder() noexcept -> std::filesystem::path;
auto ChallengeTotals(std::string_view season, alpha::Facts& merged, uint64_t known = 0) noexcept -> uint64_t;
// Same opt-in (#3510): the confirmed-track file's text; nothing off Alpha, empty when missing.
auto ReadConfirmedTrack() noexcept -> std::optional<std::string>;
void StopPlayerPersistence() noexcept;
auto ResolveHomeIdentity(const char* name, const std::array<uint8_t, 32>* digest, HomeIdentity& identity, int64_t* fileCreatedUnixSeconds = nullptr,
                         ProgressMode* mode = nullptr) noexcept -> bool;
auto ReadSaveMode(const char* name) noexcept -> ProgressMode;  // from the header of this character's save file
auto ReadHome(const HomeIdentity& identity) noexcept -> int;
auto QueueLanWrite(const LanWrite& write, bool finalTime = false) noexcept -> bool;
auto QueueLanWrites(std::span<const LanWrite> writes, bool finalTime = false) noexcept -> bool;
auto ReadPortal(CharacterKey key) noexcept -> std::optional<PortalChoice>;
auto ReadAura(CharacterKey key) noexcept -> std::optional<AuraChoice>;
auto ReadFootsteps(CharacterKey key) noexcept -> std::optional<FootstepsChoice>;
auto ReadBack(CharacterKey key) noexcept -> std::optional<BackChoice>;
auto ReadCombatTotals(CharacterKey key) noexcept -> std::optional<CombatTotals>;
auto ReadAccountTotals(ProgressMode mode, const ProgressSession& session = {}) noexcept -> std::optional<AccountTotals>;
auto ReadLanTotal(CharacterKey key, LanCounter counter) noexcept -> std::optional<int64_t>;
auto ReadTimes(CharacterKey key, const ProgressSession& session) noexcept -> std::optional<StoredTimes>;
auto QueueHomeWrite(const HomeWrite& write) noexcept -> bool;

}  // namespace pd2::persistence
