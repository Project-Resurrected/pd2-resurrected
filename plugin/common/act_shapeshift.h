// core-rules: PD2's shapeshift keep across an act change (#3385), ported from ProjectDiablo.dll 0x10374da0 (legacy
// PD2.gpr 0x10374d30). Pure so tests/act_shapeshift_check.cpp can pin it; skill/act_shapeshift.cpp acts on it.
//
// PD2 checks states 140 bear, 139 wolf and 176 monsterset (Vampire Form) in that order and takes the first one that
// still has its stat list. A form that ran out has no list (its expiry frees it), so it is never recast. From that
// list PD2 reads stat 350 (the skill) and 351 (its level), lets the act change run, then casts that skill at that
// level again when both are above 0. The new cast lasts the skill's full duration at that level: PD2 reads no
// remaining time.
#pragma once

#include <cstdint>

namespace pd2::act_form {

inline constexpr int32_t States[] = {140, 139, 176};  // PD2's order: bear, wolf, monsterset
inline constexpr int32_t StatSkill = 350, StatLevel = 351;

struct Form {
	int32_t skill = 0;
	int32_t level = 0;
};

// listOf(state) -> the unit's stat list of that state or null; statOf(list, stat) -> its value
template <typename ListOf, typename StatOf>
constexpr auto Capture(ListOf listOf, StatOf statOf) noexcept -> Form {
	for (const int32_t state : States) {
		if (auto* list = listOf(state)) {
			return {statOf(list, StatSkill), statOf(list, StatLevel)};
		}
	}
	return {};
}

constexpr auto Recast(Form form) noexcept -> bool {
	return form.skill > 0 && form.level > 0;
}

}  // namespace pd2::act_form
