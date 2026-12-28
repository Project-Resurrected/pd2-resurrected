// Oblivion Knight and void knight curses (#3879): PD2's close-range decision in front of D2R's think.
//
// PD2's think (AI table row 74, ProjectDiablo.dll 0x1035b110 as installed, read in the review of #3881) casts Skill4
// when its target is nearer than aip1 (6/7/8 by difficulty), has none of Amplify Damage, Weaken, Lower Resist and
// Decrepify, and a roll of 100 is below aip4. It notes frame + aip3 as the next curse's time but never asks for it
// here. Without a curse it retreats, then casts Skill3. Its ranged branch has no curse roll.
// D2R's think (3.4 0x5b7120) has the same close branch, but casts Skill4 there only when the skill's own
// auratargetstate is set and missing on the target. MonCurseCast picks one of four curses (monster_curse.cpp) and names
// no state, so D2R skipped it and went on to the retreat and Skill3. This rule takes that one decision first; everything
// else stays D2R's think. A Skill4 that names a state (putriddefiler1dungeon's MonLowerRes) keeps D2R's rule.
// No SDK service runs a monster's AI: row 74's think slot is wrapped, as missile/infernal_descent.cpp wraps the Imp's.
// The toolkit's ai_registry goes by monster class, 8 a row, and 16 classes curse here. Server only.
#include "common.h"
#include "registry.h"

#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int KnightAiRow = 74;  // monai OblivionKnight
constexpr int32_t CurseStates[] = {9, 19, 61, 60};  // states.txt amplifydamage, weaken, lowerresist, decrepify

using KnightThinkFn = void (*)(Game*, Unit*, uint8_t* tick) noexcept;
KnightThinkFn g_knightThink = nullptr;

// The monstats value of aip1-aip8 for the tick's difficulty
auto Aip(const uint8_t* monster, int n, int difficulty) noexcept -> int32_t {
	return At<int16_t>(monster, d2r::rva::MonAiParams + 2 * (3 * (n - 1) + difficulty));
}

auto Cursed(Unit* target) noexcept -> bool {
	const auto has = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState);
	return std::any_of(std::begin(CurseStates), std::end(CurseStates), [&](int32_t s) { return has(target, s) != 0; });
}

// PD2's close-range curse: true when the knight casts it in this think
auto CastsCurse(Game* game, Unit* knight, uint8_t* tick) noexcept -> bool {
	using namespace d2r::rva;
	Unit* target = At<Unit*>(tick, AiTickTarget);
	const auto* monster = At<const uint8_t*>(tick, AiTickMonStats);
	const int difficulty = At<uint8_t>(tick, AiTickDifficulty);
	if (target == nullptr || monster == nullptr || At<int32_t>(tick, AiTickDistance) >= Aip(monster, 1, difficulty)) {
		return false;
	}
	const int32_t skillId = At<int16_t>(monster, MonSkills + 2 * 3);
	const uint8_t* skill = skillId > 0 ? d2r::api.getSkillRecord(d2r::DataFlag(game), skillId) : nullptr;
	if (skill == nullptr || At<int16_t>(skill, SkAuraTargetState) > 0 || Cursed(target)) {
		return false;  // no Skill4, one D2R's think casts itself, or a target that has a curse
	}
	uint32_t* seed = d2r::api.unitSeed(knight);
	if (seed == nullptr || static_cast<int32_t>(d2r::RandomBelow(seed, 100)) >= Aip(monster, 4, difficulty)) {
		return false;
	}
	d2r::Engine<int32_t (*)(Game*, Unit*, uint8_t, int32_t, Unit*, int32_t, int32_t, uint8_t) noexcept>(
	    d2r::sig::AiUseSkill)(game, knight, At<uint8_t>(monster, MonSkillModes + 3), skillId, target, 0, 0, 0);
	if (auto* control = At<uint8_t*>(tick, AiTickControl); control != nullptr) {  // written as PD2 and D2R do
		*reinterpret_cast<int32_t*>(control + AiControlParams) = At<int32_t>(game, GameFrame) + Aip(monster, 3, difficulty);
	}
	return true;
}

void KnightThink(Game* game, Unit* knight, uint8_t* tick) noexcept {
	if (game == nullptr || knight == nullptr || tick == nullptr || !CastsCurse(game, knight, tick)) {
		g_knightThink(game, knight, tick);
	}
}

}  // namespace

auto InstallOblivionKnightCurse(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool sigs = d2r::api.unitSeed != nullptr && d2r::api.getSkillRecord != nullptr &&
	                  d2r::sig::AiTable.state == sigscan::State::Ok && d2r::sig::AiUseSkill.state == sigscan::State::Ok &&
	                  d2r::sig::UnitHasState.state == sigscan::State::Ok;
	// The AI table's think column is d2r::sig::AiTable; D2R's think is kept before its slot moves
	const uint64_t slot = d2r::sig::AiTable.rva + uint64_t {KnightAiRow} * d2r::rva::AiRowSize;
	const uint64_t stock = sigs ? *reinterpret_cast<const uint64_t*>(context->exeBase + slot) : 0;
	g_knightThink = reinterpret_cast<KnightThinkFn>(stock);
	const bool on = stock != 0 && context->PatchWriteU64(slot, &stock, sizeof(stock), reinterpret_cast<uint64_t>(&KnightThink));
	plog::Info("oblivion-knight-curse: close-range curse %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; oblivion-knight-curse%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallOblivionKnightCurse, 870)
