// The Cube's stack counting in core-rules (cube_stacks.cpp): a stack of runes is its quantity, a quiver or a throwing
// weapon is one item (#3732). Runs the real matcher hook and leftover test on fake items.
#include "../core-rules/cube_stacks.cpp"

#include <array>
#include <vector>

auto RemotePlayerNamed(uint32_t) noexcept -> bool { return false; }
auto RemotePlayerHandle(const D2RL::PluginContext*, Game*, uint32_t, D2RL::PlayerHandle*) noexcept -> bool { return false; }
auto InstallBuyStacks(const D2RL::PluginContext*, char*, size_t) noexcept -> bool { return false; }
auto InstallStashStacks(const D2RL::PluginContext*, char*, size_t) noexcept -> bool { return false; }
auto ItemMaxStack(Unit*) noexcept -> int32_t { return 500; }
auto RunCubeRecipe(Game*, Unit*, const uint8_t*) noexcept -> bool { return false; }

namespace {
using namespace d2r::rva;
constexpr int Quiver = 5, Javelin = 44, Rune = 0x4b, Craft = 200;  // itemtypes rows; Craft is any plain item
constexpr int32_t Magic = 4;

struct Fake {
	std::array<uint8_t, 0x200> unit {};
	int type, quality, quantity, input;  // `input`: the recipe line that takes it
	auto Get() -> Unit* { return reinterpret_cast<Unit*>(unit.data()); }
};
std::vector<Fake> cube;
std::array<uint8_t, 0x200> player {};
std::array<uint8_t, CubeRecordSize> recipe {};
int fail = 0;

auto FakeOf(Unit* unit) -> Fake* {
	for (Fake& f : cube) {
		if (f.Get() == unit) return &f;
	}
	return nullptr;
}
auto First(void*) noexcept -> Unit* { return cube.empty() ? nullptr : cube.front().Get(); }
auto Next(Unit* unit) noexcept -> Unit* {
	Fake* f = FakeOf(unit);
	return f == &cube.back() ? nullptr : (f + 1)->Get();
}
auto Page(Unit*) noexcept -> uint8_t { return CubePageCube; }
auto StatOf(Unit* unit, int32_t stat, int32_t) noexcept -> int32_t { return stat == StatQuantity ? FakeOf(unit)->quantity : 0; }
// D2R's type test follows the parents: a quiver is a missile (56)
auto IsType(Unit* unit, int32_t type) noexcept -> int32_t { return FakeOf(unit)->type == type || (FakeOf(unit)->type == Quiver && type == 56); }
auto QualityOf(Unit* unit) noexcept -> int32_t { return FakeOf(unit)->quality; }
auto PlayerInventory(Unit*, const char*, int32_t) noexcept -> void* { return player.data(); }
auto Zero(Unit*) noexcept -> uint32_t { return 0; }
// D2R's matcher with the quantity out of reach: every item the line takes and no earlier line has
auto Match(Game*, void*, const uint8_t*, int32_t input, MatchOut*, int32_t* used) noexcept -> uint64_t {
	for (size_t k = 0; k < cube.size(); ++k) {
		if (cube[k].input == input && used[k] == 0) used[k] = 1;
	}
	return 1;  // as for a line that names nothing
}
template <class Fn> void Set(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}
void Recipe(std::initializer_list<uint8_t> quantities, uint8_t numinputs, uint8_t output) {
	recipe = {};
	recipe[CubeNumInputs] = numinputs;
	recipe[CubeOutType] = output;
	int i = 0;
	for (const uint8_t quantity : quantities) {
		recipe[CubeInputs + i * CubeInputSize] = 1;  // the line names an item
		recipe[CubeInputs + i++ * CubeInputSize + CubeInputQty] = quantity;
	}
}
auto Matches() -> bool {
	int32_t used[Slots] = {};
	MatchOut out {};
	for (int input = 0; input < Inputs; ++input) {
		if (InputMatch(reinterpret_cast<Game*>(player.data()), player.data(), recipe.data(), input, &out, used) == 0) return false;
	}
	return true;
}
// -1: the transmute is refused; else the units that come back
auto Leftovers() -> int {
	g_ready = g_inJob = true;
	g_pendingCount = 0;
	if (!KeepCubeLeftovers(reinterpret_cast<Game*>(player.data()), reinterpret_cast<Unit*>(player.data()), recipe.data())) return -1;
	int units = 0;
	for (int i = 0; i < g_pendingCount; ++i) units += static_cast<int>(g_pending[i].quantity);
	return units;
}
void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	fail += ok ? 0 : 1;
}
}  // namespace

int main() {
	Set(d2r::sig::InventoryFirstItem, &First);
	Set(d2r::sig::InventoryNextItem, &Next);
	Set(d2r::sig::ItemPage, &Page);
	Set(d2r::sig::UnitStat, &StatOf);
	Set(d2r::sig::ItemIsType, &IsType);
	Set(d2r::sig::ItemQuality, &QualityOf);
	Set(d2r::sig::UnitInventory, &PlayerInventory);
	Set(d2r::sig::ItemCode, &Zero);
	Set(d2r::sig::ItemLevel, &Zero);
	g_matchOriginal = &Match;
	constexpr uint8_t UseType = 0xff;

	Recipe({1, 1}, 2, UseType);
	cube = {{.type = Quiver, .quality = Magic, .quantity = 200, .input = 0}, {.type = Craft, .quality = QualityNormal, .quantity = 0, .input = 1}};
	Check(Matches() && Leftovers() == 0, "a magic quiver of 200 is crafted, with nothing left over");
	cube[0].type = Javelin;
	cube[0].quantity = 50;
	Check(Matches() && Leftovers() == 0, "so are magic javelins");
	cube[0] = {.type = Quiver, .quality = QualityNormal, .quantity = 200, .input = 0};
	Check(Matches() && Leftovers() == 0, "a normal quiver does not come back beside the new one");

	Recipe({2}, 2, 1);
	cube = {{.type = Quiver, .quality = QualityNormal, .quantity = 200, .input = 0}};
	Check(!Matches(), "one quiver is not two");
	cube.push_back(cube[0]);
	Check(Matches() && Leftovers() == 0, "two quivers are");

	Recipe({3}, 3, 1);
	cube = {{.type = Rune, .quality = QualityNormal, .quantity = 5, .input = 0}};
	Check(Matches() && Leftovers() == 2, "a stack of 5 runes gives 3 and keeps 2");
	cube[0].quantity = 2;
	Check(!Matches(), "a stack of 2 runes is not 3");
	Recipe({1}, 1, UseType);
	cube[0].quality = Magic;
	cube[0].quantity = 5;
	Check(Leftovers() == -1, "a real stack that is not normal quality is still refused");

	std::printf("%s\n", fail ? "FAILED" : "ALL PASS");
	return fail ? 1 : 0;
}
