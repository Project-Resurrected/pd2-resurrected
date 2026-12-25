// core-rules: the attack rating a missile brings to D2R's to-hit roll (#3610), without engine types, so a host check
// covers it (plugin/tests/missile_to_hit_check.cpp). The hook is plugin/core-rules/missile/attack_rating.cpp.
//
// PD2's collision (installed ProjectDiablo.dll 0x103061e0) passes 0x102fb880(missile, owner) into its roll 0x10305140:
// D2Common #10653 (the skill's to-hit) for the missile's skill and level, plus 0x10381790(owner,
// passive_mastery_throw_th). It never reads the missile's own stat 19, and the roll adds the owner's attack rating.
#pragma once

#include <cstdint>

namespace pd2::missile_to_hit {

// `Engine` gives Skill(missile), Level(missile), SkillToHit(owner, skill, level) and ThrowMastery(owner)
template <typename Engine, typename Unit>
auto AttackRating(const Engine& engine, Unit* missile, Unit* owner) noexcept -> int32_t {
	if (missile == nullptr || owner == nullptr) {
		return 0;
	}
	return engine.SkillToHit(owner, engine.Skill(missile), engine.Level(missile)) + engine.ThrowMastery(owner);
}

}  // namespace pd2::missile_to_hit
