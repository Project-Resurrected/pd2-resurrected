// Curses and auras cut an immune monster's resists by half (#3919), with the engine calls replaced by host probes.
#include "../core-rules/item/curses.cpp"
#include "../core-rules/skill/immune_resist_cut.cpp"

#include <array>
#include <cstdlib>

namespace {
constexpr int32_t FireResist = 39, Velocity = 67;
std::array<uint8_t, 0x400> gameBytes {}, monsterBytes {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* monster = reinterpret_cast<Unit*>(monsterBytes.data());
int32_t baseResist = 0, curseResistance = 0, listValue = 0;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
// D2R's 0x55bfb0: a resist cut on a monster whose base resist is 100 or more is a fifth
auto D2RValue(Game*, Unit* target, int32_t stat, int32_t value) noexcept -> int32_t {
	Check(target == monster, "D2R's test gets the target");
	return stat == FireResist && value <= 0 && baseResist >= 100 ? value / 5 : value;
}
auto GetStat(Unit*, int32_t stat, int32_t) noexcept -> int32_t { return stat == StatCurseResistance ? curseResistance : 0; }
void SetStat(uint32_t, void*, int32_t stat, int32_t value, int32_t) noexcept {
	Check(stat == FireResist, "the curse's own stat is set");
	listValue = value;
}
auto Cut(int32_t base, int32_t stat, int32_t value) noexcept -> int32_t {
	baseResist = base;
	return pd2r::skills::TargetStatValue(game, monster, stat, value);
}
// What a Lower Resist of -40 leaves on a monster with 50 Curse Resistance
auto Resisted40(int32_t base) noexcept -> int32_t {
	baseResist = base;
	curseResistance = 50;
	d2r::CurseParams params {};
	params.game = game;
	std::fill(std::begin(params.stats), std::end(params.stats), -1);
	params.stats[0] = FireResist;
	params.values[0] = -40;
	itemrules::ResistCurse(0, monster, &params, nullptr, true);
	return listValue;
}
}  // namespace

// The parts of core-rules these values do not reach
namespace itemrules {
auto DataTables(uint32_t) noexcept -> const uint8_t* { return nullptr; }
}
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

int main() {
	Bind(d2r::sig::CurseStatValue, D2RValue);
	Bind(d2r::sig::UnitStat, GetStat);
	Bind(d2r::sig::SetListStat, SetStat);
	*reinterpret_cast<int32_t*>(monsterBytes.data() + d2r::rva::UnitType) = 1;

	Check(Cut(110, FireResist, -50) == -25, "Conviction's -50 is -25 on an immune monster");
	Check(Cut(100, FireResist, -39) == -19 && Cut(100, FireResist, -4) == -2, "the half rounds toward zero");
	Check(Cut(99, FireResist, -50) == -50, "a monster that is not immune takes the full cut");
	Check(Cut(110, FireResist, 30) == 30 && Cut(110, Velocity, -50) == -50, "a bonus and other stats are not halved");
	Check(Resisted40(110) == -10, "Curse Resistance takes its share of the halved value");
	Check(Resisted40(50) == -20, "and of the full value on other monsters");
}
