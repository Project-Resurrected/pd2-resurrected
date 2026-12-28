// Runs the curse hook with a stand-in for D2R's ApplyCurse that reuses a freed list's memory, as D2R's pool does (#3834).
#include "../core-rules/item/curses.cpp"

#include <array>
#include <cstdlib>
#include <map>

namespace itemrules {
auto DataTables(uint32_t) noexcept -> const uint8_t* { return nullptr; }  // only Dark Pact asks
}
namespace pd2r::skills {
// immune_resist_cut.cpp (#3919): the target here is not immune, so its value is the curse's own
auto TargetStatValue(d2r::Game*, d2r::Unit*, int32_t, int32_t value) noexcept -> int32_t { return value; }
}

namespace {
using namespace d2r::rva;
struct CurseList {
	int32_t skill, level;
	std::map<int32_t, int32_t> stats;
};
std::array<uint8_t, 0x400> gameBytes {}, casterBytes {}, targetBytes {};
std::array<uint8_t, 0x1000> ownerBytes {};
Unit* caster = reinterpret_cast<Unit*>(casterBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
alignas(16) std::array<uint8_t, 0x100> listBytes {};  // the one curse list: every new one gets this address
CurseList curse {};
bool cursed = false;
constexpr int32_t StateAmplify = 9, StatDamageResist = 36, StatSecond = 27;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto StateList(Unit*, int32_t) noexcept -> uint8_t* { return cursed ? listBytes.data() : nullptr; }
auto Skill(void*) noexcept -> int32_t { return curse.skill; }
auto Level(void*) noexcept -> int32_t { return curse.level; }
auto StatValue(Unit* unit, int32_t stat, int32_t) noexcept -> int32_t {
	return unit == target && stat == StatCurseResistance ? 50 : 0;
}
auto Always(uint32_t, int32_t) noexcept -> uint32_t { return 1; }
auto Value(Game*, Unit*, int32_t, int32_t value) noexcept -> int32_t { return value; }
void SetStat(uint32_t, void*, int32_t stat, int32_t value, int32_t) noexcept { curse.stats[stat] = value; }
auto NoState(Unit*, int32_t) noexcept -> uint32_t { return 0; }
void SetUnit(Unit*, uint32_t, int32_t, uint32_t) noexcept {}
auto ListValue(uint32_t, void*, int32_t, int32_t) noexcept -> int32_t { return 0; }

// D2R's ApplyCurse (0x55a7e0) and NewStateList (0x433d20): the same skill and level extends the list and leaves
// aurastat1 alone, a lower level is refused, anything else frees the list and makes a new one
auto Stock(Unit*, d2r::CurseParams* p) noexcept -> int64_t {
	const bool same = cursed && curse.skill == p->skill;
	if (same && p->level < curse.level) {
		return 0;
	}
	if (!same || p->level != curse.level) {
		curse = {p->skill, p->level, {{p->stats[0], p->values[0]}}};
		cursed = true;
	}
	curse.stats[p->stats[1]] = p->values[1];
	return 1;
}

auto Cast(int32_t skill, int32_t level, int32_t value) noexcept -> int64_t {
	d2r::CurseParams p {};
	p.game = reinterpret_cast<Game*>(gameBytes.data());
	p.caster = caster;
	p.skill = skill;
	p.level = level;
	p.frames = 100;
	for (int i = 0; i < 6; ++i) {
		p.stats[i] = -1;
	}
	p.stats[0] = StatDamageResist;
	p.values[0] = value;
	p.stats[1] = StatSecond;
	p.values[1] = value;
	p.state = StateAmplify;
	return CurseApply(target, &p);
}
auto Has(int32_t first, int32_t second) noexcept -> bool {
	return curse.stats[StatDamageResist] == first && curse.stats[StatSecond] == second;
}
}  // namespace

int main() {
	Bind(d2r::sig::UnitStateList, StateList);
	Bind(d2r::sig::ListSkill, Skill);
	Bind(d2r::sig::ListLevel, Level);
	Bind(d2r::sig::UnitStat, StatValue);
	Bind(d2r::sig::StateIsCurse, Always);
	Bind(d2r::sig::CurseStatValue, Value);
	Bind(d2r::sig::SetListStat, SetStat);
	Bind(d2r::sig::ListStatValue, ListValue);
	Bind(d2r::sig::UnitHasState, NoState);
	Bind(d2r::sig::SetUnitStat, SetUnit);
	g_applyCurseOriginal = Stock;
	Put(targetBytes.data(), UnitListOwner, ownerBytes.data());
	Put(ownerBytes.data(), ListOwnerMark, int32_t {-1});

	Check(Cast(66, 1, -100) == 1 && Has(-50, -50), "a first curse is halved by 50 Curse Resistance");
	Check(Cast(66, 1, -100) == 1 && Has(-50, -50), "a refresh keeps the halved values");
	Check(Cast(66, 5, -120) == 1 && Has(-60, -60), "a higher level in the freed list's memory is halved too");
	Check(Cast(494, 3, -80) == 1 && Has(-40, -40), "so is another skill with the same state");
	Check(Cast(494, 2, -70) == 0 && Has(-40, -40), "a lower level is refused");
}
