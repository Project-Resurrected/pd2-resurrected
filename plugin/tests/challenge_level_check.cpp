// The Season Challenges `level` fact at a level up (lan_progress.cpp): the host's or single-player character's by the
// game's mode, a TCP/IP guest's on its own device by the mode of its own save (#3885).
#include "../core-rules/lan_progress.cpp"

#include <cstdio>
#include <cstring>

namespace {
using pd2::persistence::ProgressMode;

bool g_on = true, g_replica = false;
ProgressMode g_local = ProgressMode::Unknown, g_save = ProgressMode::Unknown;  // the hosted game's; the guest's save's
ProgressMode g_mode = ProgressMode::Unknown;                                   // the recorded fact
uint64_t g_level = 0;
int failures = 0;

void LevelUp(const char* label, int32_t level, ProgressMode mode, uint64_t want) {
	g_mode = ProgressMode::Unknown;
	g_level = 0;
	D2RL::Lifecycle::GameplayEvent event {};
	event.currentValue = level;
	pd2::lan::OnLevelChanged(nullptr, &event, nullptr);
	if (g_mode == mode && g_level == want) return;
	std::printf("FAIL %s: mode %d, level %llu\n", label, static_cast<int>(g_mode), static_cast<unsigned long long>(g_level));
	++failures;
}
}  // namespace

namespace pd2::playtime {
auto LocalMode(d2r::Game*, uint32_t*) noexcept -> persistence::ProgressMode { return g_local; }
auto IsLocalGame(d2r::Game*) noexcept -> bool { return true; }
auto IsReplicaSession() noexcept -> bool { return g_replica; }
auto ReadReplicaCharacter() noexcept -> ReplicaCharacter {
	ReplicaCharacter guest {};  // the host has not verified it: only the name is known
	std::memcpy(guest.name, "Guest", 6);
	return guest;
}
auto ResolveLocalProgress(d2r::Game*, uint32_t, persistence::LanWrite&) noexcept -> bool { return false; }
}  // namespace pd2::playtime

namespace pd2::persistence {
auto ChallengeFactsOn() noexcept -> bool { return g_on; }
void RecordChallengeFact(ProgressMode mode, const char* key, uint64_t value) noexcept {
	if (mode == ProgressMode::Unknown || std::strcmp(key, "level") != 0) return;  // as the real one drops an unknown mode
	g_mode = mode;
	g_level = value;
}
auto ReadSaveMode(const char* name) noexcept -> ProgressMode {
	return std::strcmp(name, "Guest") == 0 ? g_save : ProgressMode::Unknown;
}
auto QueueLanWrite(const LanWrite&, bool) noexcept -> bool { return true; }
auto QueueLanWrites(std::span<const LanWrite>, bool) noexcept -> bool { return true; }
}  // namespace pd2::persistence

namespace pd2::lan {
auto ResolveProgressActor(d2r::Game*, uint32_t, persistence::LanWrite&) noexcept -> bool { return false; }
}  // namespace pd2::lan

auto RemotePlayerIds(d2r::Game*, uint32_t (&)[16]) noexcept -> int { return 0; }
auto CreditRemotePlayer(d2r::Game*, uint32_t, const char*, uint8_t) noexcept -> bool { return false; }

int main() {
	g_local = ProgressMode::Hardcore;
	LevelUp("the host's level counts in the game's mode", 80, ProgressMode::Hardcore, 80);
	g_local = ProgressMode::Unknown;
	g_replica = true;
	g_save = ProgressMode::Softcore;
	LevelUp("a softcore guest's level counts on its own device", 81, ProgressMode::Softcore, 81);
	g_save = ProgressMode::Hardcore;
	LevelUp("a hardcore guest's level counts as hardcore", 82, ProgressMode::Hardcore, 82);
	g_save = ProgressMode::Unknown;
	LevelUp("a guest whose save cannot be read records nothing", 83, ProgressMode::Unknown, 0);
	g_save = ProgressMode::Softcore;
	g_on = false;
	LevelUp("nothing is recorded without the opt-in", 84, ProgressMode::Unknown, 0);
	if (!failures) std::puts("challenge_level_check: ok");
	return failures != 0;
}
