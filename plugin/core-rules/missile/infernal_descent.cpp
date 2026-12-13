// Infernal Descent PROTOTYPE (Demon Warlock; local only, not for merge): skill 683, the Demon tree's level 24 skill
// under Summon Defiler, casts a meteor, and where it lands its calc3 Demon Imps appear for the caster (the raven
// creator: petmax, the oldest replaced as new ones spawn). The imps run D2R's own Imp AI (monai 122: its targeting,
// line of sight, teleport and pace) with one attack skill, Infernal Imp Missile (a piercing copy of the imps' fire
// missile). Each imp ends after Param5 attacks or calc4 frames after it appears, idle or not, whichever comes first.
// srvhit 14 (the meteor centre's landing) is wrapped: D2R's landing runs as before, then a centre whose Skill column is
// Infernal Descent summons. No free srvhit slot is left (61-70 are taken). The lifetime: monai row 122's (Imp) think is
// wrapped. For our imps only (their monstats class), it counts each attack the think starts (mode A1 after it); at the
// last one's end, or at the end frame, D2R's RemovePet (0x4ffd30, as wolves.cpp and the petmax replacement) takes the
// imp off its owner's pet list and kills it at once. Each imp's end frame and attacks left live in its game's own
// counters (rva::GameCounter, as lucion_ai.cpp), keyed by its unit id, so every game of a multiplayer host keeps its own.
// Aggression: when the think's tick already holds a live hostile target within ShootRange, the wrapper casts Infernal
// Imp Missile at it on the spot (AiUseSkill, as merc_ai.cpp); otherwise the stock Imp think runs. The imps have no
// teleport (no Skill1). The Imp AI does not think while it has no target, so each imp is also watched once per game
// update (the ThreadService, as blaze_phasing.cpp) until it is gone: an idle imp still ends at its end frame.
#include "shared.h"

#include "../skill/registry.h"
#include "../skill_functions.h"  // AiOwnerGetter
#include "sig.h"

#include "phasing.h"  // UnitKey / KeyedUnit: a game-id key that survives the game ending

#include <D2RLPlugin/threads.h>

auto SummonRavensAt(d2r::Game* game, d2r::Unit* caster, int32_t skillId, int32_t level, int32_t x, int32_t y,
                    void (*onPet)(d2r::Game*, d2r::Unit*) noexcept) noexcept -> int64_t;  // skill/raven.cpp

namespace {

constexpr int StockSlot = 14;          // srvhit 14: meteorcenter's landing
constexpr int16_t SkillDescent = 683;  // Infernal Descent (skills.txt row added after Mon Bloodwarp)
constexpr int ImpAiRow = 122;          // monai Imp
constexpr int32_t ModeAttack1 = 4;     // monmode A1: the Imp AI's Skill4, Infernal Imp Missile
constexpr int32_t SkillImpMissile = 684;  // Infernal Imp Missile
constexpr int32_t ShootRange = 20;        // subtiles: a tick target this close is shot from where the imp stands
// Game counter keys: tag byte + the imp's 24-bit unit id. End frame 0 means not one of ours (or already removed).
constexpr uint32_t EndTag = 0x49u << 24, AttacksTag = 0x4au << 24;

using ThinkFn = void (*)(Game*, Unit*, uint8_t*) noexcept;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
MissileSrvHitFn g_stock = nullptr;
ThinkFn g_impThink = nullptr;
AiOwnerFn g_aiOwner = nullptr;
std::atomic<uint32_t> g_casts {0}, g_expired {0}, g_spent {0};
std::atomic<int32_t> g_impClass {-1};  // wildimp's monstats id, read from the first imp made
thread_local int32_t t_lifetime = 0, t_attacks = 0, t_made = 0;  // calc4, Param5, imps made: the landing being summoned

auto Counter(Game* game, uint32_t tag, Unit* imp) noexcept -> int32_t& {
	uint32_t key = tag | (At<uint32_t>(imp, d2r::rva::UnitIdField) & 0xffffffu);
	return *d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::rva::GameCounter)(
	    reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

// End the imp now when its time or its attacks are used up: true when it was removed (no think for it then). The count
// drops when an attack starts, so a spent imp stays while it is still in that attack: its missile leaves mid-animation.
auto EndIfDue(Game* game, Unit* imp, int32_t& end, int32_t attacksLeft) noexcept -> bool {
	const bool timedOut = At<int32_t>(game, d2r::rva::GameFrame) >= end;
	const bool spent = attacksLeft <= 0 && At<int32_t>(imp, d2r::rva::UnitMode) != ModeAttack1;
	Unit* owner = timedOut || spent ? g_aiOwner(imp) : nullptr;
	if (owner == nullptr) {
		return false;
	}
	++(timedOut ? g_expired : g_spent);
	end = 0;
	d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::rva::RemovePet)(
	    game, owner, static_cast<int32_t>(At<uint32_t>(imp, d2r::rva::UnitIdField)), 1);
	return true;
}

void WatchImp(const D2RL::PluginContext*, void* user) noexcept {
	Game* game = nullptr;
	Unit* imp = pd2::phasing::KeyedUnit(reinterpret_cast<uintptr_t>(user), &game);
	if (imp == nullptr || At<int32_t>(imp, d2r::rva::UnitClassId) != g_impClass.load(std::memory_order_relaxed) ||
	    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::rva::UnitDead)(imp) != 0) {
		return;  // gone or dying (killed, replaced by the cap: its corpse stays a unit), or its game ended
	}
	int32_t& end = Counter(game, EndTag, imp);
	if (end == 0 || EndIfDue(game, imp, end, Counter(game, AttacksTag, imp))) {
		return;
	}
	g_threads->runOnGameThread(g_context, WatchImp, user);  // shortcut: a refused queue leaves only the think's check
}

void OnImp(Game* game, Unit* pet) noexcept {
	if (t_lifetime > 0) {
		++t_made;
		g_impClass.store(At<int32_t>(pet, d2r::rva::UnitClassId), std::memory_order_relaxed);
		Counter(game, EndTag, pet) = At<int32_t>(game, d2r::rva::GameFrame) + t_lifetime;
		Counter(game, AttacksTag, pet) = t_attacks;
		g_threads->runOnGameThread(g_context, WatchImp, reinterpret_cast<void*>(pd2::phasing::UnitKey(game, pet)));
	}
}

void ImpThink(Game* game, Unit* unit, uint8_t* tick) noexcept {
	const bool ours = game != nullptr && unit != nullptr &&
	                  At<int32_t>(unit, d2r::rva::UnitClassId) == g_impClass.load(std::memory_order_relaxed);
	int32_t* end = ours ? &Counter(game, EndTag, unit) : nullptr;
	if (end == nullptr || *end == 0) {
		g_impThink(game, unit, tick);  // not ours, or a wildimp no landing made: plain Imp AI
		return;
	}
	int32_t& attacksLeft = Counter(game, AttacksTag, unit);
	if (EndIfDue(game, unit, *end, attacksLeft) || attacksLeft <= 0) {  // spent: no new attack while the last one ends
		return;
	}
	Unit* owner = g_aiOwner(unit);
	Unit* target = tick != nullptr ? At<Unit*>(tick, d2r::rva::AiTickTarget) : nullptr;
	if (target != nullptr && target != owner &&
	    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::rva::UnitAlignment)(target) == 0 &&
	    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::rva::UnitDead)(target) == 0 &&
	    d2r::Engine<int32_t (*)(Unit*, Unit*) noexcept>(d2r::sig::UnitDistance)(unit, target) <= ShootRange &&
	    d2r::Engine<int32_t (*)(Game*, Unit*, uint8_t, int32_t, Unit*, int32_t, int32_t, uint8_t) noexcept>(
	        d2r::sig::AiUseSkill)(game, unit, ModeAttack1, SkillImpMissile, target, 0, 0, 0) != 0) {
		--attacksLeft;
		return;
	}
	g_impThink(game, unit, tick);
	if (At<int32_t>(unit, d2r::rva::UnitMode) == ModeAttack1) {
		--attacksLeft;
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
		t_lifetime = d2r::EvalCalc(game, owner, skill, d2r::rva::SkCalc4, SkillDescent, level);
		t_attacks = At<int32_t>(skill, d2r::rva::SkParam5);
		t_made = 0;
		const int64_t made = SummonRavensAt(game, owner, SkillDescent, level, x, y, &OnImp);
		t_lifetime = t_attacks = 0;
		const uint32_t n = g_casts.fetch_add(1) + 1;
		if (n <= 20) {  // prototype trace: the first casts only, no per-event logging after that
			plog::Info("infernal descent: landing %u at %d,%d level %d -> %s (%d made); imps ended so far: %u timed out, "
			           "%u attacks spent",
			           n, x, y, level, made ? "imps" : "refused", t_made, g_expired.load(), g_spent.load());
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
	g_context = context;
	if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize)) {
		g_threads = nullptr;
	}
	const bool sigs = d2r::sig::MissileRecord.state == sigscan::State::Ok &&
	                  d2r::sig::MissileOwner.state == sigscan::State::Ok &&
	                  d2r::sig::MissileLevel.state == sigscan::State::Ok && d2r::sig::AiTable.state == sigscan::State::Ok &&
	                  d2r::sig::AiUseSkill.state == sigscan::State::Ok && d2r::sig::UnitDistance.state == sigscan::State::Ok &&
	                  g_threads != nullptr && d2r::sig::GameKey.state == sigscan::State::Ok &&
	                  d2r::sig::GameById.state == sigscan::State::Ok;
	// The AI table's think column is d2r::sig::AiTable (blade_sentinel.cpp); each stock pointer is set before its slot moves
	const uint64_t thinkSlot = d2r::sig::AiTable.rva + static_cast<uint64_t>(ImpAiRow) * d2r::rva::AiRowSize;
	g_aiOwner = AiOwnerGetter();
	g_impThink = sigs ? *reinterpret_cast<ThinkFn const*>(context->exeBase + thinkSlot) : nullptr;
	g_stock = sigs ? *reinterpret_cast<MissileSrvHitFn const*>(
	                     context->exeBase + d2r::rva::MissileSrvHitTable + StockSlot * 8)
	               : nullptr;
	const bool ok = sigs && g_aiOwner != nullptr && g_impThink != nullptr && g_stock != nullptr &&
	                Swap(context, thinkSlot, &think, reinterpret_cast<uint64_t>(&ImpThink)) &&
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
