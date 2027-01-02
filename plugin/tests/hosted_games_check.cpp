// Two hosted games in one process, the local player in the second (#4167): a kill, a solo Uber clear, a chat command and
// the played time count in the game where they happened, and a game made again starts without the old one's players.
#define NOMINMAX
#include <windows.h>

static unsigned long long g_awake = 5'000'000'000ull;  // 100 ns units, as QueryUnbiasedInterruptTime
static BOOL WINAPI AwakeTicks(PULONGLONG ticks) noexcept {
	*ticks = g_awake;
	return TRUE;
}
#define QueryUnbiasedInterruptTime AwakeTicks
#include "../core-rules/character_time.cpp"
#include "../core-rules/lan_progress.cpp"
#include "../core-rules/chat_commands.cpp"

#include "two_games.h"

#include <vector>

namespace {

using namespace d2r::rva;
using two_games::TestGame;
using two_games::TestUnit;
using pd2::persistence::ProgressMode;
constexpr int DcloneLevel = 170, TownLevel = 1;
constexpr uint32_t Dclone = 806, BossId = 77, LocalId = 1, GuestId = 2;

struct TestClient {
	alignas(8) std::array<uint8_t, ClientNext + 8> bytes {};
	TestUnit* unit = nullptr;
};
struct World {
	TestGame& game;
	uint16_t id;
	bool live = true;
	std::array<TestClient, 2> clients {};
	std::array<TestUnit, 2> players;
	std::array<int32_t, 2> levels {};
	World(TestGame& g, uint16_t i) : game(g), id(i), players {TestUnit {g, 0, 0}, TestUnit {g, 0, 0}} {}
	// The game is made at the same address with the same id, and this is who joined it
	void Start(std::initializer_list<std::pair<uint32_t, uint32_t>> joined) {  // client id, unit id
		game.Recreate();
		live = true;
		Put(GameIdField, id);
		void* next = nullptr;
		size_t n = 0;
		for (const auto& [client, unit] : joined) {
			auto& c = clients[n];
			c = {};
			players[n] = TestUnit {game, 0, unit};
			c.unit = &players[n];
			std::memcpy(c.bytes.data(), &client, sizeof(client));
			std::memcpy(c.bytes.data() + ClientNext, &next, sizeof(next));
			next = c.bytes.data();
			levels[n++] = TownLevel;
		}
		Put(GameClients, next);
	}
	template <class T>
	void Put(size_t at, T value) { std::memcpy(game.bytes.data() + at, &value, sizeof(value)); }
};
World other {two_games::first, 1}, local {two_games::second, 2};
World* const worlds[] {&other, &local};

auto WorldOf(const void* game) -> World& { return game == static_cast<void*>(other.game.bytes.data()) ? other : local; }

int level;  // what a room pointer says
struct Fact {
	ProgressMode mode;
	std::string key;
	auto operator==(const Fact&) const -> bool = default;
};
std::vector<Fact> facts;
struct Credit {
	uint32_t unit;
	std::string key;
	uint8_t mode;
	auto operator==(const Credit&) const -> bool = default;
};
std::vector<Credit> credits;
std::vector<pd2::persistence::LanWrite> writes;
std::vector<std::pair<const void*, std::string>> lines;
std::vector<std::pair<D2RL::Threads::Callback, void*>> jobs;

auto Total(pd2::persistence::LanCounter counter) -> uint32_t {
	uint32_t total = 0;
	for (const auto& write : writes) total += write.counter == counter ? write.amount : 0;
	return total;
}

void Die(World& world) {
	facts.clear();
	credits.clear();
	writes.clear();
	D2RL::Lifecycle::MonsterDeathEvent event {};
	event.structSize = sizeof(event);
	event.gameId = world.id;
	event.monster = {D2RL::Lifecycle::UnitType::Monster, BossId, Dclone, 0};
	event.killer = {D2RL::Lifecycle::UnitType::Player, world.clients[0].unit ? At<uint32_t>(static_cast<Unit*>(*world.clients[0].unit), UnitIdField) : 0, 0, 0};
	event.levelId = DcloneLevel;
	pd2::lan::OnMonsterDeath(nullptr, &event, nullptr);
}

void RunJobs() {
	for (const auto& [call, user] : std::exchange(jobs, {})) call(nullptr, user);
}

// The save of each player of the game is read, as SaveRead does (set_home.cpp)
void ReadSaves(World& world, ProgressMode mode, bool hasLocal) {
	pd2::lan::RememberMode(world.game, mode);
	if (!hasLocal) return;
	pd2::persistence::HomeIdentity identity {};
	identity.key[0] = 'a';
	RememberLocalHome(world.game, world.players[0], &identity);
	pd2::playtime::RememberLocal(world.game, world.players[0], identity, 0, mode);
	const D2RL::Lifecycle::GameplayEvent ready {.kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, .playerId = LocalId};
	OnSession(nullptr, &ready, nullptr);
}

const Fact LocalClear {ProgressMode::Softcore, "clear:dclone"};

}  // namespace

namespace pd2::persistence {
auto ChallengeFactsOn() noexcept -> bool { return true; }
void RecordChallengeFact(ProgressMode mode, const char* key, uint64_t) noexcept { facts.push_back({mode, key}); }
auto QueueLanWrite(const LanWrite& write, bool) noexcept -> bool { writes.push_back(write); return true; }
auto QueueLanWrites(std::span<const LanWrite> all, bool) noexcept -> bool { writes.insert(writes.end(), all.begin(), all.end()); return true; }
auto ResolveHomeIdentity(const char*, const std::array<uint8_t, 32>*, HomeIdentity&, int64_t*, ProgressMode*) noexcept -> bool { return false; }
auto ReadSaveMode(const char*) noexcept -> ProgressMode { return ProgressMode::Unknown; }
auto ReadPortal(CharacterKey) noexcept -> std::optional<PortalChoice> { return {}; }
auto ReadAura(CharacterKey) noexcept -> std::optional<AuraChoice> { return {}; }
auto ReadFootsteps(CharacterKey) noexcept -> std::optional<FootstepsChoice> { return {}; }
auto ReadBack(CharacterKey) noexcept -> std::optional<BackChoice> { return {}; }
auto ReadAccountTotals(ProgressMode, const ProgressSession&) noexcept -> std::optional<AccountTotals> { return {}; }
auto ReadCombatTotals(CharacterKey) noexcept -> std::optional<CombatTotals> { return {}; }
auto ReadTimes(CharacterKey, const ProgressSession&) noexcept -> std::optional<StoredTimes> { return StoredTimes {60, 0, 0}; }
auto QueueHomeWrite(const HomeWrite&) noexcept -> bool { return true; }
auto StartPlayerPersistence(const D2RL::PluginContext*, HomeWriteComplete) noexcept -> bool { return true; }
void StopPlayerPersistence() noexcept {}
void CheckpointPlayerPersistence() noexcept {}
void QueueSessionHint(bool) noexcept {}
}  // namespace pd2::persistence
namespace pd2::lan {
auto GuestPortal(d2r::Game*, d2r::Unit*, uint32_t) noexcept -> int { return -1; }
auto GuestAura(d2r::Game*, d2r::Unit*, uint32_t, bool&, bool&, bool&) noexcept -> int { return -1; }
void SetGuestPortal(const Ticket&, int) noexcept {}
void SetGuestAura(const Ticket&, int, int, int) noexcept {}
auto IsCosmeticDisplay(const char*, uint32_t) noexcept -> bool { return false; }
auto StillBound(d2r::Game*, void*, d2r::Unit*, const Ticket&) noexcept -> bool { return true; }
auto ResolveProgressActor(d2r::Game*, uint32_t, persistence::LanWrite&) noexcept -> bool { return false; }
auto MonsterKillsAvailable() noexcept -> bool { return true; }
auto PlayerDeathsAvailable() noexcept -> bool { return true; }
void GameLeft() noexcept {}
void Stop() noexcept {}
}  // namespace pd2::lan
namespace pd2::cosmetics {
void PollTab() noexcept {}
void RefreshGrants() noexcept {}
}  // namespace pd2::cosmetics
void pd2::chat::Badged(const char*, void (*)(void*) noexcept, void*) noexcept {}
void pd2::chat::Reset(uint32_t) noexcept {}
auto pd2::chronicle::WakeShown(const char*) noexcept -> bool { return false; }
auto QueueChatCommandToHost(const D2RL::PluginContext*, const char*, uint32_t) noexcept -> bool { return false; }
auto SendChatCommandToHost(const D2RL::PluginContext*, const char*, uint32_t) noexcept -> bool { return false; }
auto SendCombatDisplay(const D2RL::PluginContext*, const pd2::combat::Display&) noexcept -> bool { return false; }
auto RemotePlayerIds(uint32_t (&)[16]) noexcept -> int { return 0; }
auto CreditRemotePlayer(uint32_t unit, const char* key, uint8_t mode) noexcept -> bool { credits.push_back({unit, key, mode}); return true; }
// The same two with the guest's game, as #4166 calls them
auto RemotePlayerIds(d2r::Game*, uint32_t (&)[16]) noexcept -> int { return 0; }
auto CreditRemotePlayer(d2r::Game*, uint32_t unit, const char* key, uint8_t mode) noexcept -> bool { return CreditRemotePlayer(unit, key, mode); }
auto NoExpAwardAvailable() noexcept -> bool { return false; }
void SetNoExpCommandAvailable(bool) noexcept {}
auto ToggleNoExp(d2r::Unit*) noexcept -> const char* { return "toggled"; }
auto ValidateHomeCommand(d2r::Game*, d2r::Unit*, int) noexcept -> const char* { return nullptr; }
auto HomePlacementAvailable() noexcept -> bool { return true; }

int main() {
	two_games::Bind(d2r::sig::GameKey, +[](uint16_t id) noexcept -> uint64_t { return id; });
	two_games::Bind(d2r::sig::GameById, +[](uint64_t key) noexcept -> d2r::Game* {
		return (key == 1 || key == 2) && worlds[key - 1]->live ? static_cast<d2r::Game*>(worlds[key - 1]->game) : nullptr;
	});
	two_games::Bind(d2r::sig::GameCounter, &two_games::Counter);
	two_games::Bind(d2r::sig::ClientUnit, +[](void* client, int32_t) noexcept -> d2r::Unit* {
		for (auto* world : worlds) {
			for (auto& c : world->clients) {
				if (c.bytes.data() == client) return *c.unit;
			}
		}
		return nullptr;
	});
	two_games::Bind(d2r::sig::FindUnit, +[](d2r::Game* game, int32_t type, uint32_t id) noexcept -> d2r::Unit* {
		for (auto& c : WorldOf(game).clients) {
			if (type == 0 && c.unit && At<uint32_t>(static_cast<d2r::Unit*>(*c.unit), UnitIdField) == id) return *c.unit;
		}
		return nullptr;
	});
	two_games::Bind(d2r::sig::UnitRoom, +[](d2r::Unit* unit) noexcept -> void* {
		for (auto* world : worlds) {
			for (size_t i = 0; i < world->players.size(); ++i) {
				if (static_cast<d2r::Unit*>(world->players[i]) == unit) return &world->levels[i];
			}
		}
		return nullptr;
	});
	two_games::Bind(d2r::sig::RoomLevelId, +[](void* room) noexcept -> int32_t { return *static_cast<int32_t*>(room); });
	two_games::Bind(d2r::sig::UnitHasState, +[](d2r::Unit*, int) noexcept { return 0; });
	two_games::Bind(d2r::sig::UnitStat, +[](d2r::Unit*, int32_t, int32_t) noexcept -> int32_t { return 0; });
	two_games::Bind(d2r::sig::SendChat, +[](void* client, uint8_t* packet) noexcept { lines.emplace_back(client, reinterpret_cast<const char*>(packet + 0x47)); });
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback call, void* user) noexcept {
		jobs.emplace_back(call, user);
		return D2RL::Threads::Result::Success;
	};
	g_threads = &threads;
	const D2RL::PluginContext context {};
	g_context = &context;
	g_timeAvailable = true;
	pd2::playtime::g_enabled = true;

	int failures = 0;
	const auto check = [&](bool ok, const char* name) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
		failures += ok ? 0 : 1;
	};
	const auto sample = [] { pd2::playtime::Sample(nullptr, nullptr); };
	using pd2::persistence::LanCounter;

	// Another hardcore game comes first. A guest plays it; the local player's game is the second one.
	other.Start({{5, GuestId}});
	ReadSaves(other, ProgressMode::Hardcore, false);
	local.Start({{0, LocalId}});
	ReadSaves(local, ProgressMode::Softcore, true);

	// Each fights Diablo Clone alone in its own game
	other.levels[0] = local.levels[0] = DcloneLevel;
	sample();
	Die(local);
	check(Total(LanCounter::MonsterKills) == 1, "a kill in the second game counts");
	check(std::ranges::count(facts, LocalClear) == 1 && credits.empty(), "a solo clear there is the local player's");
	Die(other);
	check(credits == std::vector {Credit {GuestId, "clear:dclone", static_cast<uint8_t>(ProgressMode::Hardcore)}} && facts.empty(),
	      "a solo clear in the first game is its guest's, in that game's mode");

	// A second player of the same game still makes it no solo clear
	sample();
	local.Start({{0, LocalId}, {6, GuestId}});
	ReadSaves(local, ProgressMode::Softcore, true);
	local.levels = {DcloneLevel, DcloneLevel};
	sample();
	local.levels[1] = TownLevel;
	Die(local);
	check(std::ranges::count(facts, LocalClear) == 0 && credits.empty(), "two players of one game get no solo clear");

	// The guest of the first game leaves its fight unfinished. The game ends and is made again, at the same address and with
	// the same id, for another guest.
	other.live = false;
	other.Start({{7, 3}});
	ReadSaves(other, ProgressMode::Softcore, false);
	other.levels[0] = DcloneLevel;
	sample();
	Die(other);
	check(credits == std::vector {Credit {3, "clear:dclone", static_cast<uint8_t>(ProgressMode::Softcore)}},
	      "a game made again does not know the players of the old one");


	// /played is answered in the local player's game, and only there
	lines.clear();
	check(Queue(&context, InvalidUnit, true, "played", 7) == D2RL::Threads::Result::Success, "the command is queued");
	RunJobs();
	ReadStatRequests(&context);
	RunJobs();
	check(lines.size() == 1 && lines[0].first == local.clients[0].bytes.data() && lines[0].second == "Time Played: 1m 0s",
	      "/played is answered in the second game");

	// Played time is written while the game goes on, not only when it ends
	writes.clear();
	sample();
	g_awake += 20ull * 10'000'000;
	sample();
	check(Total(LanCounter::PlaytimeSeconds) == 20, "the second game's played time is counted");

	// Two guests fight in the first game and one leaves the arena. Meanwhile the local player leaves and starts a new game.
	const D2RL::Lifecycle::GameplayEvent left {.kind = D2RL::Lifecycle::GameplayEventKind::GameLeft};
	other.Start({{7, 3}, {8, 4}});
	ReadSaves(other, ProgressMode::Softcore, false);
	other.levels = {DcloneLevel, DcloneLevel};
	sample();
	other.levels[1] = TownLevel;
	OnSession(nullptr, &left, nullptr);
	local.Start({{0, LocalId}});
	ReadSaves(local, ProgressMode::Softcore, true);
	sample();
	Die(other);
	check(credits.empty(), "the local player's leave does not forget who fought in the other game");

	// The local player's game ends and only the other one goes on
	OnSession(nullptr, &left, nullptr);
	local.live = false;
	Die(other);
	check(credits.empty() && facts.empty(), "without a local player nothing watches the arenas, so nobody gets a solo clear");

	// One game with a local player, as it always was
	other.live = false;
	local.Start({{0, LocalId}});
	ReadSaves(local, ProgressMode::Softcore, true);
	local.levels[0] = DcloneLevel;
	sample();
	Die(local);
	check(Total(LanCounter::MonsterKills) == 1 && std::ranges::count(facts, LocalClear) == 1, "one game: the kill and the clear");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
