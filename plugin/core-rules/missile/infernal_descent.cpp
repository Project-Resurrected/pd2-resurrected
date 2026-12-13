// Infernal Descent PROTOTYPE (Demon Warlock; local only, not for merge): Blood Boil's row (skill 380) casts a meteor,
// and where it lands its calc3 Wild Imps appear for the caster (the raven creator: petmax, the oldest replaced as new
// ones spawn; Raven AI). Each imp ends after Param5 attacks or calc4 frames after it appears, idle or not, whichever
// comes first. srvhit 14 (the meteor centre's landing) is wrapped: D2R's landing runs as before, then a centre whose Skill
// column is Blood Boil summons. No free srvhit slot is left (61-70 are taken). The lifetime: monai row 107's (Raven)
// think is wrapped. It counts each attack the think starts (mode A1 after it); at the last one's end, or at the end
// frame, the imp is taken off its owner's pet list and killed at once by D2R's RemovePet (0x4ffd30, as wolves.cpp and
// the petmax replacement do). Seen in game: D2R's raven count never ran down for these imps, and a zeroed count let an
// idle imp linger 1-5 s more, so the wrapper counts and removes. Targeting: with an enemy within AcquireRange of the
// imp (D2R's nearest-target search, Chain Lightning's flags, as decoy.cpp) the wrapper starts an A1 attack at it on the
// spot; the imp's MissA1 (infernalimpbolt, CollideKill 0 + LastCollide 1) flies through each enemy in its line once.
// With none in range the stock Raven think moves it (to the next enemy or back to the owner).
#include "shared.h"

#include "../skill/registry.h"
#include "../skill_functions.h"  // AiOwnerGetter
#include "sig.h"

auto SummonRavensAt(d2r::Game* game, d2r::Unit* caster, int32_t skillId, int32_t level, int32_t x, int32_t y,
                    void (*onPet)(d2r::Game*, d2r::Unit*) noexcept) noexcept -> int64_t;  // skill/raven.cpp

namespace {

constexpr int StockSlot = 14;          // srvhit 14: meteorcenter's landing
constexpr int16_t SkillDescent = 380;  // Blood Boil's row, the prototype's Infernal Descent
constexpr int RavenAiRow = 107;        // monai Raven
constexpr int32_t ModeAttack1 = 4;     // monmode A1
constexpr int32_t AcquireRange = 16;   // subtiles around the imp searched for a target to shoot from where it stands

using ThinkFn = void (*)(Game*, Unit*, uint8_t*) noexcept;

MissileSrvHitFn g_stock = nullptr;
ThinkFn g_ravenThink = nullptr;
AiOwnerFn g_aiOwner = nullptr;
std::atomic<uint32_t> g_casts {0}, g_expired {0}, g_spent {0};

// shortcut: one game's imps in a fixed ring (solo prototype); an entry is matched by pointer and unit id, so a
// replaced imp's stale entry never touches another unit. Upgrade to per-game storage for multiplayer.
struct Timed {
	Unit* pet;
	uint32_t id;
	int32_t end;
	int32_t attacksLeft;
};
Timed g_timed[64] {};
uint32_t g_next = 0;
int32_t g_lifetime = 0, g_attacks = 0;  // calc4 and Param5 of the landing being summoned (game thread)

void OnImp(Game* game, Unit* pet) noexcept {
	if (g_lifetime > 0) {
		g_timed[g_next++ % std::size(g_timed)] = {pet, At<uint32_t>(pet, d2r::rva::UnitIdField),
		                                          At<int32_t>(game, d2r::rva::GameFrame) + g_lifetime, g_attacks};
	}
}

void RavenThink(Game* game, Unit* unit, uint8_t* tick) noexcept {
	Timed* imp = nullptr;
	if (game != nullptr && unit != nullptr) {
		for (Timed& t : g_timed) {
			if (t.pet == unit && t.id == At<uint32_t>(unit, d2r::rva::UnitIdField)) {
				imp = &t;
				break;
			}
		}
	}
	if (imp != nullptr) {
		const bool timedOut = At<int32_t>(game, d2r::rva::GameFrame) >= imp->end;
		Unit* owner = g_aiOwner(unit);
		if (owner != nullptr && (timedOut || imp->attacksLeft <= 0)) {  // a think runs once the last attack is over
			++(timedOut ? g_expired : g_spent);
			*imp = {};
			d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::rva::RemovePet)(
			    game, owner, static_cast<int32_t>(At<uint32_t>(unit, d2r::rva::UnitIdField)), 1);
			return;  // removed: no think for it
		}
	}
	if (imp != nullptr) {
		Unit* owner = g_aiOwner(unit);
		int32_t x = 0, y = 0;
		using NearestFn = Unit* (*)(Game*, Unit*, int32_t, int32_t, int32_t, uint32_t, uint32_t, int32_t*) noexcept;
		Unit* target = owner != nullptr && d2r::UnitXY(unit, &x, &y)
		                   ? d2r::Engine<NearestFn>(d2r::rva::NearestTarget)(game, owner, x, y, AcquireRange,
		                                                                    d2r::rva::NearestTargetFlags,
		                                                                    At<uint32_t>(owner, d2r::rva::UnitIdField), nullptr)
		                   : nullptr;
		if (target != nullptr) {
			d2r::Engine<void (*)(Game*, Unit*, int32_t, Unit*) noexcept>(d2r::rva::AiAttack)(game, unit, ModeAttack1, target);
			if (At<int32_t>(unit, d2r::rva::UnitMode) == ModeAttack1) {
				--imp->attacksLeft;
				return;
			}
		}
	}
	g_ravenThink(game, unit, tick);
	if (imp != nullptr && At<int32_t>(unit, d2r::rva::UnitMode) == ModeAttack1) {
		--imp->attacksLeft;
	}
}

auto SrvHitDescent(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	const int32_t result = g_stock(game, missile, hit);
	if (game == nullptr || missile == nullptr) {
		return result;
	}
	const auto* row = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MissileRecord)(
	    d2r::DataFlag(game), At<int32_t>(missile, d2r::rva::UnitClassId));
	if (row == nullptr || At<int16_t>(row, d2r::rva::MsSkill) != SkillDescent) {
		return result;
	}
	Unit* owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile);
	const int32_t level = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileLevel)(missile);
	const uint8_t* skill = owner != nullptr ? d2r::api.getSkillRecord(d2r::DataFlag(game), SkillDescent) : nullptr;
	int32_t x = 0, y = 0;
	if (skill != nullptr && level > 0 && d2r::UnitXY(missile, &x, &y)) {
		g_lifetime = d2r::EvalCalc(game, owner, skill, d2r::rva::SkCalc4, SkillDescent, level);
		g_attacks = At<int32_t>(skill, d2r::rva::SkParam5);
		const int64_t made = SummonRavensAt(game, owner, SkillDescent, level, x, y, &OnImp);
		g_lifetime = g_attacks = 0;
		const uint32_t n = g_casts.fetch_add(1) + 1;
		if (n <= 20) {  // prototype trace: the first casts only, no per-event logging after that
			plog::Info("infernal descent: landing %u at %d,%d level %d -> %s; imps ended so far: %u timed out, %u attacks spent",
			           n, x, y, level, made ? "imps" : "refused", g_expired.load(), g_spent.load());
		}
	}
	return result;
}

auto Swap(const D2RL::PluginContext* context, uint64_t slotRva, uint64_t* stock, uint64_t function) noexcept -> bool {
	*stock = *reinterpret_cast<const uint64_t*>(context->exeBase + slotRva);
	return *stock != 0 && context->PatchWriteU64(slotRva, stock, sizeof(*stock), function);
}

}  // namespace

auto InstallInfernalDescent(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t hit = 0, think = 0;
	const bool sigs = d2r::sig::MissileRecord.state == sigscan::State::Ok &&
	                  d2r::sig::MissileOwner.state == sigscan::State::Ok &&
	                  d2r::sig::MissileLevel.state == sigscan::State::Ok && d2r::sig::AiTable.state == sigscan::State::Ok;
	// The AI table's think column is d2r::sig::AiTable (blade_sentinel.cpp); each stock pointer is set before its slot moves
	const uint64_t thinkSlot = d2r::sig::AiTable.rva + static_cast<uint64_t>(RavenAiRow) * d2r::rva::AiRowSize;
	g_aiOwner = AiOwnerGetter();
	g_ravenThink = sigs ? *reinterpret_cast<ThinkFn const*>(context->exeBase + thinkSlot) : nullptr;
	g_stock = sigs ? *reinterpret_cast<MissileSrvHitFn const*>(
	                     context->exeBase + d2r::rva::MissileSrvHitTable + StockSlot * 8)
	               : nullptr;
	const bool ok = sigs && g_aiOwner != nullptr && g_ravenThink != nullptr && g_stock != nullptr &&
	                Swap(context, thinkSlot, &think, reinterpret_cast<uint64_t>(&RavenThink)) &&
	                Swap(context, d2r::rva::MissileSrvHitTable + StockSlot * 8, &hit,
	                     reinterpret_cast<uint64_t>(&SrvHitDescent));
	plog::Info("infernal descent prototype%s", ok ? "" : " FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; infernal descent%s", ok ? "" : " FAILED");
	}
	return ok;
}

PD2R_RULE(InstallInfernalDescent, 560)
