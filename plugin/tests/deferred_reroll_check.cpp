// A Demonic Cube reroll waits for its job per game and player (#4168): runs the press and the job in two games whose players
// have the same unit id and the same item ids, and looks at whose cube the job reads. Nothing here makes an item.
#include "../core-rules/cube_rules.cpp"
#include "two_games.h"

#include <utility>
#include <vector>

namespace {
using namespace d2r::rva;
using Players = std::vector<D2RL::PlayerHandle>;
constexpr uint32_t Nobody = 0xffffffffu, Unique = 501, DemonicCube = 502;
two_games::TestUnit inOne(two_games::first, 0, 7), inTwo(two_games::second, 0, 7);
two_games::TestUnit unique(nullptr, 4, Unique), material(nullptr, 4, DemonicCube);
std::vector<void*> jobs;
Players listed;                              // the players whose cube a job read
D2RL::PlayerHandle guestOfOne = 71, guestOfTwo = 72;  // 0: nothing proves the player (hosted_guests_check has the proof)
bool localInOne = false;                     // the first game's unit 7 is the local player, handle 70

auto List(const D2RL::PluginContext* context, D2RL::PlayerHandle player, const D2RL::Inventory::ItemFilter*,
          D2RL::Inventory::ItemCallback visit, void* user) noexcept -> D2RL::Inventory::Result {
	listed.push_back(player);
	items::ItemInfo info {.code = 0x206e6972, .quality = items::Quality::Unique};
	info.handle = 1, info.runtimeId = Unique, info.quantity = 1;
	visit(context, &info, user);
	info = {.code = CodeDemonicCube};
	info.handle = 2, info.runtimeId = DemonicCube, info.quantity = 1;
	visit(context, &info, user);
	return D2RL::Inventory::Result::Success;
}
void RunJobs() noexcept {
	for (void* job : std::exchange(jobs, {})) {
		RerollNow(nullptr, job);
	}
}
}  // namespace

// The other files' parts
auto CubeJobLookups() noexcept -> bool { return true; }
auto CubeLocalPlayerId(d2r::Game* game) noexcept -> uint32_t { return localInOne && game == two_games::first ? 7 : Nobody; }
auto CubePresser(uint32_t gameId, int32_t number, uint32_t playerId, d2r::Game*& game) noexcept -> d2r::Unit* {
	game = gameId == 1 ? two_games::first : two_games::second;
	return number != d2r::GameNumber(game) || playerId != 7 ? nullptr : gameId == 1 ? inOne : inTwo;
}
auto KeepCubeLeftovers(d2r::Game*, d2r::Unit*, const uint8_t*) noexcept -> bool { return false; }
auto MakeCubeLeftovers() noexcept -> void {}
auto MarkSocketedCompact(d2r::Unit*) noexcept -> bool { return false; }
auto RemotePlayerNamed(uint32_t) noexcept -> bool { return true; }
auto RemotePlayerHandle(const D2RL::PluginContext*, d2r::Game* game, uint32_t unitId, D2RL::PlayerHandle* player) noexcept -> bool {
	*player = unitId != 7 ? 0 : game == two_games::first ? guestOfOne : guestOfTwo;
	return *player != 0;
}

int main() {
	using namespace two_games;
	Bind(d2r::sig::GameCounter, Counter);
	Bind(d2r::sig::UnitInventory, +[](Unit* unit, const char*, int32_t) noexcept -> void* { return unit; });
	Bind(d2r::sig::InventoryFirstItem, +[](void*) noexcept -> Unit* { return unique; });
	Bind(d2r::sig::InventoryNextItem, +[](Unit* item) noexcept -> Unit* { return item == unique ? material : static_cast<Unit*>(nullptr); });
	Bind(d2r::sig::ItemPage, +[](Unit*) noexcept -> uint8_t { return CubePageCube; });
	Bind(d2r::sig::ItemCode, +[](Unit* item) noexcept -> uint32_t { return item == material ? CodeDemonicCube : 0x206e6972; });
	Bind(d2r::sig::UnitStat, +[](Unit*, int32_t, int32_t) noexcept -> int32_t { return 1; });
	static const uint8_t row[CubeRecordSize] {};
	Bind(d2r::sig::CubeRecipeSearch, +[](SearchResult* result, Game*, Unit*, MatchOut*) noexcept { *result = {5, 1}; });
	Bind(d2r::sig::CubeRecipe, +[](uint32_t, int32_t) noexcept -> const uint8_t* { return row; });
	const D2RL::ThreadService threads {.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback, void* user) noexcept {
		jobs.push_back(user);
		return D2RL::Threads::Result::Success;
	}};
	const D2RL::InventoryService inventory {.forEachInventoryItem = List};
	// The job ends here, before it takes anything
	const D2RL::ItemService itemService {.editNativeItem = [](const D2RL::PluginContext*, D2RL::ItemHandle, items::NativeItemEditCallback, void*) noexcept {
		return items::Result::Unavailable;
	}};
	g_threads = &threads;
	g_inventory = &inventory;
	g_items = &itemService;
	g_rerollReady = true;
	const uint16_t ids[] {1, 2};
	std::memcpy(first.bytes.data() + GameIdField, &ids[0], sizeof(ids[0]));
	std::memcpy(second.bytes.data() + GameIdField, &ids[1], sizeof(ids[1]));
	const auto pressBoth = [&] {
		listed.clear();
		Reroll(first, inOne, row);
		Reroll(second, inTwo, row);
		Check(jobs.size() == 2, "a press in each game, in one update");
		RunJobs();
	};

	pressBoth();
	Check(listed == Players({71, 72}), "each job reads its own player's cube: equal unit and item ids, two handles");
	guestOfTwo = 0;
	pressBoth();
	Check(listed == Players({71}), "without a proven handle the job reads and takes nothing");
	guestOfTwo = 72;

	localInOne = true;
	g_local = 70;
	pressBoth();
	Check(listed == Players({70, 72}), "the other game's guest is not taken for the local player");
}
