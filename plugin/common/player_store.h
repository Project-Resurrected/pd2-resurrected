#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace pd2::persistence {

struct CharacterKey {
	std::string_view account;
	std::string_view character;
};

// Values are durable database and relay IDs.
enum class LanCounter : uint8_t {
	MonsterKills = 1, Deaths = 2, DiabloClone = 3, DiabloCloneTier2 = 4,
	Rathma = 5, RathmaTier2 = 6, Lucion = 7, LucionTier2 = 8, UberTristram = 9, UberAncients = 10,
	MapBosses = 11, DungeonBosses = 12, Andariel = 13, Duriel = 14, Mephisto = 15, Diablo = 16, Baal = 17,
	PlayerKills = 18, PlaytimeSeconds = 100,
};
using CombatTotals = std::array<int64_t, static_cast<size_t>(LanCounter::PlayerKills) + 1>;
enum class ProgressMode : uint8_t { Unknown, Softcore, Hardcore };

inline auto ModeFromSave(std::span<const uint8_t> save) noexcept -> ProgressMode {
	// D2R 3.4 retail and Loader extended v5/v6 use this status byte.
	if (save.size() <= 0x14 || save[0] != 0x55 || save[1] != 0xaa || save[2] != 0x55 || save[3] != 0xaa)
		return ProgressMode::Unknown;
	constexpr std::array<uint8_t, 4> Retail {0x69, 0, 0, 0};
	constexpr std::array<uint8_t, 4> Extended5 {5, 0, 0x52, 0x44};
	constexpr std::array<uint8_t, 4> Extended6 {6, 0, 0x52, 0x44};
	const std::array version {save[4], save[5], save[6], save[7]};
	if (version != Retail && version != Extended5 && version != Extended6) return ProgressMode::Unknown;
	return (save[0x14] & 4) ? ProgressMode::Hardcore : ProgressMode::Softcore;
}

// Season Challenges rewards (#3510): the choices the Alpha account's confirmed milestones grant, set by the Cosmetics
// tab from its table and the confirmed-track file, 0 on Standard. Bit n grants aura choice n (4, 6, 8); InvaderGrant
// the Alpha capstone. A stored choice that loses its grant reads as the default and its row stays.
constexpr uint32_t AuraGrants = (1u << 4) | (1u << 6) | (1u << 8), InvaderGrant = 1u << 17;
inline std::atomic<uint32_t> ChallengeGrants {0};

// The cosmetic stores keep each character's choice only. A Chronicle option is a preference: D2R's own server check
// (Chronicle completion) decides whether it shows, so the store cannot grant one.
struct AuraChoice {
	static constexpr int MaxLevel = 0, None = 1, Chronicle = 2;
	int selected = None;  // MaxLevel: the level 99 aura at level 99; 4/6/8: the durable solo Tier 2 counter
	int unlocked = 0;
	bool stored = false;  // false: never chosen; the first Chronicle sync records one (cosmetics/chronicle.h)
	auto Allows(int choice) const noexcept -> bool {
		return choice == MaxLevel || choice == None || choice == Chronicle ||
		       ((choice == 4 || choice == 6 || choice == 8) && (unlocked & (1 << choice)));
	}
};

struct PortalChoice {
	// Retired (#3537) was the Angelic Portal: a stored 2 reads as Follow and its row stays. Never reuse the value.
	// Wake is the account look archangels_wake (account_appearance.h): a stored Wake the account no longer owns reads
	// as Blue and its row stays, so the Chronicle sync never rewrites it and it shows again once owned.
	static constexpr int Follow = 0, Chronicle = 1, Retired = 2, Blue = 3, Invader = 4, Wake = 5;
	int selected = Follow;  // Follow: never chosen, or /portal default; the Chronicle sync resolves it to Chronicle or Blue
	bool invader = false;
	bool wake = false;
	bool dormantWake = false;  // stored Wake while the picker shows Blue
	bool stored = false;  // A non-Follow row survives Chronicle sync even if this build cannot display it.
	auto Preference() const noexcept -> int { return dormantWake ? Wake : selected; }
	auto Allows(int choice) const noexcept -> bool {
		return choice == Follow || choice == Chronicle || choice == Blue || (choice == Invader && invader) ||
		       (choice == Wake && wake);
	}
};

// Genesis and Angelic are the account looks genesis_footsteps and angelic_footprints (account_appearance.h), each owned
// on its own. A stored preference never grants access.
struct FootstepsChoice {
	static constexpr int None = 1, Chronicle = 2, Genesis = 3, Angelic = 4;
	int selected = None;
	bool stored = false;  // false: never chosen; the first Chronicle sync records one
	bool genesis = false;
	bool angelic = false;
	auto Allows(int choice) const noexcept -> bool {
		return choice == None || choice == Chronicle || (choice == Genesis && genesis) || (choice == Angelic && angelic);
	}
};

// Back is its own category (#3539), independent of the backlight. Wings is the account look angelic_wings.
struct BackChoice {
	static constexpr int None = 1, Wings = 2;
	int selected = None;
	bool wings = false;
	auto Allows(int choice) const noexcept -> bool { return choice == None || (choice == Wings && wings); }
};

struct AccountTotals {
	CombatTotals combat;
	int64_t playedSeconds;
	int64_t sessionSeconds;
};

enum class LanWriteResult { Committed, Retry, Failed };
using ProgressSession = std::array<uint8_t, 16>;

struct StoredTimes {
	int64_t playedSeconds;
	int64_t createdUnixSeconds;
	int64_t sessionSeconds;
};

struct LanEvent {
	CharacterKey character;
	ProgressSession session;
	LanCounter counter;
	uint64_t eventId;
	uint32_t amount;
	bool guest;
	std::optional<int64_t> createdUnixSeconds {};
	ProgressMode mode = ProgressMode::Unknown;
};

// The caller supplies authoritative identity. A missing preference reads as 0,
// while an unavailable store reads as nullopt. Writes report committed state.
enum class ManagedIdentity { Unmanaged, Unverified, Verified };
using HomeAuthorization = bool (*)(const void*) noexcept;
class PlayerStore {
public:
	virtual ~PlayerStore() = default;
	virtual auto ResolveIdentity(std::string_view locator, std::string_view key, const std::array<uint8_t, 32>* digest,
	                             char (&account)[37], char (&character)[80],
	                             ProgressMode* mode = nullptr) noexcept -> ManagedIdentity = 0;
	// Account reports combine the local file keys and this database's managed profile.
	virtual auto ReadCombatTotals(CharacterKey key) noexcept -> std::optional<CombatTotals> = 0;
	virtual auto ReadAccountTotals(ProgressMode mode, const ProgressSession& session = {}) noexcept
		-> std::optional<AccountTotals> = 0;
	virtual auto ReadLanTotal(CharacterKey key, LanCounter counter) noexcept -> std::optional<int64_t> = 0;
	virtual auto WriteLanEvents(std::span<const LanEvent> events) noexcept -> LanWriteResult = 0;
	// Zero is the PD2 fallback for a missing creation date.
	virtual auto ReadTimes(CharacterKey key, const ProgressSession& session = {}) noexcept -> std::optional<StoredTimes> = 0;
	virtual auto ReadAura(CharacterKey key) noexcept -> std::optional<AuraChoice> = 0;
	virtual auto WriteAura(CharacterKey key, int choice) noexcept -> bool = 0;
	virtual auto ReadPortal(CharacterKey key) noexcept -> std::optional<PortalChoice> = 0;
	virtual auto WritePortal(CharacterKey key, int choice) noexcept -> bool = 0;
	virtual auto ReadFootsteps(CharacterKey key) noexcept -> std::optional<FootstepsChoice> = 0;
	virtual auto WriteFootsteps(CharacterKey key, int choice) noexcept -> bool = 0;
	virtual auto ReadBack(CharacterKey key) noexcept -> std::optional<BackChoice> = 0;
	virtual auto WriteBack(CharacterKey key, int choice) noexcept -> bool = 0;
	virtual auto ReadHome(CharacterKey key) noexcept -> std::optional<int> = 0;
	virtual auto WriteHome(CharacterKey key, int act, HomeAuthorization authorize = nullptr,
	                       const void* request = nullptr) noexcept -> bool = 0;
};

// Retain one accepted batch and its original event IDs while the writer is running.
template<class Stopping, class Wait>
auto CommitProgressBatch(PlayerStore& writer, std::span<const LanEvent> work, Stopping stopping, Wait wait) noexcept -> LanWriteResult {
	auto result = writer.WriteLanEvents(work);
	unsigned retries = 0;
	while (result == LanWriteResult::Retry) {
		if (retries >= 3 && stopping()) break;
		wait();
		result = writer.WriteLanEvents(work);
		if (retries < 3) ++retries;
	}
	return result;
}

// Create or migrate on the calling thread. The returned writer belongs to one thread at a time.
auto OpenPlayerStore(const std::filesystem::path& path) -> std::unique_ptr<PlayerStore>;
auto ReadPlayerStore(const std::filesystem::path& path) -> std::unique_ptr<PlayerStore>;
auto BackupPlayerStore(const std::filesystem::path& path) -> bool;

}  // namespace pd2::persistence
