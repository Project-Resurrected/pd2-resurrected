// Runs missile srvhit 61 (the throwing potions' clouds, #4078) with the engine calls replaced by host probes: a resist cut
// on an immune monster is halved, as in PD2.
#include "../core-rules/missile/hit_effects.cpp"

#include <array>
#include <cstdlib>
#include <map>

namespace {
using namespace d2r::rva;
constexpr int32_t ColdResist = 43, Velocity = 67, AttackRate = 68, Cloud = 277;
alignas(8) std::array<uint8_t, 0x400> gameBytes {}, missileBytes {}, ownerBytes {}, targetBytes {}, missileRow {}, tables {};
Unit* owner = reinterpret_cast<Unit*>(ownerBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
int32_t resist = 0;
int listCell = 0;
bool listed = false;
std::map<int32_t, int32_t> stats;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Row(uint32_t, int32_t) noexcept -> const uint8_t* { return missileRow.data(); }
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
auto Tables(uint32_t) noexcept -> const uint8_t* { return tables.data(); }
auto Level(Unit*) noexcept -> int32_t { return 1; }
auto UnitStatOf(Unit* unit, int32_t stat, int32_t) noexcept -> int32_t {
	return unit == target && stat == ColdResist ? resist - (listed ? 50 : 0) : 0;
}
auto NewList(d2r::StateListRequest* r) noexcept -> void* {
	Check(r->owner == owner && r->unit == target && r->state == Cloud && r->frames == 100, "the cloud's state for its time");
	listed = true;  // a resist read from here on would have the new list in it
	return &listCell;
}
void SetStat(uint32_t, void*, int32_t stat, int32_t value, int32_t) noexcept { stats[stat] = value; }
void Nothing(Unit*, int32_t, int32_t) noexcept {}

// The cut a cloud of -10 leaves on a unit of this type and class that resists `current`
auto Cut(int32_t current, int32_t type = UnitMonster, int32_t classId = 0) noexcept -> int32_t {
	Put(targetBytes.data(), UnitType, type);
	Put(targetBytes.data(), UnitClassId, classId);
	resist = current;
	listed = false;
	stats.clear();
	Check(SrvHitState(reinterpret_cast<Game*>(gameBytes.data()), reinterpret_cast<Unit*>(missileBytes.data()), target) == 2,
	      "the hit deals the missile's damage");
	return stats[ColdResist];
}
}  // namespace

int main() {
	Bind(d2r::sig::MissileRecord, Row);
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::DataTables, Tables);
	Bind(d2r::sig::MissileLevel, Level);
	Bind(d2r::sig::UnitStat, UnitStatOf);
	Bind(d2r::sig::NewStateList, NewList);
	Bind(d2r::sig::SetListStat, SetStat);
	Bind(d2r::sig::SetStateGfxFlag, Nothing);
	Bind(d2r::sig::SkillStateExpired, Nothing);
	Put(tables.data(), TablesStateCount, uint64_t {400});
	Put(missileRow.data(), MsSkill, int16_t {-1});
	Put(missileRow.data(), MsHitPar1, Cloud);
	Put(missileRow.data(), MsHitPar2, int32_t {100});
	Put(missileRow.data(), MsHitPar3, ColdResist);
	Put(missileRow.data(), MsCltHitPar1, int32_t {-10});
	Put(missileRow.data(), MsCltHitPar2, int32_t {-1});

	Check(Cut(105) == -5, "an immune monster loses half");
	Check(Cut(100) == -5 && Cut(99) == -10, "immune is 100 or more");
	Check(Cut(120, UnitMonster, 338) == -10, "a mercenary loses all of it");
	Check(Cut(120, 0) == -10, "and so does a player");

	// Kanemith's blaze: two stats, neither a resist
	Put(missileRow.data(), MsHitPar3, Velocity);
	Put(missileRow.data(), MsCltHitPar1, int32_t {-60});
	Put(missileRow.data(), MsCltHitPar2, AttackRate);
	Put(missileRow.data(), MsCltHitPar3, int32_t {-60});
	Cut(120);
	Check(stats[Velocity] == -60 && stats[AttackRate] == -60, "other stats are not halved");
}
