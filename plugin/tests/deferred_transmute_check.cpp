// A transmute that leaves part of a stack waits for its job per game and player (#2141): runs the press and the job in two
// games with the same unit ids. The gate's own rules are in cube_leftover_check.cpp.
#include "../core-rules/cube_stacks.cpp"
#include "two_games.h"

#include <utility>
#include <vector>

// The other files' parts, not reached here or answered plainly
auto InstallStashStacks(const D2RL::PluginContext*, char*, size_t) noexcept -> bool { return false; }
auto InstallBuyStacks(const D2RL::PluginContext*, char*, size_t) noexcept -> bool { return false; }
auto ItemMaxStack(d2r::Unit*) noexcept -> int32_t { return 50; }
auto RemotePlayerNamed(uint32_t) noexcept -> bool { return true; }
auto RemotePlayerHandle(const D2RL::PluginContext*, uint32_t unitId, D2RL::PlayerHandle* player) noexcept -> bool {
	*player = static_cast<D2RL::PlayerHandle>(unitId);
	return true;
}

namespace {
using namespace d2r::rva;
constexpr uint32_t ItemId = 501;
two_games::TestUnit item(nullptr, 4, ItemId);
std::vector<Game*> ran;  // the games whose job ran the row
std::vector<void*> jobs;

struct Seat {
	two_games::TestGame& game;
	uint16_t id;
	two_games::TestUnit player;
};
Seat one {two_games::first, 1, {two_games::first, 0, 7}}, two {two_games::second, 2, {two_games::second, 0, 7}};

auto Queue(const D2RL::PluginContext*, D2RL::Threads::Callback, void* user) noexcept -> D2RL::Threads::Result {
	jobs.push_back(user);
	return D2RL::Threads::Result::Success;
}
auto ListCube(const D2RL::PluginContext* context, D2RL::PlayerHandle, const D2RL::Inventory::ItemFilter*,
              D2RL::Inventory::ItemCallback visit, void* user) noexcept -> D2RL::Inventory::Result {
	items::ItemInfo info {};
	info.runtimeId = ItemId;
	visit(context, &info, user);
	return D2RL::Inventory::Result::Success;
}
auto Match(Game*, void*, const uint8_t*, int32_t, MatchOut*, int32_t* used) noexcept -> uint64_t {
	used[0] = 1;
	return 1;
}
auto Find(Game* game, int32_t, uint32_t) noexcept -> Unit* { return game == one.game ? one.player : two.player; }
auto ById(uint64_t key) noexcept -> Game* { return key == one.id ? one.game : two.game; }

// The one update after the presses
void RunJobs() noexcept {
	const auto due = std::exchange(jobs, {});
	for (void* job : due) {
		RunDeferred(nullptr, job);
	}
}
void Make(Seat& seat) noexcept {
	seat.game.Recreate();
	std::memcpy(seat.game.bytes.data() + GameIdField, &seat.id, sizeof(seat.id));
}
}  // namespace

auto RunCubeRecipe(Game* game, Unit*, const uint8_t*) noexcept -> bool {
	ran.push_back(game);
	return true;
}

int main() {
	using namespace two_games;
	Bind(d2r::sig::GameCounter, Counter);
	Bind(d2r::sig::GameKey, +[](uint16_t id) noexcept -> uint64_t { return id; });
	Bind(d2r::sig::GameById, ById);
	Bind(d2r::sig::FindUnit, Find);
	Bind(d2r::sig::UnitInventory, +[](Unit* unit, const char*, int32_t) noexcept -> void* { return unit; });
	Bind(d2r::sig::InventoryFirstItem, +[](void*) noexcept -> Unit* { return item; });
	Bind(d2r::sig::InventoryNextItem, +[](Unit*) noexcept -> Unit* { return nullptr; });
	Bind(d2r::sig::ItemPage, +[](Unit*) noexcept -> uint8_t { return CubePageCube; });
	Bind(d2r::sig::ItemIsType, +[](Unit*, int32_t) noexcept -> int32_t { return 0; });
	Bind(d2r::sig::UnitStat, +[](Unit*, int32_t, int32_t) noexcept -> int32_t { return 50; });
	Bind(d2r::sig::ItemQuality, +[](Unit*) noexcept -> int32_t { return QualityNormal; });
	Bind(d2r::sig::ItemCode, +[](Unit*) noexcept -> uint32_t { return 0x20313072; });  // r01
	Bind(d2r::sig::ItemLevel, +[](Unit*) noexcept -> uint32_t { return 1; });
	Bind(d2r::sig::LocalPlayerSlot, +[]() noexcept -> uint32_t { return 0; });
	Bind(d2r::sig::ClientPlayer, +[](uint32_t) noexcept -> Unit* { return nullptr; });  // no local player
	const D2RL::ThreadService threads {.runOnGameThread = Queue};
	const D2RL::InventoryService inventory {.forEachInventoryItem = ListCube};
	g_threads = &threads;
	g_inventory = &inventory;
	g_matchOriginal = Match;
	g_ready = true;
	uint8_t row[CubeRecordSize] {};
	row[CubeInputs] = 1;
	row[CubeInputs + CubeInputQty] = 3;  // three of the stack of 50
	Make(one);
	Make(two);
	// True when the press was queued
	const auto press = [&](Seat& seat) {
		const size_t before = jobs.size();
		Check(!KeepCubeLeftovers(seat.game, seat.player, row), "the press itself takes nothing");
		return jobs.size() == before + 1;
	};

	Check(press(one) && press(two), "a press in each game, in one update");
	Check(!press(one), "a second one of the same player is refused");
	RunJobs();
	Check(ran.size() == 2 && ran[0] == one.game && ran[1] == two.game, "both transmutes run, each in its own game");
	Check(press(one), "the player can press again at once");

	ran.clear();
	Check(press(two), "a press waits in the other game");
	Make(one);
	Check(press(one), "a game made again takes a press at once");
	RunJobs();
	Check(ran.size() == 2 && ran[0] == two.game && ran[1] == one.game, "the ended game's job runs nothing in the new one");

	ran.clear();
	Check(press(one) && press(two), "two presses whose jobs the loader drops");
	jobs.clear();
	Make(one);
	Check(press(one), "a game made again is not held up");
	RunJobs();
	Check(ran.size() == 1 && ran[0] == one.game, "and its transmute runs");

	Check(g_gate.Begin(d2r::GameNumber(one.game), 7, cl::Now() - g_gate.WaitMs - 1, {}) != 0, "a job was dropped a second ago");
	Check(press(one), "its player can press again");
}
