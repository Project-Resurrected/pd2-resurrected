// The roll of a charge-up hit adds the unit's progressive_tohit to the skill's to-hit, as PD2's srvdo 170 does (#3972).
#include "../core-rules/skill/charge_up.cpp"

#include <array>
#include <cstdlib>

namespace {
constexpr int32_t TigerStrikeId = 254, Level = 20, SkillToHitPercent = 310;
std::array<uint8_t, 0x100> assassinBytes {};
Unit* assassin = reinterpret_cast<Unit*>(assassinBytes.data());
int32_t progressive = 0;
uint64_t redirected = 0;  // what the call in srvdo 34 lands on after the install

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto StockToHit(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	return unit == assassin && skillId == TigerStrikeId && level == Level ? SkillToHitPercent : -1;
}
auto Stat(Unit* unit, int32_t stat, int32_t layer) noexcept -> int32_t {
	return unit == assassin && stat == 325 && layer == 0 ? progressive : 0;
}
}  // namespace

// The parts of core-rules the to-hit does not reach
namespace pd2r::skills {
QueueHitFn g_queueHitOriginal = nullptr;
auto ClampCount(int32_t count) noexcept -> int32_t { return count; }
auto DropStateList(uint32_t, Unit*, int32_t) noexcept -> void {}
auto SkillPoison(Unit*, int32_t, int32_t) noexcept -> int32_t { return 0; }
auto AddMissilePoison(Unit*, int32_t) noexcept -> void {}
}  // namespace pd2r::skills

// Stands in for the byte patch: only srvdo 34's to-hit call is expected here
auto RedirectCall(const D2RL::PluginContext*, const char* pattern, uint32_t callAt, uint64_t entry, uint64_t* original) noexcept
	-> bool {
	Check(std::strncmp(pattern + callAt * 3, "e8 ", 3) == 0, "the redirect starts at a call");
	*original = reinterpret_cast<uint64_t>(&StockToHit);
	redirected = entry;
	return true;
}

int main() {
	d2r::sig::UnitStat.address = reinterpret_cast<uint64_t>(&Stat);
	d2r::sig::UnitStat.state = sigscan::State::Ok;
	char report[256] = "";
	InstallChargeHit(nullptr, report, sizeof(report));
	Check(redirected != 0, "the install takes srvdo 34's to-hit call");
	const auto toHit = reinterpret_cast<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(redirected);
	Check(toHit(assassin, TigerStrikeId, Level) == SkillToHitPercent, "no charges: the skill's to-hit alone");
	progressive = 100;  // two charges of Tiger Strike
	Check(toHit(assassin, TigerStrikeId, Level) == SkillToHitPercent + 100, "charges raise it");
}
