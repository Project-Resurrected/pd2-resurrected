// Multiple Shot's damage per unit an arrow hits (#4010): PD2 takes 20% off for each unit the arrow pierced after the first,
// so the last unit, which it does not pierce, takes the same share as the one before it. Runs the real pierce roll and dmg 20
// around D2R's collision steps (0x4639a0): a pierce left is spent first, then the damage of the hit. A missed arrow ends there.
#include "../core-rules/item/patches.cpp"
#include "../core-rules/missile/amazon.cpp"

#include <array>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace missiles {
auto HitSubMissiles(Game*, Unit*, Unit*) noexcept -> int32_t { return 1; }  // sub_missiles.cpp's, not reached here
}  // namespace missiles

namespace {
constexpr int32_t SkillPierce = 0xa6, PiercesLeft = 0x148, MultipleShot = 12;
std::array<uint8_t, 0x200> gameBytes {}, arrowBytes {}, archerBytes {};
std::array<uint8_t, 0x200> row {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* arrow = reinterpret_cast<Unit*>(arrowBytes.data());
Unit* archer = reinterpret_cast<Unit*>(archerBytes.data());
std::map<int32_t, int32_t> arrowStats, archerStats;

void Check(bool ok, const std::string& name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name.c_str());
	if (!ok) {
		std::exit(1);
	}
}
auto StatNow(Unit* unit, int32_t stat, int32_t) noexcept -> int32_t { return (unit == arrow ? arrowStats : archerStats)[stat]; }
void SetNow(Unit* unit, int32_t stat, int32_t value, int32_t) noexcept { (unit == arrow ? arrowStats : archerStats)[stat] = value; }
auto Row(uint32_t, int32_t) noexcept -> const uint8_t* { return row.data(); }
auto Owner(Game*, Unit*) noexcept -> Unit* { return archer; }
auto Skill(Unit*) noexcept -> int32_t { return MultipleShot; }
auto Calc(uint32_t, Unit*, Unit*, int32_t calc, int32_t, int32_t) noexcept -> int32_t { return calc; }
template <typename Fn> void Bind(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}
template <typename T> void Put(uint8_t* at, int offset, T value) { std::memcpy(at + offset, &value, sizeof(value)); }

// The arrow flown through `units` units in a row until it stops: the share of its damage each hit deals
auto Hits(int32_t units) -> std::vector<int32_t> {
	std::vector<int32_t> shares;
	for (int32_t unit = 0; unit < units; ++unit) {
		const bool pierced = arrowStats[PiercesLeft] > 0;
		arrowStats[PiercesLeft] -= pierced ? 1 : 0;
		std::array<uint8_t, 0x200> damage {};
		Put(damage.data(), d2r::rva::DmgPhys, int32_t {100});
		SrvDmgPierceFalloff(game, arrow, nullptr, reinterpret_cast<d2r::Damage*>(damage.data()));
		shares.push_back(At<int32_t>(damage.data(), d2r::rva::DmgPhys));
		if (!pierced) {
			break;
		}
	}
	return shares;
}

// An arrow made with `pierces` pierces by the pierce roll
auto Fly(int32_t pierces, int32_t units) -> std::vector<int32_t> {
	arrowStats.clear();
	// The roll is certain or impossible at chance 100 or 0; a fixed count comes from the seed at 50%
	archerStats = {{SkillPierce, pierces == 0 ? 0 : pierces == 10 ? 100 : 50}, {PiercesLeft, 1}};
	for (; pierces != 0 && pierces != 10; ++archerStats[PiercesLeft]) {
		arrowStats.clear();
		PierceRoll(game, arrow, archer);
		if (arrowStats[PiercesLeft] == pierces) {
			break;
		}
	}
	if (pierces == 0 || pierces == 10) {
		PierceRoll(game, arrow, archer);
	}
	Check(arrowStats[PiercesLeft] == pierces, "an arrow with " + std::to_string(pierces) + " pierces");
	return Hits(units);
}

// An arrow whose pierces D2R rolled itself, as without the pierce roll's hook
auto FlyUnhooked(int32_t pierces, int32_t units) -> std::vector<int32_t> {
	arrowStats = {{PiercesLeft, pierces}};
	return Hits(units);
}
}  // namespace

// amazon.cpp also defines Exploding Arrow. Multiple Shot must never send its visual missiles.
auto missiles::SendToWatchers(Game*, Unit*) noexcept -> uint32_t { std::abort(); }

// The per-hand stat sum (item/books.cpp): no mastery adds to the pierce chance here
auto HandStatSum(Unit*, uint32_t) noexcept -> int32_t { return 0; }
// The rest of core-rules that patches.cpp names: the pierce roll reads stats through the first, the others belong to its other
// patches and are never called here
namespace itemrules {
auto Stat(Unit* unit, uint32_t stat) noexcept -> int32_t { return StatNow(unit, static_cast<int32_t>(stat), 0); }
auto AllocateRelay(uint64_t) noexcept -> uint8_t* { return nullptr; }
}  // namespace itemrules
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }
auto AiOwnerGetter() noexcept -> Unit* (*)(Unit*) noexcept { return nullptr; }

int main() {
	Bind(d2r::sig::UnitStat, StatNow);
	Bind(d2r::sig::UnitStatNoParam, StatNow);
	Bind(d2r::sig::UnitBaseStat, StatNow);
	Bind(d2r::sig::SetUnitStat, SetNow);
	Bind(d2r::sig::MissileRecord, Row);
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::MissileSkill, Skill);
	Bind(d2r::sig::EvalMissileCalc, Calc);
	Put(arrowBytes.data(), d2r::rva::UnitType, int32_t {3});
	Put(row.data(), 0x24, uint8_t {4});    // Pierce
	Put(row.data(), 0x30, int16_t {20});   // pSrvDmgFunc
	Put(row.data(), d2r::rva::MsDmgCalc1, int32_t {20});
	Put(row.data(), d2r::rva::MsDParam1, int32_t {20});

	using Shares = std::vector<int32_t>;
	Check(Fly(0, 3) == Shares {100}, "no pierce: one unit, full damage");
	Check(Fly(1, 3) == Shares {100, 100}, "1 pierce: the last unit takes full damage too");
	Check(Fly(2, 4) == Shares {100, 80, 80}, "2 pierces: 100, 80, 80");
	Check(Fly(3, 5) == Shares {100, 80, 60, 60}, "3 pierces: 100, 80, 60, 60");
	Check(Fly(10, 8) == Shares {100, 80, 60, 40, 20, 20, 20, 20}, "10 pierces: down to 20 and no lower");
	Check(FlyUnhooked(0, 3) == Shares {100}, "without the roll's hook, no pierce: full damage");
	Check(FlyUnhooked(3, 5) == Shares {100, 80, 60, 40}, "without the roll's hook the damage still falls, by hits");
	Check(FlyUnhooked(10, 8) == Shares {100, 80, 60, 40, 20, 20, 20, 20}, "and not below 20");
	Put(row.data(), 0x30, int16_t {0});
	Fly(3, 0);
	Check(arrowStats.count(522) == 0, "another missile gets no pierce_count: a Classic or LoD game has no such stat");
}
