// Runs srvdo 55's added damage (#3611) with the engine calls replaced by host probes.
#include "../core-rules/skill/corpse_blast.cpp"

#include <array>
#include <cstdlib>

namespace {
using namespace d2r::rva;
std::array<uint8_t, 0x400> gameBytes {}, unitBytes {}, block {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* unit = reinterpret_cast<Unit*>(unitBytes.data());
uint32_t seed[2] = {1, 0};
int areas = 0, elementals = 0, nested = 0;
int32_t physMin = 512, physMax = 1024;
char file[] = "file";

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
auto Field(int offset) noexcept -> int32_t& { return *reinterpret_cast<int32_t*>(block.data() + offset); }
void Elemental(Unit* caster, void* damage, int32_t skill, int32_t level) noexcept {
	Check(caster == unit && damage == block.data() && skill == 74 && level == 12, "the cast's skill and level roll the fire part");
	++elementals;
	Field(DmgFire) += 300;
}
auto Min(uint32_t, Unit*, int32_t skill, int32_t level, int32_t weapon) noexcept -> int32_t {
	Check(skill == 74 && level == 12 && weapon == 0, "the physical part is the skill's own");
	return physMin;
}
auto Max(uint32_t, Unit*, int32_t, int32_t, int32_t) noexcept -> int32_t { return physMax; }
auto Seed(Unit*) noexcept -> uint32_t* { return seed; }

void CallArea() noexcept {
	BlastArgs args {block.data(), 5, 6, 49};
	BlastArea(game, unit, 5, 6, 7, 0x8783, nullptr, &args, 0, file, 1845);
}
void Area(Game* g, Unit* u, int32_t x, int32_t y, int32_t radius, uint32_t filter, void*, BlastArgs* args, int32_t flag,
          const char* f, int32_t line) noexcept {
	Check(g == game && u == unit && x == 5 && y == 6 && radius == 7 && filter == 0x8783 && args->fullRange == 49 && flag == 0 &&
	          f == file && line == 1845,
	      "the area call's arguments pass through");
	++areas;
	if (nested > 0) {
		--nested;
		CallArea();  // a kill's own blast (Sigil Death Explosion) inside this cast's hits
	}
}
// 0x55da50: the corpse-life part, then the area hit (none when the corpse is refused)
bool corpse = true;
auto Stock(Game*, Unit*, int32_t, int32_t) noexcept -> int64_t {
	block = {};
	Field(DmgPhys) = 1000;
	Field(DmgFire) = 2000;
	if (corpse) {
		CallArea();
	}
	return corpse ? 1 : 0;
}
}  // namespace

auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

int main() {
	Bind(d2r::sig::ElementalDamage, Elemental);
	Bind(d2r::sig::SkillPhysMin, Min);
	Bind(d2r::sig::SkillPhysMax, Max);
	d2r::api.unitSeed = Seed;
	g_stock = Stock;
	g_area = Area;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 1 && areas == 1 && elementals == 1 && Field(DmgFire) == 2300,
	      "the fire roll adds to the corpse's fire");
	Check(Field(DmgPhys) >= 1512 && Field(DmgPhys) < 2024, "min + rand(max - min) adds to the corpse's physical");
	physMax = physMin;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 1 && Field(DmgPhys) == 1512, "an empty range adds min");
	nested = 1;
	elementals = 0;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 1 && elementals == 1 && Field(DmgPhys) == 1512,
	      "a blast inside the hits takes none of this cast's damage");
	corpse = false;
	areas = elementals = 0;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 0 && areas == 0 && elementals == 0, "a refused corpse deals nothing");
	CallArea();
	Check(areas == 1 && elementals == 0, "a later blast of another skill (srvdo 153) stays D2R's");
}
