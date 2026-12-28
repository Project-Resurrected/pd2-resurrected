// /played counts only the time the PC is awake (#3826). character_time.cpp's own session code runs on a stand-in for
// Windows' clock without sleep and hibernation; the queued writes are what a player's total gains. No game, no database.
#define NOMINMAX
#include <windows.h>

static unsigned long long g_awake = 5'000'000'000ull;  // 100 ns units, as QueryUnbiasedInterruptTime
static BOOL WINAPI AwakeTicks(PULONGLONG ticks) noexcept {
	*ticks = g_awake;
	return TRUE;
}
#define QueryUnbiasedInterruptTime AwakeTicks
#include "../core-rules/character_time.cpp"

#include <vector>

namespace {
std::vector<uint32_t> written;  // the seconds of each queued write
}

// The other parts character_time.cpp calls. Only the queued write matters here.
namespace pd2::persistence {
auto QueueLanWrite(const LanWrite& write, bool) noexcept -> bool {
	written.push_back(write.amount);
	return true;
}
auto ResolveHomeIdentity(const char*, const std::array<uint8_t, 32>*, HomeIdentity&, int64_t*, ProgressMode*) noexcept -> bool { return false; }
auto ReadSaveMode(const char*) noexcept -> ProgressMode { return ProgressMode::Unknown; }
auto ReadPortal(CharacterKey) noexcept -> std::optional<PortalChoice> { return {}; }
auto ReadAura(CharacterKey) noexcept -> std::optional<AuraChoice> { return {}; }
auto ReadFootsteps(CharacterKey) noexcept -> std::optional<FootstepsChoice> { return {}; }
auto ReadBack(CharacterKey) noexcept -> std::optional<BackChoice> { return {}; }
auto ReadAccountTotals(ProgressMode, const ProgressSession&) noexcept -> std::optional<AccountTotals> { return {}; }
auto ReadTimes(CharacterKey, const ProgressSession&) noexcept -> std::optional<StoredTimes> { return {}; }
}
namespace pd2::lan {
auto GuestPortal(d2r::Game*, d2r::Unit*, uint32_t) noexcept -> int { return -1; }
auto GuestAura(d2r::Game*, d2r::Unit*, uint32_t, bool&, bool&, bool&) noexcept -> int { return -1; }
auto ResolveProgressActor(d2r::Game*, uint32_t, persistence::LanWrite&) noexcept -> bool { return false; }
void SeeUberArenas(d2r::Game*) noexcept {}
}
namespace pd2::cosmetics {
void PollTab() noexcept {}
void RefreshGrants() noexcept {}
}
void pd2::chat::Badged(const char*, void (*)(void*) noexcept, void*) noexcept {}
auto pd2::chronicle::WakeShown(const char*) noexcept -> bool { return false; }
void NotifyGuestTimeBinding(void*, bool) noexcept {}
auto QueueChatCommandToHost(const D2RL::PluginContext*, const char*, uint32_t) noexcept -> bool { return false; }

int main() {
	using namespace pd2::playtime;
	alignas(8) uint8_t unit[0x40] {};
	int game = 0, failures = 0;
	const auto check = [&](bool ok, const char* name) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
		failures += ok ? 0 : 1;
	};
	constexpr uint32_t UnitId = 7;
	std::memcpy(unit + d2r::rva::UnitIdField, &UnitId, sizeof(UnitId));
	pd2::persistence::HomeIdentity identity {};
	identity.key[0] = 'a';
	// One session of `seconds` awake: what its writes add up to
	const auto session = [&](unsigned long long seconds) {
		written.clear();
		RememberLocal(reinterpret_cast<d2r::Game*>(&game), reinterpret_cast<d2r::Unit*>(unit), identity, 0, pd2::persistence::ProgressMode::Softcore);
		LocalReady(UnitId);
		g_awake += seconds * 10'000'000;
		GameLeft();
		uint32_t total = 0;
		for (const auto amount : written) total += amount;
		return total;
	};
	check(session(90) == 90, "a session counts its seconds awake");
	// The PC sleeps in the session: every other clock runs on, this one stands still
	check(session(0) == 0, "a session that only slept adds nothing");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
