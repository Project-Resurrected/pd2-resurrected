// Runs the on-hit casts of a Whirlwind hit while a cast frees one of the unit's event nodes (#3836).
#include "../core-rules/skill/spin_splash.cpp"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
using namespace d2r::rva;
std::array<uint8_t, 0x1500> tables {};
std::array<uint8_t, 0x400> gameBytes {}, unitBytes {}, targetBytes {};
std::array<uint8_t, 0x40> first {}, second {}, reused {};
Unit* unit = reinterpret_cast<Unit*>(unitBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
uint32_t seed[2] = {1, 0};
std::vector<int32_t> casts;  // the levels Splash got, in order

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
void Node(std::array<uint8_t, 0x40>& node, int32_t level, uint8_t* next) {
	Put(node.data(), EventNodeEvent, uint16_t {5});
	Put(node.data(), EventNodeStat, StatSplashOnHit);
	Put(node.data(), EventNodeLayer, static_cast<uint16_t>(ProcSplashDamage << 6 | level));
	Put(node.data(), EventNodeNext, next);
}
auto Tables(uint32_t) noexcept -> const uint8_t* { return tables.data(); }
auto Spin(Unit*, int32_t state) noexcept -> int32_t { return state == Uninterruptable ? 1 : 0; }
auto Chance(Unit*, int32_t, int32_t) noexcept -> int32_t { return 100; }
auto Seed(Unit*) noexcept -> uint32_t* { return seed; }

auto Hit() noexcept -> std::vector<int32_t> {
	casts.clear();
	SpinSplashes(reinterpret_cast<Game*>(gameBytes.data()), 5, unit, target, nullptr);
	return casts;
}
}  // namespace

namespace pd2r::skills {
bool g_free = false;
// The first splash ends the item that owns the first node: the node leaves the list and its memory goes to another list
auto Splash(Game*, Unit*, Unit* struck, int32_t skillId, int32_t level) noexcept -> int64_t {
	Check(struck == target && skillId == ProcSplashDamage, "the splash is on the struck unit");
	casts.push_back(level);
	if (std::exchange(g_free, false)) {
		Put(unitBytes.data(), UnitEventNodes, second.data());
		Node(first, 9, reused.data());
	}
	return 1;
}
}

int main() {
	Bind(d2r::sig::DataTables, Tables);
	Bind(d2r::sig::UnitHasState, Spin);
	Bind(d2r::sig::UnitStat, Chance);
	Bind(d2r::sig::UnitSeed, Seed);
	Put(tables.data(), TablesSkillLayerShift, uint32_t {6});
	Put(tables.data(), TablesSkillLayerMask, uint32_t {63});
	Node(first, 1, second.data());
	Node(second, 2, nullptr);
	Node(reused, 9, nullptr);  // another unit's node
	Put(unitBytes.data(), UnitEventNodes, first.data());

	Check(Hit() == std::vector<int32_t> {1, 2}, "each splash item rolls once");
	pd2r::skills::g_free = true;
	Check(Hit() == std::vector<int32_t> {1, 2}, "a cast that frees its node neither skips the next one nor runs another list's");
	Check(Hit() == std::vector<int32_t> {2}, "the freed node is gone on the next hit");
}
