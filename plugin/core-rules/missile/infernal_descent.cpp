// Infernal Descent PROTOTYPE (Demon Warlock; local only, not for merge): Blood Boil's row (skill 380) casts a meteor,
// and where it lands its calc3 Wild Imps appear for the caster (the raven creator: petmax 6, the oldest replaced; Raven
// AI, Param5 attacks; removed calc4 frames on). srvhit 14 (the meteor centre's landing) is wrapped: D2R's landing runs
// as before, then a centre whose Skill column is Blood Boil summons. No free srvhit slot is left (61-70 are taken).
#include "shared.h"

#include "../skill/registry.h"
#include "sig.h"

auto SummonRavensAt(d2r::Game* game, d2r::Unit* caster, int32_t skillId, int32_t level, int32_t x, int32_t y) noexcept
    -> int64_t;  // skill/raven.cpp

namespace {

constexpr int StockSlot = 14;          // srvhit 14: meteorcenter's landing
constexpr int16_t SkillDescent = 380;  // Blood Boil's row, the prototype's Infernal Descent

MissileSrvHitFn g_stock = nullptr;
std::atomic<uint32_t> g_casts {0}, g_made {0};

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
	int32_t x = 0, y = 0;
	if (owner != nullptr && level > 0 && d2r::UnitXY(missile, &x, &y)) {
		const int64_t made = SummonRavensAt(game, owner, SkillDescent, level, x, y);
		const uint32_t n = g_casts.fetch_add(1) + 1;
		g_made += made != 0 ? 1 : 0;
		if (n <= 20) {  // prototype trace: the first casts only, no per-event logging after that
			plog::Info("infernal descent: landing %u at %d,%d level %d -> %s", n, x, y, level, made ? "imps" : "refused");
		}
	}
	return result;
}

}  // namespace

auto InstallInfernalDescent(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const uint64_t slot = d2r::rva::MissileSrvHitTable + StockSlot * 8;
	const uint64_t stock = *reinterpret_cast<const uint64_t*>(context->exeBase + slot);
	g_stock = reinterpret_cast<MissileSrvHitFn>(stock);  // set before the slot points at SrvHitDescent
	const bool ok = stock != 0 && d2r::sig::MissileRecord.state == sigscan::State::Ok &&
	                d2r::sig::MissileOwner.state == sigscan::State::Ok &&
	                d2r::sig::MissileLevel.state == sigscan::State::Ok &&
	                context->PatchWriteU64(slot, &stock, sizeof(stock), reinterpret_cast<uint64_t>(&SrvHitDescent));
	plog::Info("infernal descent prototype%s", ok ? "" : " FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; infernal descent%s", ok ? "" : " FAILED");
	}
	return ok;
}

PD2R_RULE(InstallInfernalDescent, 560)
