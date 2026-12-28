// charge_up
#include "common.h"
#include "registry.h"

#include "ai_registry.h"
#include "../item_rules.h"
#include "line_spread.h"
#include "log.h"
#include "../missile_functions.h"
#include "parry_roll.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"
#include "skill_router.h"
#include "../skill_functions.h"
#include "charge_hit.h"

#include <D2RLPlugin/mutations.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <map>
#include <mutex>
#include <span>
#include <utility>

#include <intrin.h>

using namespace pd2r::skills;

namespace {

// Fists of Fire, Cobra Strike, Claws of Thunder, Blades of Ice, Royal Strike (merged ids)
constexpr int32_t FistsOfFire = 259, CobraStrike = 265, ClawsOfThunder = 269, BladesOfIce = 274, RoyalStrike = 280;

constexpr int32_t ProgressiveSteal = 319;  // aurastat1 of Cobra Strike and RakanothStrike (the same id in PD2)

constexpr int32_t ProgressiveToHit = 325;  // aurastat2 of every charge-up skill (the same id in PD2)

constexpr int32_t StatLifeDrain = 60, StatManaDrain = 62;  // lifedrainmindam, manadrainmindam: D2R and PD2

}  // namespace

namespace pd2r::skills {

std::atomic<uint32_t> g_chargeHits {0};


}  // namespace pd2r::skills

namespace {

auto ListStat(uint32_t dataFlag, void* list, int32_t stat) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue)(dataFlag, list,
	                                                                                                   stat, 0);
}

// The skill's charges: aurastat1 on its aurastate list (PD2's 0x1037ddf0), 0 with none.

// The skill's charges: aurastat1 on its aurastate list (PD2's 0x1037ddf0), 0 with none.
auto Charges(uint32_t dataFlag, Unit* unit, const uint8_t* skill) noexcept -> int32_t {
	const int32_t state = At<int16_t>(skill, d2r::rva::SkAuraState), stat = At<int16_t>(skill, d2r::rva::SkAuraStat1);
	void* list = state >= 0 && stat >= 0
	                 ? d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(unit, state)
	                 : nullptr;
	return list != nullptr ? ListStat(dataFlag, list, stat) : 0;
}

// PD2's shared charges (0x1036ee80): the highest charge count over the unit's progressive states, each read as the
// charges of the skill that made the list (stat 350), clamped to 0-3. With `clear`, every progressive list is
// dropped as well (PD2 does that when the count is 3).

// PD2's shared charges (0x1036ee80): the highest charge count over the unit's progressive states, each read as the
// charges of the skill that made the list (stat 350), clamped to 0-3. With `clear`, every progressive list is
// dropped as well (PD2 does that when the count is 3).
auto SharedCharges(uint32_t dataFlag, Unit* unit, bool clear) noexcept -> int32_t {
	using namespace d2r::rva;
	const auto* tables = d2r::Engine<const uint8_t* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(dataFlag);
	if (tables == nullptr) {
		return 0;
	}
	const auto* states = At<const int16_t*>(tables, TablesProgressiveStates);
	const int64_t count = At<int64_t>(tables, TablesProgressiveCount);
	int32_t most = 0;
	for (int64_t i = 0; states != nullptr && i < count; ++i) {
		void* list = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(unit, states[i]);
		if (list == nullptr) {
			continue;
		}
		if (clear) {
			DropStateList(dataFlag, unit, states[i]);
			continue;
		}
		const uint8_t* maker = d2r::api.getSkillRecord(dataFlag, ListStat(dataFlag, list, StatListSkill));
		if (maker != nullptr && At<int16_t>(maker, SkAuraStat1) >= 0) {
			most = std::max(most, ListStat(dataFlag, list, At<int16_t>(maker, SkAuraStat1)));
		}
	}
	return std::clamp(most, 0, 3);
}

// Cobra Strike's steal (PD2 srvdo 170 at its 2nd charge): a 3-frame stat list with lifedrainmindam and
// manadrainmindam = calc1 and damagepercent = calc2. PD2 builds it with list flags 4 and no unit event.

// Cobra Strike's steal (PD2 srvdo 170 at its 2nd charge): a 3-frame stat list with lifedrainmindam and
// manadrainmindam = calc1 and damagepercent = calc2. PD2 builds it with list flags 4 and no unit event.
void AddStealList(Game* game, Unit* unit, const uint8_t* skill, int32_t skillId, int32_t level) noexcept {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const int32_t id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__);
	void* list = d2r::Engine<void* (*)(int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::NewStatList)(
		4, At<int32_t>(game, GameFrame) + 3, At<int32_t>(unit, UnitType), id);
	if (list == nullptr) {
		return;
	}
	const auto setStat = d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat);
	const int32_t steal = d2r::EvalCalc(game, unit, skill, SkCalc1, skillId, level);
	setStat(dataFlag, list, StatLifeDrain, steal, 0);
	setStat(dataFlag, list, StatManaDrain, steal, 0);
	setStat(dataFlag, list, StatDamagePercent, d2r::EvalCalc(game, unit, skill, SkCalc2, skillId, level), 0);
	d2r::Engine<void (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::AttachStatList)(unit, list, 1);
}

using AddChargeFn = int64_t (*)(Game*, Unit*, int32_t, int32_t, int32_t, int32_t) noexcept;

// A counted hit's charge (PD2 srvdo 170, before the hit is applied): srvprgfunc[charges] through the do table (bound
// 191), then the charge packet, which is the release packet.
void FireCharge(Game* game, Unit* unit, Unit* target, const uint8_t* skill, int32_t skillId, int32_t level,
                int32_t charges) noexcept {
	using namespace d2r::rva;
	const int32_t n = std::min(charges, 3);
	const int32_t prg = At<int16_t>(skill, SkSrvPrgFunc1 + (n - 1) * 2);
	const SrvDoFn fn = prg > 0 && prg < SrvDoSlots ? VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable, prg) : nullptr;
	if (fn != nullptr) {
		fn(game, unit, skillId, level);
	}
	// the packet's seed is the unit's next random number, the seed itself left as it was (PD2 and the release)
	const uint32_t* seed = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit);
	uint32_t next[2] = {seed[0], seed[1]};
	d2r::RandomBelow(next, 1);
	using PacketFn = void (*)(Unit*, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t) noexcept;
	d2r::Engine<PacketFn>(d2r::sig::SendChargePacket)(unit, target, skillId, level, static_cast<int32_t>(next[0]), 0, n);
}

// --- The charge-up hit (PD2 srvdo 170's steps 4-6, docs/research/skills/w29-assassin-finishers.md) ---------------------
// D2R's srvdo 34 (0x570a70) rolls the hit, queues it (QueueHit, which fills it), adds one charge when the queued hit has
// bit 0 and applies it. PD2's own copy of that hit decides the charges on the roll and again on the filled hit, and runs
// vanilla's progressive bonuses inside it. No PluginSDK service sees a melee hit between its roll and its queue, so the
// port wraps the queue call of srvdo 34 (QueueHitHook, holy_sword_parry.cpp) and skips srvdo 34's own AddCharge (an
// inline hook on AddCharge, live only for that one call site while SrvDoChargeUp runs).
struct ChargeHit {
	Game* game;
	Unit* unit;
	const uint8_t* skill;
	int32_t skillId, level, state, stat, shared;
	bool owned;  // the queue took this hit: srvdo 34's AddCharge after it is skipped
};
thread_local ChargeHit* t_chargeHit = nullptr;

// srvdo 34's queue, queued-hit read, AddCharge and apply calls (0x570c58 on 93847); calls masked. The return addresses
// of its QueueHit (+5) and AddCharge (+0x41) calls are the only ones the hooks act on.
constexpr const char* ChargeUpBodyPattern =
	"e8 ?? ?? ?? ?? 49 8b d7 49 8b ce e8 ?? ?? ?? ?? 48 85 c0 74 2c f6 40 04 01 74 26 0f bf 47 74 45 8b cd 44 0f bf 97 "
	"a0 00 00 00 45 8b c4 89 44 24 28 49 8b d6 48 8b ce 44 89 54 24 20 e8 ?? ?? ?? ??";
constexpr uint32_t ChargeUpQueueCallAt = 0, ChargeUpAddCallAt = 0x3c;
uint64_t g_queueReturn = 0, g_addReturn = 0;  // absolute addresses

// Vanilla 0x922a0 and 0x91e30 as D2R keeps them, (game, unit, &damage), both a no-op unless the damage has bit 0; D2R
// calls the two around its fill in the release's hits (0x42f040: 0x56d050, WeaponDamage, 0x56cbe0).
// 0x56d050: every progressive list whose maker skill has byte +0x64 = 1 adds its bonus to the hit (0x5734c0).
constexpr const char* ProgressiveDamagePattern =
	"4d 85 c0 0f 84 ?? ?? ?? ?? 41 54 41 56 41 57 48 83 ec 30 41 f6 40 04 01 4d 8b e0 4c 8b fa 4c 8b f1";
// 0x56cbe0: the same lists by byte +0x64 = 2 (the steal), 3 and 4 (elemental, 0x5736a0).
constexpr const char* ProgressiveEffectsPattern =
	"4d 85 c0 0f 84 ?? ?? ?? ?? 53 56 41 55 48 83 ec 60 41 f6 40 04 01 49 8b d8 48 8b f2 4c 8b e9";
using ProgressiveFn = void (*)(Game*, Unit*, uint8_t*) noexcept;
ProgressiveFn g_progressiveDamage = nullptr, g_progressiveEffects = nullptr;

// AddCharge's entry: mov [rsp+0x10],rbx / mov [rsp+0x18],rbp / mov [rsp+0x20],rsi / push rdi
constexpr uint8_t AddChargeEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c,
                                      0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57};
AddChargeFn g_addChargeOriginal = nullptr;
bool g_chargeHitReady = false;  // every part above resolved and both hooks are in

// The damage block's flag that tells QueueHit the hit is filled already (it tests it at 0x44b674 before its fill).
constexpr uint32_t DamageFilled = 2;
using WeaponDamageFn = void (*)(Game*, Unit*, Unit*, uint8_t*, int32_t, uint8_t) noexcept;

auto ChargeUpAddCharge(Game* game, Unit* unit, int32_t skillId, int32_t level, int32_t state, int32_t stat) noexcept
	-> int64_t {
	const ChargeHit* hit = t_chargeHit;
	if (hit != nullptr && hit->owned && hit->game == game && hit->unit == unit &&
	    reinterpret_cast<uint64_t>(_ReturnAddress()) == g_addReturn) {
		return 1;  // the queue already added this hit's charges, or took them back
	}
	return g_addChargeOriginal(game, unit, skillId, level, state, stat);
}

// Why the charge-up hit can't install (null when it can).
auto ChargeHitFault(const D2RL::PluginContext* context) noexcept -> const char* {
	using sigscan::State;
	if (g_queueHitOriginal == nullptr) {
		return "hit queue hook off";
	}
	if (d2r::sig::AddCharge.state != State::Ok || d2r::sig::QueueHit.state != State::Ok ||
	    d2r::sig::QueuedHit.state != State::Ok || d2r::sig::WeaponDamage.state != State::Ok) {
		return "an engine entry did not resolve";
	}
	const uint64_t base = context->exeBase;
	uint64_t body = 0, damage = 0, effects = 0;
	if (sigscan::ScanUnique(base, ChargeUpBodyPattern, 0, &body) != 1 ||
	    sigscan::ScanUnique(base, ProgressiveDamagePattern, 0, &damage) != 1 ||
	    sigscan::ScanUnique(base, ProgressiveEffectsPattern, 0, &effects) != 1) {
		return "signature";
	}
	const auto callTarget = [base](uint64_t at) noexcept {
		int32_t rel = 0;
		std::memcpy(&rel, reinterpret_cast<const void*>(base + at + 1), sizeof(rel));
		return base + at + 5 + static_cast<int64_t>(rel);
	};
	if (callTarget(body + ChargeUpQueueCallAt) != d2r::sig::QueueHit.address ||
	    callTarget(body + ChargeUpAddCallAt) != d2r::sig::AddCharge.address) {
		return "srvdo 34 calls moved";
	}
	g_queueReturn = base + body + ChargeUpQueueCallAt + 5;
	g_addReturn = base + body + ChargeUpAddCallAt + 5;
	g_progressiveDamage = reinterpret_cast<ProgressiveFn>(base + damage);
	g_progressiveEffects = reinterpret_cast<ProgressiveFn>(base + effects);
	if (!context->InstallInlineHook(d2r::sig::AddCharge.rva, AddChargeEntry, sizeof(AddChargeEntry), ChargeUpAddCharge,
	                                &g_addChargeOriginal)) {
		return "AddCharge bytes differ";
	}
	return nullptr;
}

// srvdo 34's to-hit call (0x570c0c on 93847), its result moved into the roll's arguments; calls masked.
constexpr const char* ChargeUpToHitCall =
	"e8 ?? ?? ?? ?? 44 8b c8 c7 44 24 28 00 00 00 00 4d 8b c7 88 5c 24 20 49 8b d6 48 8b ce e8 ?? ?? ?? ?? 66 89 44 24 44";
using ToHitFn = int32_t (*)(Unit*, int32_t, int32_t) noexcept;
uint64_t g_skillToHit = 0;  // D2R's to-hit of a skill (0x339040), set by RedirectCall

// PD2's roll (0x103b2c60) adds the unit's progressive_tohit, which every charge raises by the skill's aurastatcalc2, to
// the skill's to-hit. D2R adds it in its finishing moves (srvdo 52 at 0x56fe4a), not in srvdo 34 or in 0x339040.
auto ChargeUpToHit(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	return reinterpret_cast<ToHitFn>(g_skillToHit)(unit, skillId, level) +
	       d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, ProgressiveToHit, 0);
}

// The character screen's attack rating (0x28d160, skilldesc descatt 1 and 2) adds the same stat for a finishing move only.
// 0x28d243: movzx ecx,[skill+0x24] (flags) / add esi,eax / test [8],cl / je / xor r8d,r8d / mov edx,325 / mov rcx,rbx /
// call UnitStat / test eax,eax / je / add esi,eax / mov [rdi],3 (blue).
constexpr const char* SheetRatingPattern =
	"41 0f b6 4f 24 03 f0 84 0d ?? ?? ?? ?? 74 1c 45 33 c0 ba 45 01 00 00 48 8b cb e8 ?? ?? ?? ?? 85 c0 74 08 03 f0 c7 07 "
	"03 00 00 00";
constexpr uint32_t SheetFlagsAt = 7, SheetStatCallAt = 26;
constexpr size_t SheetFlagsSize = SheetStatCallAt - SheetFlagsAt;
constexpr uint8_t SkillProgressive = 4;  // skills.txt progressive, bit 2 at +0x24 (finishing is bit 3)
// test cl,0x0c / je (to where D2R's goes) / mov r8d,ecx / mov edx,325 / mov rcx,rbx / nop: both kinds of skill, the flags
// in the stat's layer argument
constexpr uint8_t SheetFlagsNew[SheetFlagsSize] = {0xf6, 0xc1, 0x0c, 0x74, 0x1f, 0x44, 0x8b, 0xc1, 0xba, 0x45,
                                                   0x01, 0x00, 0x00, 0x48, 0x8b, 0xcb, 0x0f, 0x1f, 0x00};

// The next hit's progressive_tohit. At 3 charges a charge-up attack starts over (SrvDoChargeUp clears them before the
// roll), so its hit has none; a finishing move uses them.
auto SheetProgressiveToHit(Unit* unit, int32_t stat, int32_t flags) noexcept -> int32_t {
	const int32_t value = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, stat, 0);
	const bool startsOver = value != 0 && (flags & SkillProgressive) != 0 &&
	                        SharedCharges(d2r::api.unitDataFlag(unit), unit, false) == 3;
	return startsOver ? 0 : value;
}

// The call first: with D2R's bytes in front of it, it gets layer 0 and gives D2R's value.
auto PatchSheetRating(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t at = 0, stock = 0;
	if (sigscan::ScanUnique(context->exeBase, SheetRatingPattern, SheetFlagsAt, &at) != 1 ||
	    !RedirectCall(context, SheetRatingPattern, SheetStatCallAt, reinterpret_cast<uint64_t>(&SheetProgressiveToHit), &stock)) {
		return false;
	}
	uint8_t old[SheetFlagsSize];
	std::memcpy(old, reinterpret_cast<const void*>(context->exeBase + at), sizeof(old));
	return context->PatchBytes(at, old, sizeof(old), SheetFlagsNew, sizeof(SheetFlagsNew));
}

// PD2 srvdo 170 (ProjectDiablo.dll 0x103b2c60): a charge-up hit. Shared charges: a count of 3 on any progressive
// state clears them all first. The hit is D2R's charge-up do function (srvdo 34); PD2 calls no hand-alternating 35.
// With the hit hooks in (ChargeHit above), the queue does the rest as PD2 does. Without them, the old path: srvdo 34's
// own AddCharge is the first charge, the count is then topped up to the shared count + 1, the prg function fires after
// the hit is applied and the steal list goes on before the roll; a hit counts on the queued result alone.
// ChargeUpToHit above gives srvdo 34's roll PD2's to-hit on both paths.
auto SrvDoChargeUp(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr) {
		return 0;
	}
	int32_t shared = SharedCharges(dataFlag, unit, false);
	if (shared == 3) {
		SharedCharges(dataFlag, unit, true);
		shared = 0;
	}
	const int32_t state = At<int16_t>(skill, SkAuraState), stat = At<int16_t>(skill, SkAuraStat1);
	const auto vanilla = VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable, d2r::rva::SrvDoChargeUp);
	if (g_chargeHitReady) {
		ChargeHit hit {game, unit, skill, skillId, level, state, stat, shared, false};
		ChargeHit* outer = std::exchange(t_chargeHit, &hit);
		const int64_t ran = vanilla(game, unit, skillId, level);
		t_chargeHit = outer;
		return ran;
	}
	const int32_t before = Charges(dataFlag, unit, skill);
	if (stat == ProgressiveSteal && before <= 1 && shared >= 1) {
		AddStealList(game, unit, skill, skillId, level);
	}
	Unit* target = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::SkillTargetUnit)(game, unit);
	const int64_t ran = vanilla(game, unit, skillId, level);
	int32_t charges = Charges(dataFlag, unit, skill);
	if (charges > before && state >= 0 && stat >= 0) {
		g_chargeHits.fetch_add(1);
		const auto addCharge = d2r::Engine<AddChargeFn>(d2r::sig::AddCharge);
		while (charges <= shared && charges < 3) {
			addCharge(game, unit, skillId, level, state, stat);
			const int32_t now = Charges(dataFlag, unit, skill);
			if (now <= charges) {
				break;  // AddCharge made no list: stop rather than spin
			}
			charges = now;
		}
		FireCharge(game, unit, target, skill, skillId, level, charges);
	}
	return ran;
}

}  // namespace

namespace pd2r::skills {

// QueueHitHook's charge-up part: true when this queue call was srvdo 34's under SrvDoChargeUp and is handled here.
// PD2 (0x103b2c60): a roll that counts (charge_hit.h) adds this skill's charges up to the shared count + 1, the steal
// list at the 2nd; then vanilla 0x922a0, the fill, vanilla 0x91e30 on the first charge, and the queue. The filled hit
// is tested again: if it still counts, the prg function fires and the packet goes, else the added charges are taken back
// (the list dropped at 0; the timer AddCharge reset stays reset, as in PD2).
auto ChargeUpQueueHit(Game* game, Unit* unit, Unit* target, uint8_t* damage, uint8_t srcDam, uint64_t returnAddress)
	noexcept -> bool {
	using namespace d2r::rva;
	namespace ch = pd2::charge_hit;
	ChargeHit* hit = t_chargeHit;
	if (hit == nullptr || returnAddress != g_queueReturn || hit->game != game || hit->unit != unit ||
	    target == nullptr || damage == nullptr) {
		return false;
	}
	hit->owned = true;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint16_t rolled = At<uint16_t>(damage, DamageResult);
	int32_t charges = Charges(dataFlag, unit, hit->skill), added = 0;
	if (ch::Counts(rolled) && hit->state >= 0 && hit->stat >= 0) {
		const auto addCharge = d2r::Engine<AddChargeFn>(d2r::sig::AddCharge);
		for (int32_t n = ch::ChargesToAdd(charges, hit->shared); n > 0; --n) {
			addCharge(game, unit, hit->skillId, hit->level, hit->state, hit->stat);
			const int32_t now = Charges(dataFlag, unit, hit->skill);
			if (now <= charges) {
				break;  // AddCharge made no list: stop rather than spin
			}
			charges = now;
			++added;
			if (hit->stat == ProgressiveSteal && charges == 2) {
				AddStealList(game, unit, hit->skill, hit->skillId, hit->level);
			}
		}
	}
	// D2R's queue fills only a hit that landed (0x44b665); the same test gates the fill and the bonuses here
	if ((rolled & ResultHit) != 0 && (rolled & ResultAvoided) == 0 && (At<uint32_t>(damage, DmgFlags) & DamageFilled) == 0) {
		g_progressiveDamage(game, unit, damage);
		d2r::Engine<WeaponDamageFn>(d2r::sig::WeaponDamage)(game, unit, target, damage, 0, srcDam);
		*reinterpret_cast<uint32_t*>(damage + DmgFlags) |= DamageFilled;
		if (ch::RunsProgressiveEffects(added, charges, hit->stat)) {
			g_progressiveEffects(game, unit, damage);
		}
	}
	g_queueHitOriginal(game, unit, target, damage, srcDam);
	if (added == 0) {
		return true;
	}
	const uint8_t* queued = d2r::Engine<const uint8_t* (*)(Unit*, Unit*) noexcept>(d2r::sig::QueuedHit)(unit, target);
	if (queued != nullptr && ch::Counts(At<uint16_t>(queued, DamageResult))) {
		g_chargeHits.fetch_add(1);
		FireCharge(game, unit, target, hit->skill, hit->skillId, hit->level, charges);
		return true;
	}
	void* list = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(unit, hit->state);
	if (list != nullptr) {
		const int32_t left = ch::TakeBack(ListStat(dataFlag, list, hit->stat), added);
		if (left > 0) {
			d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat)(dataFlag, list,
			                                                                                      hit->stat, left, 0);
		} else {
			DropStateList(dataFlag, unit, hit->state);
		}
	}
	return true;
}

}  // namespace pd2r::skills

namespace {

// The prg functions' charge (PD2 reads it with 0x1037ddf0 and runs only at 1-3) and the missile it picks.
struct ChargeMissile {
	const uint8_t* skill = nullptr;  // null: don't run
	int32_t charge = 0, missile = -1, count = 0;
};


auto ChargeMissileOf(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> ChargeMissile {
	const uint32_t dataFlag = d2r::DataFlag(game);
	ChargeMissile m;
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr) {
		return m;
	}
	m.charge = Charges(dataFlag, unit, skill);
	m.missile = d2r::api.pickSkillMissile(unit, skillId);
	if (m.charge < 1 || m.charge > 3 || !d2r::ValidMissile(dataFlag, m.missile)) {
		return m;
	}
	m.count = d2r::EvalCalc(game, unit, skill, d2r::rva::SkPrgCalc1 + (m.charge - 1) * 4, skillId, level);
	m.skill = skill;
	return m;
}

// PD2's charge spread (0x1037d780): Multiple Shot's line through the target, stepping the other way round, with
// PD2's own handling of a target within 2 subtiles.

constexpr auto ChargeSpread(int32_t ux, int32_t uy, int32_t tx, int32_t ty, int32_t count) noexcept -> Spread {
	int32_t dx = ux - tx, dy = uy - ty, d2 = dx * dx + dy * dy;
	if (d2 < 4) {
		dx *= 4;
		dy = d2;  // sic: PD2 keeps the old length here, not dy * 4
		d2 = d2 * d2 + dx * dx;
	}
	int32_t sx = d2 >= 16 ? dy : 2 * dy, sy = -(d2 >= 16 ? dx : 2 * dx);
	while (sx * sx + sy * sy > 3) {
		sx /= 2;
		sy /= 2;
	}
	return {tx - sx * count / 2, ty - sy * count / 2, sx, sy};
}

static_assert(ChargeSpread(0, 0, 10, 0, 3).x == 10 && ChargeSpread(0, 0, 10, 0, 3).y == -1);  // 3 across the aim

static_assert(ChargeSpread(0, 0, 10, 0, 3).dx == 0 && ChargeSpread(0, 0, 10, 0, 3).dy == 1);

// PD2 srvprg 171 (0x103b30a0), here 184: prgcalc[charge] missiles of the charge's missile from the caster to points
// along ChargeSpread; Cobra Strike's carry the skill's poison (PD2 scales it by its rolled length over ELen, which is
// 1 here as in Poison Dagger).

// PD2 srvprg 171 (0x103b30a0), here 184: prgcalc[charge] missiles of the charge's missile from the caster to points
// along ChargeSpread; Cobra Strike's carry the skill's poison (PD2 scales it by its rolled length over ELen, which is
// 1 here as in Poison Dagger).
auto SrvPrgSpread(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	if (game == nullptr || unit == nullptr) {
		return 0;
	}
	const ChargeMissile m = ChargeMissileOf(game, unit, skillId, level);
	int32_t ux = 0, uy = 0, tx = 0, ty = 0;
	if (m.skill == nullptr || !d2r::UnitXY(unit, &ux, &uy) || d2r::api.skillTargetXY(game, unit, &tx, &ty) == 0) {
		return 0;
	}
	const int32_t poison = skillId == CobraStrike ? SkillPoison(unit, skillId, level) : 0;
	const int32_t count = ClampCount(m.count);
	d2r::MissileParams params =
		SkillMissileParams(unit, MissileFromOrigin | MissileFlag10000, m.missile, ux, uy, skillId, level);  // PD2's 0x10820
	params.activation = 1;  // PD2 sets 1.13c's +0x44 to 1
	Spread s = ChargeSpread(ux, uy, tx, ty, count);
	int32_t created = 0;
	for (int32_t i = 0; i < count; ++i, s.x += s.dx, s.y += s.dy) {
		params.targetX = s.x;
		params.targetY = s.y;
		Unit* missile = d2r::api.createMissile(game, &params);
		if (missile != nullptr) {
			++created;
			if (poison != 0) {
				AddMissilePoison(missile, poison);
			}
		}
	}
	return 1;
}

// PD2 srvprg 172 (0x103b3360), here 185: a ring of prgcalc[charge] (Ring's count) of the charge's missile at the
// target, or at the caster with none; Cobra Strike's carry the skill's poison as in the spread.

// PD2 srvprg 172 (0x103b3360), here 185: a ring of prgcalc[charge] (Ring's count) of the charge's missile at the
// target, or at the caster with none; Cobra Strike's carry the skill's poison as in the spread.
auto SrvPrgRing(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	if (game == nullptr || unit == nullptr) {
		return 0;
	}
	const ChargeMissile m = ChargeMissileOf(game, unit, skillId, level);
	Unit* target = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::SkillTargetUnit)(game, unit);
	int32_t x = 0, y = 0;
	if (m.skill == nullptr || !d2r::UnitXY(target != nullptr ? target : unit, &x, &y)) {
		return 0;
	}
	const int32_t poison = skillId == CobraStrike ? SkillPoison(unit, skillId, level) : 0;
	d2r::MissileParams params =
		SkillMissileParams(unit, MissileAtXY | MissileAimOffset, m.missile, x, y, skillId, level);  // PD2's 3
	const int32_t created = Ring(m.count, [&](int32_t dx, int32_t dy) {
		params.targetX = dx;
		params.targetY = dy;
		Unit* missile = d2r::api.createMissile(game, &params);
		if (missile != nullptr && poison != 0) {
			AddMissilePoison(missile, poison);
		}
		return missile != nullptr;
	});
	return 1;
}

// PD2 srvprg 39 (0x103aee00), here 186: vanilla srvdo 38, then 39 (Fists of Fire's first charge runs both of
// vanilla's later fire charges); D2R's 38 and 39 are taken to match 1.13c's.

// PD2 srvprg 39 (0x103aee00), here 186: vanilla srvdo 38, then 39 (Fists of Fire's first charge runs both of
// vanilla's later fire charges); D2R's 38 and 39 are taken to match 1.13c's.
auto SrvPrgFire(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	if (game == nullptr || unit == nullptr) {
		return 0;
	}
	const uint8_t* skill = d2r::api.getSkillRecord(d2r::DataFlag(game), skillId);
	const int32_t charge = skill != nullptr ? Charges(d2r::DataFlag(game), unit, skill) : 0;
	if (charge < 1 || charge > 3) {
		return 0;  // PD2's 0x1037ddf0 rule, as in ChargeMissileOf
	}
	const int64_t first = VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable, d2r::rva::SrvDoFireCharge1)(game, unit, skillId, level);
	const int64_t second = VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable, d2r::rva::SrvDoFireCharge2)(game, unit, skillId, level);
	return 1;
}

// PD2 srvprg 139 (0x103b0cf0), here 181: D2R's cold missile (srvdo 139, 0x585440) with the charge's missile, where
// D2R's takes srvmissilea: one missile thrown at the skill's point, with the aim offset D2R's 139 sets.

// PD2 srvprg 139 (0x103b0cf0), here 181: D2R's cold missile (srvdo 139, 0x585440) with the charge's missile, where
// D2R's takes srvmissilea: one missile thrown at the skill's point, with the aim offset D2R's 139 sets.
auto SrvPrgCold(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	if (game == nullptr || unit == nullptr) {
		return 0;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	const int32_t missile = d2r::api.pickSkillMissile(unit, skillId);
	const int32_t charge = skill != nullptr ? Charges(dataFlag, unit, skill) : 0;
	if (charge < 1 || charge > 3 || missile <= 0 || !d2r::ValidMissile(dataFlag, missile)) {
		return 0;
	}
	int32_t tx = 0, ty = 0, ux = 0, uy = 0;
	if (d2r::api.skillTargetXY(game, unit, &tx, &ty) == 0 || !d2r::UnitXY(unit, &ux, &uy)) {
		return 0;
	}
	d2r::api.setUnitSkillFlag(unit, 1);
	using ThrowFn = Unit* (*)(Game*, int32_t, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t,
	                          int32_t) noexcept;
	const int32_t key = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitStateKey)(unit);
	Unit* thrown = d2r::Engine<ThrowFn>(d2r::sig::ThrowSkillMissile)(game, missile, unit, skillId, level, key, 0, 0, 0, 0, 0);
	if (thrown == nullptr) {
		return 0;
	}
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileBounces)(thrown, uy - ty);
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileTargetDx)(thrown, tx - ux);
	return 1;
}

// --- The finishers' client prg functions (PD2 cltprg 106 -> 127, 107 -> 128; docs/research/skills/w30-assassin-finishers.md)
// D2R's charge/release packet handler (0x216380) sets the list's charge before each cltprgfunc call, as 1.13c's does.

// The charge, the client missile PD2's 1.13c pick (D2Client 0x40550) gives it (cltmissilea/b/c for 1/2/3) and
// cltcalc[charge]; PD2's client prg functions run only at 1-3, as the server ones do.

// The charge, the client missile PD2's 1.13c pick (D2Client 0x40550) gives it (cltmissilea/b/c for 1/2/3) and
// cltcalc[charge]; PD2's client prg functions run only at 1-3, as the server ones do.
auto ClientChargeMissileOf(Unit* unit, int32_t skillId, int32_t level) noexcept -> ChargeMissile {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::api.unitDataFlag(unit);
	ChargeMissile m;
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	m.charge = skill != nullptr ? Charges(dataFlag, unit, skill) : 0;
	if (m.charge < 1 || m.charge > 3) {
		return m;
	}
	m.missile = At<int16_t>(skill, SkCltMissileA + (m.charge - 1) * 2);
	if (!d2r::ValidMissile(dataFlag, m.missile)) {
		return m;
	}
	m.count = d2r::api.evalSkillCalc(dataFlag, unit, At<int32_t>(skill, SkCltCalc1 + (m.charge - 1) * 4), skillId,
	                                 level);
	m.skill = skill;
	return m;
}

// PD2 cltprg 106 (0x103ab920), here 127: the client half of srvprg 184, cltcalc[charge] of the charge's client
// missile from the caster along ChargeSpread to the skill's target unit (else its target point).

// PD2 cltprg 106 (0x103ab920), here 127: the client half of srvprg 184, cltcalc[charge] of the charge's client
// missile from the caster along ChargeSpread to the skill's target unit (else its target point).
auto CltPrgSpread(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	using namespace d2r::rva;
	if (unit == nullptr) {
		return 0;
	}
	const ChargeMissile m = ClientChargeMissileOf(unit, skillId, level);
	Unit* target = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::ClientSkillTargetUnit)(unit);
	int32_t ux = 0, uy = 0, tx = 0, ty = 0;
	const bool aimed = target != nullptr ? d2r::UnitXY(target, &tx, &ty)
	                                     : d2r::api.clientSkillTargetXY(unit, &tx, &ty) != 0;
	if (m.skill == nullptr || !aimed || !d2r::UnitXY(unit, &ux, &uy)) {
		return 0;
	}
	const int32_t count = ClampCount(m.count);  // PD2's do-while makes one at 0 or less
	d2r::MissileParams params =
		SkillMissileParams(unit, MissileFromOrigin | MissileFlag10000, m.missile, ux, uy, skillId, level);
	params.activation = 1;
	Spread s = ChargeSpread(ux, uy, tx, ty, count);
	int32_t created = 0;
	for (int32_t i = 0; i < count; ++i, s.x += s.dx, s.y += s.dy) {
		params.targetX = s.x;
		params.targetY = s.y;
		created += d2r::api.clientCreateMissile(&params, 0) != nullptr ? 1 : 0;
	}
	return 1;
}

// PD2 cltprg 107 (0x103aba80), here 128: the client half of srvprg 185, PD2's client ring (0x1036d370) of
// cltcalc[charge] of the charge's client missile at the skill's target unit, or at the caster with none.

// PD2 cltprg 107 (0x103aba80), here 128: the client half of srvprg 185, PD2's client ring (0x1036d370) of
// cltcalc[charge] of the charge's client missile at the skill's target unit, or at the caster with none.
auto CltPrgRing(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	using namespace d2r::rva;
	if (unit == nullptr) {
		return 0;
	}
	const ChargeMissile m = ClientChargeMissileOf(unit, skillId, level);
	Unit* target = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::ClientSkillTargetUnit)(unit);
	int32_t x = 0, y = 0;
	if (m.skill == nullptr || !d2r::UnitXY(target != nullptr ? target : unit, &x, &y)) {
		return 0;
	}
	d2r::MissileParams params = SkillMissileParams(unit, MissileAtXY | MissileAimOffset, m.missile, x, y, skillId, level);
	const int32_t created = Ring(m.count, [&](int32_t dx, int32_t dy) {
		params.targetX = dx;
		params.targetY = dy;
		return d2r::api.clientCreateMissile(&params, 0) != nullptr;
	});
	return 1;
}

// --- Firestorm and the wall makers (PD2 srvdofunc 166 -> router 190, cltdofunc 119) ------------------------------
// Read from ProjectDiablo.dll: srvdo 166 at 0x103b29d0, cltdo 119 at 0x103acb70, their maker callback 0x1036f220
// (docs/research/skills/druid-w22.md). calc1 makers of srvmissilea (the client reads it too), all from the caster to the
// target, each with the maker callback; D2R's Firestorm (srvdo 117) sends its first maker without it and DiabWall's
// (srvdo 102) skips the path one time in five.

}  // namespace

// The charge-up hit's hooks (ChargeHit): after InstallSmite, whose QueueHitHook carries the queue part. Off, the charge-ups
// keep the old path (SrvDoChargeUp).
auto InstallChargeHit(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* fault = ChargeHitFault(context);
	g_chargeHitReady = fault == nullptr;
	const bool toHit = d2r::sig::UnitStat.state == sigscan::State::Ok &&
	                   RedirectCall(context, ChargeUpToHitCall, 0, reinterpret_cast<uint64_t>(&ChargeUpToHit), &g_skillToHit);
	const bool sheet = toHit && PatchSheetRating(context);  // the sheet shows what the roll uses
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; charge-up hit%s%s%s%s%s", fault != nullptr ? " FAILED (" : "",
		              fault != nullptr ? fault : "", fault != nullptr ? ")" : "", toHit ? "" : ", its to-hit FAILED",
		              sheet ? "" : ", its character screen rating FAILED");
	}
	return g_chargeHitReady && toHit && sheet;
}

PD2R_RULE(InstallChargeHit, 520)

PD2R_SLOT(32, SrvDo, 184, static_cast<SrvDoFn>(SrvPrgSpread), "charge spread")
PD2R_SLOT(33, SrvDo, 185, static_cast<SrvDoFn>(SrvPrgRing), "charge ring")
PD2R_SLOT(34, SrvDo, 186, static_cast<SrvDoFn>(SrvPrgFire), "charge fire")
PD2R_SLOT(35, SrvDo, 181, static_cast<SrvDoFn>(SrvPrgCold), "charge cold")
PD2R_SLOT(44, CltDo, 127, static_cast<CltDoFn>(CltPrgSpread), "charge spread")
PD2R_SLOT(45, CltDo, 128, static_cast<CltDoFn>(CltPrgRing), "charge ring")
PD2R_ROUTE(34, TigerStrike, SrvDoChargeUp)
PD2R_ROUTE(35, FistsOfFire, SrvDoChargeUp)
PD2R_ROUTE(36, CobraStrike, SrvDoChargeUp)
PD2R_ROUTE(37, ClawsOfThunder, SrvDoChargeUp)
PD2R_ROUTE(38, BladesOfIce, SrvDoChargeUp)
PD2R_ROUTE(39, RoyalStrike, SrvDoChargeUp)
PD2R_ROUTE(40, RakanothStrike, SrvDoChargeUp)
