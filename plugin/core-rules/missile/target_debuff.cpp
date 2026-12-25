// Missile srvhit 50 puts its Skill's debuff on the unit it hits (#3611): Arctic Blast, Inferno and Poison Creeper lower
// a resist, Uber Madawc's axes put Amplify Damage and an open wound.
//
// ProjectDiablo.dll 0x103a8170 keeps 1.13c's age test (sHitPar1), then calls 0x1036cc00 (game, owner, target, the
// missile row's Skill, the missile's level, 0, 1): auratargetstate for auralencalc frames with aurastat1-6, through the
// timed-state helper 0x1036c990 / 0x1036d840. D2R 95032's srvhit 50 (0x4614a0) is 1.13c's: the age test, then 2 (the
// hit counts) or 0. No SDK service sees a missile's srvhit result, so the slot is wrapped.
#include "shared.h"

#include "../item_rules.h"        // SkillCurse
#include "../skill/common.h"      // TimedStatList
#include "../skill/registry.h"

namespace {

constexpr int DebuffSlot = 50;
constexpr int32_t HitCounts = 2;  // srvhit's result that deals the missile's damage
MissileSrvHitFn g_stock = nullptr;

void PutDebuff(Game* game, Unit* missile, Unit* owner, Unit* hit) noexcept {
	using namespace d2r::rva;
	using pd2r::skills::StatValue;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto* row = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MissileRecord)(
		dataFlag, At<int32_t>(missile, UnitClassId));
	const int32_t skillId = row != nullptr ? At<int16_t>(row, MsSkill) : -1;
	const uint8_t* skill = skillId >= 0 ? d2r::api.getSkillRecord(dataFlag, skillId) : nullptr;
	const int32_t state = skill != nullptr ? At<int16_t>(skill, SkAuraTargetState) : 0;
	if (state <= 0 || At<int16_t>(skill, SkAuraStat1) < 0) {  // PD2 puts no state without aurastat1
		return;
	}
	const int32_t level = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileLevel)(missile);
	if (d2r::Engine<uint32_t (*)(uint32_t, int32_t) noexcept>(d2r::sig::StateIsCurse)(dataFlag, state) != 0) {
		SkillCurse(game, owner, hit, skillId, level);  // PD2's helper has the curse limit and curse resistance
		return;
	}
	const int32_t frames = d2r::EvalCalc(game, owner, skill, SkAuraLenCalc, skillId, level);
	if (frames <= 0) {
		return;
	}
	StatValue stats[pd2r::skills::AuraStats];
	size_t count = 0;
	for (int i = 0; i < static_cast<int>(pd2r::skills::AuraStats); ++i) {
		const int32_t stat = At<int16_t>(skill, SkAuraStat1 + 2 * i);
		if (stat >= 0) {
			stats[count++] = pd2r::skills::HalvedOnImmune(
				hit, {stat, d2r::EvalCalc(game, owner, skill, SkAuraStatCalc1 + 4 * i, skillId, level)});
		}
	}
	pd2r::skills::TimedStatList(dataFlag, owner, hit, skillId, level, frames, state, stats, stats + count);
}

auto SrvHitDebuff(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	const int32_t result = g_stock(game, missile, hit);
	if (result != HitCounts) {
		return result;
	}
	Unit* owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile);
	if (owner == nullptr) {
		return 0;  // as PD2: no hit without an owner
	}
	PutDebuff(game, missile, owner, hit);
	return result;
}

}  // namespace

auto InstallTargetDebuff(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	bool on = d2r::sig::MissileSrvHitTable.state == sigscan::State::Ok;
	if (on) {
		const uint64_t slot = d2r::sig::MissileSrvHitTable.rva + DebuffSlot * sizeof(uint64_t);
		const uint64_t own = At<uint64_t>(reinterpret_cast<const void*>(context->exeBase + slot), 0);
		g_stock = reinterpret_cast<MissileSrvHitFn>(own);
		on = own != 0 && context->PatchWriteU64(slot, &own, sizeof(own), reinterpret_cast<uint64_t>(&SrvHitDebuff));
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; missile target debuff%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallTargetDebuff, 690)
