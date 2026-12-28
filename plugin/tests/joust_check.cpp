// Runs Joust (#3835) with the engine calls replaced by host probes: the critical strike it lends the hit goes away again.
#include "../core-rules/skill/vengeance.cpp"

#include <array>
#include <cstdlib>

namespace {
using namespace d2r::rva;
std::array<uint8_t, 0x400> gameBytes {}, unitBytes {}, skillRow {};
Unit* unit = reinterpret_cast<Unit*>(unitBytes.data());
int32_t base = 0, lists = 0;  // the stat's own value and the part from the unit's stat lists
int32_t inHit = 0, jousts = 0;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Target(Game*, Unit*) noexcept -> Unit* { return unit; }
auto Total(Unit*, int32_t stat, int32_t) noexcept -> int32_t { return stat == CriticalStrike ? base + lists : 0; }
auto Base(Unit*, int32_t stat, int32_t) noexcept -> int32_t { return stat == CriticalStrike ? base : 0; }
void SetBase(Unit*, int32_t stat, int32_t value, int32_t) noexcept {
	Check(stat == CriticalStrike, "only critical strike is set");
	base = value;
}
void Hit(Game*, Unit*, int32_t skill, int32_t) noexcept {
	Check(skill == Joust, "the hit is Joust's");
	inHit = base + lists;
	++jousts;
}
auto Tables(uint32_t) noexcept -> const uint8_t* { return nullptr; }  // no joust_buff here
auto Skill(uint32_t, int32_t) noexcept -> uint8_t* { return skillRow.data(); }
auto Calc(uint32_t, Unit*, int32_t calc, int32_t, int32_t) noexcept -> int32_t { return calc; }

auto Run() noexcept -> int64_t { return SrvDoJoust(reinterpret_cast<Game*>(gameBytes.data()), unit, Joust, 5); }
}  // namespace

namespace pd2r::skills {
auto TeleportCore(Game*, Unit*, int32_t, int32_t) noexcept -> bool { return true; }
}

int main() {
	Bind(d2r::sig::SkillTargetUnit, Target);
	Bind(d2r::sig::UnitStat, Total);
	Bind(d2r::sig::UnitBaseStat, Base);
	Bind(d2r::sig::SetUnitStat, SetBase);
	Bind(d2r::sig::SkillMeleeHit, Hit);
	Bind(d2r::sig::DataTables, Tables);
	d2r::api.getSkillRecord = Skill;
	d2r::api.evalSkillCalc = Calc;
	Put(skillRow.data(), SkCalc2, int32_t {18});

	Check(Run() == 1 && inHit == 18 && base == 0, "a Paladin's Joust has 18% critical strike, for the hit only");
	lists = 40;  // an Amazon's Critical Strike, with Joust from Zerae's Resolve
	for (int i = 0; i < 3; ++i) {
		Check(Run() == 1 && inHit == 98 && base == 0, "the Amazon's hit counts her 40% twice, as in PD2, and her own value is as it was");
	}
	base = 7;
	lists = 40;
	Check(Run() == 1 && inHit == 105 && base == 7, "a value of the unit's own comes back too");
	Check(jousts == 5, "every Joust hit once");
}
