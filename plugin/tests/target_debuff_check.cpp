// Runs missile srvhit 50's debuff (#3611) with the engine calls replaced by host probes.
#include "../core-rules/missile/target_debuff.cpp"

#include <array>
#include <cstdlib>
#include <map>

namespace {
using namespace d2r::rva;
std::array<uint8_t, 0x400> gameBytes {}, missileBytes {}, ownerBytes {}, targetBytes {}, missileRow {}, skillRow {};
Unit* owner = reinterpret_cast<Unit*>(ownerBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
int32_t stockResult = 2, resist = 0, length = 10, curses = 0, oldLevel = -1;
int lists = 0;
bool refuse = false, isCurse = false;
d2r::StateListRequest request {};
std::map<int32_t, int32_t> stats;
int listCell = 0;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Stock(Game*, Unit*, Unit*) noexcept -> int32_t { return stockResult; }
auto Row(uint32_t, int32_t) noexcept -> const uint8_t* { return missileRow.data(); }
auto Skill(uint32_t, int32_t id) noexcept -> uint8_t* { return id == 230 ? skillRow.data() : nullptr; }
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
auto Level(Unit*) noexcept -> int32_t { return 20; }
auto Calc(uint32_t, Unit* unit, int32_t calc, int32_t skill, int32_t level) noexcept -> int32_t {
	Check(unit == owner && skill == 230 && level == 20, "calcs run on the owner at the missile's level");
	return calc == 1 ? length : calc;
}
auto UnitStatOf(Unit* unit, int32_t, int32_t) noexcept -> int32_t { return unit == target ? resist : 0; }
auto IsCurse(uint32_t, int32_t) noexcept -> uint32_t { return isCurse ? 1 : 0; }
auto OldList(Unit*, int32_t) noexcept -> void* { return oldLevel >= 0 ? &listCell : nullptr; }
auto OldSkill(void*) noexcept -> int32_t { return 230; }
auto OldLevel(void*) noexcept -> int32_t { return oldLevel; }
auto NewList(d2r::StateListRequest* r) noexcept -> void* {
	request = *r;
	++lists;
	return refuse ? nullptr : &listCell;
}
void SetStat(uint32_t, void*, int32_t stat, int32_t value, int32_t) noexcept { stats[stat] = value; }
void Gfx(Unit*, int32_t, int32_t) noexcept {}

auto Hit() noexcept -> int32_t {
	lists = 0;
	curses = 0;
	stats.clear();
	return SrvHitDebuff(reinterpret_cast<Game*>(gameBytes.data()), reinterpret_cast<Unit*>(missileBytes.data()), target);
}
}  // namespace

auto SkillCurse(d2r::Game*, d2r::Unit* caster, d2r::Unit* cursed, int32_t skillId, int32_t level) noexcept -> void {
	Check(caster == owner && cursed == target && skillId == 230 && level == 20, "a curse gets the owner, target, skill and level");
	++curses;
}

int main() {
	Bind(d2r::sig::MissileRecord, Row);
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::MissileLevel, Level);
	Bind(d2r::sig::StateIsCurse, IsCurse);
	Bind(d2r::sig::UnitStat, UnitStatOf);
	Bind(d2r::sig::UnitStateList, OldList);
	Bind(d2r::sig::ListSkill, OldSkill);
	Bind(d2r::sig::ListLevel, OldLevel);
	Bind(d2r::sig::NewStateList, NewList);
	Bind(d2r::sig::SetListStat, SetStat);
	Bind(d2r::sig::SetStateGfxFlag, Gfx);
	Bind(d2r::sig::SkillStateExpired, Gfx);
	d2r::api.getSkillRecord = Skill;
	d2r::api.evalSkillCalc = Calc;
	g_stock = Stock;
	Put(targetBytes.data(), UnitType, int32_t {UnitMonster});
	Put(missileRow.data(), MsSkill, int16_t {230});
	Put(skillRow.data(), SkAuraTargetState, int16_t {268});
	Put(skillRow.data(), SkAuraLenCalc, int32_t {1});
	for (int i = 0; i < 6; ++i) {
		Put(skillRow.data(), SkAuraStat1 + 2 * i, int16_t {-1});
	}
	Put(skillRow.data(), SkAuraStat1, int16_t {43});  // coldresist
	Put(skillRow.data(), SkAuraStatCalc1, int32_t {-25});
	Put(skillRow.data(), SkAuraStat1 + 4, int16_t {7});  // a gap (aurastat2) does not stop aurastat3
	Put(skillRow.data(), SkAuraStatCalc1 + 8, int32_t {-9});

	Check(Hit() == 2 && lists == 1 && stats == std::map<int32_t, int32_t> {{43, -25}, {7, -9}}, "a hit puts the aura stats");
	Check(request.owner == owner && request.unit == target && request.state == 268 && request.frames == 10 && request.level == 20,
	      "the list is the owner's, for auralencalc frames");
	resist = 100;
	Check(Hit() == 2 && stats[43] == -12 && stats[7] == -9, "an immune monster's resist is lowered by half");
	Put(targetBytes.data(), UnitType, int32_t {0});
	Check(Hit() == 2 && stats[43] == -25, "a player's is not halved");
	Put(targetBytes.data(), UnitType, int32_t {UnitMonster});
	oldLevel = 20;
	Check(Hit() == 2 && lists == 1 && stats.empty(), "a refresh keeps the first hit's values");
	oldLevel = -1;
	refuse = true;
	Check(Hit() == 2 && stats.empty(), "a refused list gets no stats");
	refuse = false;
	for (const int32_t result : {0, 1}) {
		stockResult = result;
		Check(Hit() == result && lists == 0, "D2R's miss stays a miss");
	}
	stockResult = 2;
	length = 0;
	Check(Hit() == 2 && lists == 0, "no length, no state");
	length = 10;
	isCurse = true;
	Check(Hit() == 2 && curses == 1 && lists == 0, "a curse state goes through the curse rules");
	isCurse = false;
	Put(skillRow.data(), SkAuraStat1, int16_t {-1});
	Check(Hit() == 2 && lists == 0, "no aurastat1, no state (PD2)");
	Put(skillRow.data(), SkAuraStat1, int16_t {43});
	Put(missileRow.data(), MsSkill, int16_t {-1});
	Check(Hit() == 2 && lists == 0, "a missile without a Skill hits as in D2R");
	Put(missileRow.data(), MsSkill, int16_t {230});
	owner = nullptr;
	Check(Hit() == 0 && lists == 0, "no owner, no hit (PD2)");
}
