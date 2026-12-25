// A missile's hit rolls with its skill's attack rating and the Throwing Mastery's, as PD2's does (#3610; the formula and
// its PD2 source are in common/missile_to_hit.h).
//
// D2R's collision (93847 and 95032: 0x4639a0) gives its roll (0x44ba60, call at 0x463c5f) the missile's own stat 19.
// createMissile (0x5371a0) sets that stat only for creation flag 0x1000 (0x537b36), which three functions use:
// ThrowSkillMissile (0x4333f0), Strafe (0x557c10) and Blade Fury (0x56f1e0). For a player they store the skill's to-hit;
// for a monster ThrowSkillMissile and Strafe store the monster's own stat 19, which the roll then adds again. Every other
// missile (Magic Arrow, Multiple Shot, Split Throw, rebounds, fragments) stores nothing.
// So the stat read is replaced, not added to: a missile that stores a to-hit gets the same value once, and a monster's
// attack rating counts once. The roll call itself stays D2R's. No SDK service covers the to-hit roll; the block goes
// through the MutationService (PatchBytes).
#include "shared.h"

#include "../item_rules.h"
#include "../skill/registry.h"
#include "missile_to_hit.h"
#include "sig.h"

namespace {

constexpr uint32_t StatThrowToHit = 345;  // passive_mastery_throw_th, the same row in PD2's and our itemstatcost

struct Engine {
	auto Skill(Unit* missile) const noexcept -> int32_t { return missiles::MissileInt(d2r::sig::MissileSkill, missile); }
	auto Level(Unit* missile) const noexcept -> int32_t { return missiles::MissileInt(d2r::sig::MissileLevel, missile); }
	auto SkillToHit(Unit* owner, int32_t skill, int32_t level) const noexcept -> int32_t {
		return d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SkillToHit)(owner, skill, level);
	}
	auto ThrowMastery(Unit* owner) const noexcept -> int32_t { return HandStatSum(owner, StatThrowToHit); }
};

auto MissileToHit(Unit* missile, Unit* owner) noexcept -> int32_t {
	return pd2::missile_to_hit::AttackRating(Engine {}, missile, owner);
}

// The stat read, up to the roll's argument moves: mov eax,edi / test r14,r14 / je / xor r8d,r8d / lea edx,[rdi+0x13] /
// mov rcx,r14 / call UnitStat. In: r14 missile, [rsp+0x40] owner. Out: eax. The moves after it set every other argument.
constexpr size_t BlockSize = 21;

}  // namespace

auto InstallMissileToHit(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	bool on = d2r::sig::MissileStoredToHit.state == sigscan::State::Ok;
	if (on) {
		uint8_t stock[BlockSize];  // the signature fixed all but the call's target
		std::memcpy(stock, reinterpret_cast<const void*>(context->exeBase + d2r::sig::MissileStoredToHit.rva), sizeof(stock));
		// mov rcx,r14 / mov rdx,[rsp+0x40] / mov rax,MissileToHit / call rax / nop
		uint8_t block[BlockSize] = {0x49, 0x8b, 0xce, 0x48, 0x8b, 0x54, 0x24, 0x40, 0x48, 0xb8,
		                            0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xd0, 0x90};
		const uint64_t target = reinterpret_cast<uint64_t>(&MissileToHit);
		std::memcpy(block + 10, &target, sizeof(target));
		on = context->PatchBytes(d2r::sig::MissileStoredToHit.rva, stock, sizeof(stock), block, sizeof(block));
	}
	plog::Info("missile to-hit: skill and throwing mastery %s", on ? "on" : "FAILED");  // own line: the skills report is full (#2286)
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; missile to-hit%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallMissileToHit, 690)
