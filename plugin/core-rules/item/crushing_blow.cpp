// Crushing blow, open wounds and deep wounds (IR3): PD2's hit events in place of D2R's.
// Moved verbatim from item_rules.cpp (#2198).
#include "shared.h"
#include "dps_credit_v1.h"
#include "kill_owner.h"
#include "boss_sets.h"

#include <vector>

namespace itemrules {

// --- Crushing blow (IR3): PD2's blow (event 16, 0x103469a0) in place of D2R's CrushingBlowApply ---
constexpr uint32_t StatDamageResist = 36;
constexpr uint32_t StatPlayerCount = 100;   // monster_playercount
constexpr uint32_t StatCbEfficiency = 394;  // item_crushingblow_efficiency (PD2's 268)
constexpr int32_t OverlayCrushingBlow = 147;  // PD2's 0x93

std::atomic<uint32_t> g_blows {0};

// --- PD2's damage meter (#3386): credits go to the DPS Counter companion's service ---
// Leased on first use: the companion may load after core-rules, or not at all.
const D2RL::PluginContext* g_dpsContext = nullptr;
D2RL::PluginCommunication::ServiceLease<pd2r::dps::CreditServiceV1> g_dpsLease;
uint32_t g_dpsMisses = 0;  // server thread only

auto DpsCredit() noexcept -> const pd2r::dps::CreditServiceV1* {
	// shortcut: without the companion it asks again every 64th credit, not on each; fine at proc rates
	if (!g_dpsLease && g_dpsContext != nullptr && g_dpsMisses++ % 64 == 0) {
		const D2RL::PluginCommunicationService* communication = nullptr;
		if (g_dpsContext->QueryService(&communication) == D2RL::ServiceQueryResult::Success &&
		    D2RL::HasPluginCommunicationServiceField(communication, D2RL::PluginCommunicationServiceRequiredSize)) {
			D2RL::PluginCommunication::Acquire(g_dpsContext, communication, pd2r::dps::CreditProvider, pd2r::dps::CreditName,
			                                   pd2r::dps::CreditVersion, sizeof(pd2r::dps::CreditServiceV1), &g_dpsLease);
		}
	}
	return g_dpsLease.Get();
}

// Credits `life` to player unit `player`'s meter; the companion keeps only its own machine's player.
auto CreditPlayer(Unit* player, int32_t life) noexcept -> void {
	const pd2r::dps::CreditServiceV1* service = life > 0 ? DpsCredit() : nullptr;
	if (service != nullptr && service->credit != nullptr) {
		const auto id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(player, __FILE__, __LINE__);
		service->credit(static_cast<uint32_t>(id), life);
	}
}

// PD2 credits a blow from event 16 itself (0x10346d59): to the player the attacker resolves to through its owner walk
// (0x10374a60, here pd2::lan::PlayerOwner), so a hireling's or a summon's blow counts for its player. Monster targets
// only, as the counter's own hits.
auto CreditBlow(Game* game, Unit* unit, Unit* target, double blow, int32_t lifeAfter) noexcept -> void {
	using namespace d2r::rva;
	const int32_t credit = pd2r::dps::CrushingBlowCredit(blow, lifeAfter);
	if (credit <= 0 || At<int32_t>(target, UnitType) != 1) {
		return;
	}
	const auto id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__);
	const D2RL::Lifecycle::UnitIdentity attacker {static_cast<D2RL::Lifecycle::UnitType>(At<int32_t>(unit, UnitType)),
	                                              static_cast<uint32_t>(id), 0, 0};
	if (Unit* player = pd2::lan::PlayerOwner(game, attacker)) {
		CreditPlayer(player, credit);
	}
}

// PD2's divisor: 10 on a player or hireling; on a prime evil (monstats flag) 30 when it is a map boss (installed
// 0x10371300, PD2.gpr 0x10371290: common/boss_sets.h), else 70 + 10 per missing life percent
// (1.13c's D2Common #11027 is the life percent); 8 on others; a monster then adds its player count's life bonus / 50.
auto BlowDivisor(Game* game, Unit* target) noexcept -> double {
	using namespace d2r::rva;
	const int32_t type = At<int32_t>(target, UnitType);
	if (type == 0) {
		return 10.0;
	}
	if (type != 1) {
		return 8.0;
	}
	const int32_t classId = At<int32_t>(target, UnitClassId);
	for (int32_t hireling : HirelingClasses) {
		if (classId == hireling) {
			return 10.0;
		}
	}
	double divisor = 8.0;
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(d2r::DataFlag(game), classId);
	if (record != nullptr && (At<uint32_t>(record, MonFlags) & MonPrimeEvil) != 0) {
		const int32_t maxLife = Stat(target, StatMaxLife) >> 8;
		const int32_t lifePercent = maxLife != 0 ? (Stat(target, StatLife) >> 8) * 100 / maxLife : 0;
		divisor = native_area::PrimeEvilBlowDivisor(classId, lifePercent);
	}
	const int32_t players = std::max(Stat(target, StatPlayerCount), 1);
	const int32_t bonus = players < 9 ? (players > 1 ? (players - 1) * 70 : 0) : (players - 2) * 50;  // D2Game 0xaf5f0 as PD2 patches it (#2025)
	return divisor + bonus / 50.0;
}


// PD2's effectiveness: 1, plus Smite's calc4 / 100 while the unit's current skill is Smite, at the unit skill's hard
// points (1.13c's skill +0x28)
auto BlowEffectiveness(Game* game, Unit* unit) noexcept -> double {
	using namespace d2r::rva;
	void* current = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit);
	if (current == nullptr ||
	    d2r::Engine<int32_t (*)(const void*, const char*, int32_t) noexcept>(d2r::sig::UnitSkillId)(current, __FILE__, __LINE__) !=
	        SkillSmite) {
		return 1.0;
	}
	const uint8_t* record = d2r::api.getSkillRecord(d2r::DataFlag(game), SkillSmite);
	const int32_t level = d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(unit, current, 0);
	return record != nullptr ? 1.0 + d2r::EvalCalc(game, unit, record, SkCalc4, SkillSmite, level) / 100.0 : 1.0;
}

// PD2's blow: life / (divisor / (efficiency / 100 + effectiveness)) (divisor x1.5 for a missile), efficiency =
// item_crushingblow_efficiency + its per-hand sum (Two Hand Mastery's 2han layer), less the target's damageresist
// percent, nothing at 100 or more; then the kill flag and the overlay. D2R's event 16 and Smite's roll
// (skill_functions.cpp) both call it.
auto BlowAmount(Game* game, Unit* unit, Unit* target, bool missile, double life) noexcept -> double {
	const int32_t resist = Stat(target, StatDamageResist);
	const double divisor = BlowDivisor(game, target) * (missile ? 1.5 : 1.0);
	const int32_t efficiency = Stat(unit, StatCbEfficiency) + HandStatSum(unit, StatCbEfficiency);
	const double blow = life / (divisor / (efficiency / 100.0 + BlowEffectiveness(game, unit)));
	return blow - static_cast<int32_t>(static_cast<int64_t>(static_cast<int32_t>(blow)) * resist / 100);  // 0x1037c4c0
}

// The loader's crushing blow event (CombatService, #2695): the loader keeps the roll, the life write, the kill flag and
// the overlay; the amount is PD2's. It runs for the loader's own roll (Smite's); the hit roll is HitEvent's below.
// Gap: the loader's chance, not PD2's item_crushingblow plus per-hand sum, rolls the blow.
void BlowListener(const D2RL::PluginContext*, D2RL::Combat::CrushingBlowEvent* event, void*) noexcept {
	auto* game = static_cast<Game*>(event->game);
	auto* unit = static_cast<Unit*>(event->attackerUnit);
	auto* target = static_cast<Unit*>(event->targetUnit);
	if (game == nullptr || unit == nullptr || target == nullptr) {
		return;
	}
	const double life = event->life;
	const double blow = Stat(target, StatDamageResist) >= 100 ? 0.0 : BlowAmount(game, unit, target, event->ranged != 0, life);
	event->damage = static_cast<int32_t>(std::clamp(blow, 0.0, life));
	++g_blows;
}

// The SDK writes life after the listener chain. Observe the requested amount
// at the lowest priority rather than crediting BlowListener's own proposal.
void ObserveBlowCredit(const D2RL::PluginContext*, D2RL::Combat::CrushingBlowEvent* event, void*) noexcept {
	if (!event || event->structSize < D2RL::Combat::CrushingBlowEventSize || !event->game ||
	    !event->attackerUnit || !event->targetUnit || event->damage <= 0 || event->life <= event->damage) return;
	CreditBlow(static_cast<Game*>(event->game), static_cast<Unit*>(event->attackerUnit),
	           static_cast<Unit*>(event->targetUnit), event->damage, event->life - event->damage);
}

auto InstallCrushingBlowListener(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::CombatService* combat = nullptr;
	D2RL::Combat::ListenerHandle handle = D2RL::Combat::InvalidHandle;
	const D2RL::Combat::CrushingBlowListener listener {.structSize = D2RL::Combat::CrushingBlowListenerSize, .callback = BlowListener};
	const D2RL::Combat::CrushingBlowListener credit {
		.structSize = D2RL::Combat::CrushingBlowListenerSize, .priority = INT32_MIN, .callback = ObserveBlowCredit};
	if (context->QueryService(&combat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(combat, D2RL::CombatServiceRequiredSize) ||
	    combat->registerCrushingBlowListener(context, &listener, &handle) != D2RL::Combat::Result::Success) return false;
	return combat->registerCrushingBlowListener(context, &credit, &handle) == D2RL::Combat::Result::Success;
}

auto CrushingBlow(Game* game, Unit* unit, Unit* target, d2r::CrushingBlowArgs* args) noexcept -> int32_t {
	using namespace d2r::rva;
	if (game == nullptr || unit == nullptr || target == nullptr || args == nullptr) {
		return 0;
	}
	if (Stat(target, StatDamageResist) >= 100) {
		return 0;
	}
	const double life = static_cast<uint32_t>(Stat(target, StatLife));
	const double blow = BlowAmount(game, unit, target, args->missile != 0, life);
	const int32_t after = std::max(static_cast<int32_t>(life - blow), 0);
	d2r::Engine<void (*)(Unit*, uint32_t, int32_t, uint32_t) noexcept>(d2r::sig::SetUnitStat)(target, StatLife, after, 0);
	if (after < 1 && args->damage != nullptr) {
		*reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(args->damage) + DamageResult) |= 2;  // killed
	}
	CreditBlow(game, unit, target, blow, Stat(target, StatLife));
	if (blow > 0) {
		d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetOverlay)(target, OverlayCrushingBlow, 0);
	}
	const uint32_t n = ++g_blows;
	return 1;
}

// PD2's event 16 roll on a hit: item_crushingblow plus its per-hand sum, % 100 on the unit's seed. D2R would roll it
// from the item's event node (itemeventfunc 16), but that node runs D2RCore's own copy of the event table: D2R's blow
// (a quarter of a monster's life, less its damage resist), never D2R's event 16 or CrushingBlowApply's slot (seen in
// game, #446). core-rules hides those nodes from D2RCore's event dispatch for the call (no SDK service reaches it) and
// rolls PD2's blow itself after it.
// Smite rolls its own (skill_functions.cpp, srvdo 150) with calc3 added, so a Smite hit gets no second roll. The hits of
// its splash do not come from srvdo 150: they roll here, with Smite's chance, as PD2's event 16 does on every splash hit.
constexpr uint32_t StatCrushingBlow = 136;
constexpr int32_t EventMeleeDamage = 5, EventMissileDamage = 6;
constexpr int MaxHiddenNodes = 16;  // a unit wears 12 items; more only guards a corrupt chain
constexpr uint16_t NoEvent = 0xffff;  // no event raises it

std::atomic<uint32_t> g_blowRolls {0};

// D2R's unit-stat event function (93847: 0x44d570; game, event, attacker, target, damage), which HitEvents (0x44ce80)
// calls for events 5 and 6 and which reaches D2RCore's dispatcher through the 0x5881e0 thunk and its slot. Taken from
// the two call sites' own rel32 (below), not a fixed address.
using HitEventFn = int32_t (*)(Game*, int32_t, Unit*, Unit*, void*) noexcept;
HitEventFn g_hitEventOriginal = nullptr;

// PD2's open wounds (below): item_openwounds and map_mon_openwounds nodes are hidden the same way
constexpr uint32_t StatOpenWounds = 135;     // item_openwounds
constexpr uint32_t StatMapOpenWounds = 460;  // map_mon_openwounds (PD2 407), the same event
auto OpenWounds(Game* game, Unit* unit, Unit* target, uint32_t stat) noexcept -> void;
constexpr uint32_t NoMissileProcs = 0x80;
constexpr int32_t MultipleShotSkill = 12;
thread_local void* t_filteredMissileDamage = nullptr;

using MissileHitEventsFn = void (*)(Game*, Unit*, Unit*, int32_t, void*) noexcept;
uint64_t g_missileHitEventsAddress = 0;

auto MultipleShotHitEvents(Game* game, Unit* attacker, Unit* target, int32_t isMissile, void* damage) noexcept -> void {
	using namespace d2r::rva;
	auto original = reinterpret_cast<MissileHitEventsFn>(g_missileHitEventsAddress);
	Unit* missile = SacrificeKillMissile();  // this direct collision path already tracks its current missile
	if (isMissile == 0 || damage == nullptr || missile == nullptr ||
	    (At<uint32_t>(damage, 0) & NoMissileProcs) == 0 ||
	    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileSkill)(missile) != MultipleShotSkill) {
		original(game, attacker, target, isMissile, damage);
		return;
	}
	void* const outer = t_filteredMissileDamage;
	t_filteredMissileDamage = damage;
	auto& flags = *static_cast<uint32_t*>(damage);
	flags &= ~NoMissileProcs;  // let the native attacker branch reach HitEvent, which immediately restores the flag
	original(game, attacker, target, isMissile, damage);
	flags |= NoMissileProcs;  // misses can skip the attacker branch
	t_filteredMissileDamage = outer;
}
thread_local int32_t t_hiddenEvent = -1;  // the event whose nodes an outer HitEvent on this thread has hidden

// Called in place of D2R's unit-stat event function at HitEvents' two calls that raise events 5 and 6 (relayed by
// PatchHitEvents). Not the dispatch slot: Cast Triggers requires D2RCore's own dispatcher there (#385).
auto HitEvent(Game* game, int32_t event, Unit* unit, Unit* target, void* damage) noexcept -> int32_t {
	using namespace d2r::rva;
	if ((event != EventMeleeDamage && event != EventMissileDamage) || game == nullptr || unit == nullptr ||
	    target == nullptr || damage == nullptr) {
		return g_hitEventOriginal(game, event, unit, target, damage);
	}
	d2r::EventNodeRef hidden[MaxHiddenNodes];
	uint32_t woundStats[MaxHiddenNodes];
	int count = 0, wounds = 0;
	for (auto* node = At<uint8_t*>(unit, UnitEventNodes);
	     node != nullptr && count < MaxHiddenNodes && wounds < MaxHiddenNodes; node = At<uint8_t*>(node, EventNodeNext)) {
		const uint16_t nodeEvent = At<uint16_t>(node, EventNodeEvent);
		const auto stat = static_cast<uint32_t>(At<int32_t>(node, EventNodeStat));
		const bool wound = stat == StatOpenWounds || stat == StatMapOpenWounds;
		// A hit inside the outer dispatch (a splash item event hitting more units) finds the nodes the outer call hid;
		// PD2 runs open wounds on those hits too
		if (nodeEvent == NoEvent && wound && t_hiddenEvent == event) {
			woundStats[wounds++] = stat;
			continue;
		}
		if (nodeEvent != event) {
			continue;
		}
		if (stat == StatCrushingBlow || wound) {
			*reinterpret_cast<uint16_t*>(node + EventNodeEvent) = NoEvent;
			hidden[count++] = d2r::RefEventNode(node);
			if (stat != StatCrushingBlow) {
				woundStats[wounds++] = stat;
			}
		}
	}
	const int32_t outerHidden = t_hiddenEvent;
	if (count != 0) {
		t_hiddenEvent = event;
	}
	// PD2's event 6 permits only event functions 9, 15, 16 and 19 for the flagged hit.
	// OW and CB are already handled by this wrapper; native Blind and Slow keep their existing paths.
	std::vector<d2r::EventNodeRef> disallowed;
	const bool filtered = event == EventMissileDamage && damage == t_filteredMissileDamage &&
	                      (At<uint32_t>(damage, 0) & NoMissileProcs) == 0;
	if (filtered) {
		*static_cast<uint32_t*>(damage) |= NoMissileProcs;
		d2r::ForEachEventNode(unit, [&](uint8_t* node) noexcept {
			if (At<uint16_t>(node, EventNodeEvent) != event) {
				return true;
			}
			const auto stat = At<int32_t>(node, EventNodeStat);
			if (stat == 113 || stat == 150) {  // item_stupidity (Blind), item_slow
				return true;
			}
			disallowed.push_back(d2r::RefEventNode(node));
			*reinterpret_cast<uint16_t*>(node + EventNodeEvent) = NoEvent;
			return true;
		});
	}
	SlowNodes slow;  // PD2's slow skips prime evils (#2004, skill/slow_prime_evil.cpp)
	SlowPrimeEvilBegin(game, event, unit, target, slow);
	const int32_t result = g_hitEventOriginal(game, event, unit, target, damage);
	// Inside the hidden-node window, so the splashed units get open wounds as a plain splash's do
	if (event == EventMeleeDamage) {
		SpinSplashes(game, event, unit, target, static_cast<const uint8_t*>(damage));
	}
	SlowPrimeEvilEnd(slow);
	for (const auto& node : disallowed) {
		d2r::RestoreEventNode(unit, node, NoEvent, static_cast<uint16_t>(event));
	}
	t_hiddenEvent = outerHidden;
	for (int i = 0; i < count; ++i) {
		d2r::RestoreEventNode(unit, hidden[i], NoEvent, static_cast<uint16_t>(event));
	}
	for (int i = 0; i < wounds; ++i) {
		if (d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(target) == 0) {
			OpenWounds(game, unit, target, woundStats[i]);
		}
	}
	int32_t chance = Stat(unit, StatCrushingBlow) + HandStatSum(unit, StatCrushingBlow);
	const bool splash = pd2r::skills::t_splashing;
	if ((chance <= 0 && !splash) || d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(target) != 0) {
		return result;
	}
	void* current = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit);
	if (current != nullptr &&
	    d2r::Engine<int32_t (*)(const void*, const char*, int32_t) noexcept>(d2r::sig::UnitSkillId)(current, __FILE__, __LINE__) ==
	        SkillSmite) {
		if (!splash) {
			return result;  // srvdo 150 has rolled this hit
		}
		const int32_t level = d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(unit, current, 1);
		chance = pd2r::skills::SmiteBlowChance(game, unit, level);
	}
	if (chance <= 0) {
		return result;
	}
	const int32_t roll = static_cast<int32_t>(d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit), 100));
	++g_blowRolls;
	if (roll < chance) {
		d2r::CrushingBlowArgs args {damage, {4, 10, 10}, static_cast<uint8_t>(event == EventMissileDamage ? 1 : 0)};
		CrushingBlow(game, unit, target, &args);
	}
	return result;
}

// HitEvents' two calls to the event function, found by their argument set-up (event 6 missile, event 5 melee; 93847:
// 0x44cfc5 and 0x44cfe4), each followed by `E8 rel32`.
sigscan::Entry HitMissileCall {"HitEventMissile", "hitevent", sigscan::Kind::Code, 0, 0,
                               "4c 8b ce 48 89 7c 24 20 4d 8b c6 ba 06 00 00 00 49 8b cf e8 ?? ?? ?? ??"};
sigscan::Entry HitMeleeCall {"HitEventMelee", "hitevent", sigscan::Kind::Code, 0, 0,
                             "4c 8b ce 48 89 7c 24 20 4d 8b c6 ba 05 00 00 00 49 8b cf e8 ?? ?? ?? ??"};
sigscan::Entry* const HitOwn[] = {&HitMissileCall, &HitMeleeCall};
constexpr int HitCallAt = 19;  // the E8 inside the match

// A 14-byte `jmp [rip+0]; &HitEvent` within +-2 GB of the image: a rel32 call reaches it, which the SDK's
// PatchCallRel32 cannot target (plugin memory). No SDK service covers unit events (#385), so the two calls are
// rewritten with the MutationService's byte patch (PatchBytes), as Cast Triggers does for its own relays.
auto AllocateRelay(uint64_t image) noexcept -> uint8_t* {
	// From the far ends of the window, so the near range stays free for other plugins' relays (Cast Triggers'
	// allocation failed intermittently when this took a block next to the image).
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	const uint64_t step = info.dwAllocationGranularity;
	const uint64_t reach = 0x70000000ull;
	const uint64_t low = image > reach ? image - reach : step;
	for (uint64_t at = (low + step - 1) & ~(step - 1); at < image; at += step) {
		if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
			return static_cast<uint8_t*>(p);
		}
	}
	for (uint64_t at = (image + reach) & ~(step - 1); at > image; at -= step) {
		if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
			return static_cast<uint8_t*>(p);
		}
	}
	return nullptr;
}

// Both calls or neither: one MutationService transaction checks and writes both, and restores both on a failure.
auto PatchHitEvents(const D2RL::PluginContext* context) noexcept -> bool {
	sigscan::Resolve(HitOwn, std::size(HitOwn), context->exeBase, nullptr, 0);
	if (HitMissileCall.state != sigscan::State::Ok || HitMeleeCall.state != sigscan::State::Ok) {
		return false;
	}
	const uint64_t sites[2] = {HitMissileCall.address + HitCallAt, HitMeleeCall.address + HitCallAt};
	uint8_t stock[2][5];
	uint64_t target[2];
	for (int i = 0; i < 2; ++i) {
		std::memcpy(stock[i], reinterpret_cast<const void*>(sites[i]), 5);
		int32_t rel;
		std::memcpy(&rel, stock[i] + 1, 4);
		target[i] = sites[i] + 5 + static_cast<int64_t>(rel);
	}
	if (target[0] != target[1]) {
		return false;
	}
	const D2RL::MutationService* mutations = nullptr;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize)) {
		return false;
	}
	uint8_t* relay = AllocateRelay(context->exeBase);
	if (relay == nullptr) {
		return false;
	}
	const uint64_t entry = reinterpret_cast<uint64_t>(&HitEvent);
	const uint8_t jump[6] = {0xff, 0x25, 0, 0, 0, 0};
	std::memcpy(relay, jump, sizeof(jump));
	std::memcpy(relay + sizeof(jump), &entry, 8);
	DWORD old;
	uint8_t call[2][5] = {{0xe8}, {0xe8}};
	bool ok = VirtualProtect(relay, 0x1000, PAGE_EXECUTE_READ, &old) != 0;
	for (int i = 0; ok && i < 2; ++i) {
		const int64_t rel = static_cast<int64_t>(reinterpret_cast<uint64_t>(relay)) - static_cast<int64_t>(sites[i] + 5);
		const int32_t rel32 = static_cast<int32_t>(rel);
		ok = rel == rel32;
		std::memcpy(call[i] + 1, &rel32, 4);
	}
	D2RL::Mutations::TransactionHandle transaction = 0;
	ok = ok && mutations->beginTransaction(context, &transaction) == D2RL::Mutations::Result::Success;
	if (!ok) {
		VirtualFree(relay, 0, MEM_RELEASE);
		return false;
	}
	g_hitEventOriginal = reinterpret_cast<HitEventFn>(target[0]);  // before any call can reach HitEvent
	D2RL::Mutations::CommitResult result{.structSize = D2RL::Mutations::CommitResultSize};
	for (int i = 0; ok && i < 2; ++i) {
		const D2RL::Mutations::BytePatchRequest patch{.structSize = D2RL::Mutations::BytePatchRequestSize,
		                                              .rva = sites[i] - context->exeBase,
		                                              .expected = stock[i],
		                                              .expectedSize = 5,
		                                              .bytes = call[i],
		                                              .size = 5};
		D2RL::Mutations::OperationHandle operation = 0;
		ok = mutations->stageBytePatch(context, transaction, &patch, &operation) == D2RL::Mutations::Result::Success;
	}
	const bool staged = ok;
	if (!ok || mutations->commit(context, transaction, &result) != D2RL::Mutations::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		// A failed commit that did not restore the stock bytes may leave a call aimed at the relay: keep the page then.
		if (!staged || D2RL::Mutations::HasFlag(result.flags, D2RL::Mutations::CommitFlags::OriginalStateRestored)) {
			VirtualFree(relay, 0, MEM_RELEASE);
		}
		return false;
	}
	return true;
}

// --- Open wounds (IR3): PD2's event 15 (0x103463f0) in place of D2R's ----------------------------------------------
constexpr uint32_t StatLevel = 12;
constexpr uint32_t StatHpRegen = 74;
constexpr uint32_t StatOpenWoundsStack = 373;  // openwounds_stack (PD2 189)
constexpr uint32_t StatDeepWounds = 554;       // deep_wounds (PD2 501)
constexpr uint32_t StatPhysPierce = 366;       // passive_dmg_pierce, the stat D2R's hits read (PD2 425; #3610)
constexpr int32_t StateOpenWounds = 62;
constexpr int32_t StateDeepWounds = 271;  // the Barbarian's Deep Wounds passive (PD2 225)
constexpr int32_t BloodGolem = 290;
constexpr int32_t OpenWoundsFrames = 125;  // D2R's 200
constexpr int32_t MaxWoundStacks = 3;
constexpr int32_t PlayerWoundPercent[] = {8, 6, 4};  // on a player, by difficulty (doubles 0x1044fbc0 / b8 / a8)

std::atomic<uint32_t> g_wounds {0};
// `core-rules wounds trace on`: one log line per open wounds hit and list end (a test aid, off by default, #3366)
std::atomic<bool> g_woundsTrace {false};
constexpr int32_t StateResistAll = 8;

// PD2's 0x1037c4c0 with 100: value * percent / 100 in doubles, truncated, saturated at INT32_MAX
auto Percent(int32_t value, double percent) noexcept -> int32_t {
	const double v = static_cast<double>(value) * percent / 100.0;
	return v > 2147483647.0 ? 2147483647 : static_cast<int32_t>(v);
}

// 1.13c D2Game 0xac940 with PD2's slopes {9, 18, 27, 36, 45}, plus 40: D2R's own level table (0x584170) is the same
auto WoundsByLevel(int32_t level) noexcept -> int32_t {
	constexpr int32_t s[] = {9, 18, 27, 36, 45};
	int32_t v = 0;
	if (level >= 2) {
		if (level > 60) {
			v = (s[1] + s[2] + s[3]) * 15 + (level - 60) * s[4] + s[0] * 14;
		} else if (level > 45) {
			v = (s[1] + s[2]) * 15 + (level - 45) * s[3] + s[0] * 14;
		} else if (level > 30) {
			v = (level - 30) * s[2] + s[1] * 15 + s[0] * 14;
		} else if (level < 16) {
			v = (level - 1) * s[0];
		} else {
			v = (level - 15) * s[1] + s[0] * 14;
		}
	}
	return v + 40;
}

// PD2's 0x103749f0 (unit, 1) is a player: the monster's owner, or its owner's owner, is a player (a summon, a
// hireling, a summon's own minion)
auto OwnedByPlayer(Game* game, Unit* unit) noexcept -> bool {
	using namespace d2r::rva;
	for (int depth = 0; depth < 2 && unit != nullptr && At<int32_t>(unit, UnitType) == 1; ++depth) {
		const int32_t type = At<int32_t>(unit, UnitOwnerType);
		const uint32_t id = At<uint32_t>(unit, UnitOwnerId);
		if (id == 0 || id == UINT32_MAX) {
			return false;
		}
		if (type == 0) {
			return true;
		}
		unit = type == 1 ? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 1, id) : nullptr;
	}
	return false;
}

// --- Open wounds per attacker (#3366) ---
// PD2 finds the target's open wounds list from this attacker (0x102fc880 (target, 62, attacker)), so each attacker has
// its own list, stacks and timer, and the lists' hpregen adds up. D2R's NewStateList keeps one list per state: it
// refreshes or replaces the first list UnitStateList finds. A list keeps its owner (NewStatList's unit type and id, list
// +0x8 / +0xc), so the other attackers' lists are hidden from that search for the one call (their state field set to 0,
// as curses.cpp hides curse flags), and NewStateList then sees only this attacker's list. Each list keeps its own
// expiry event (type 12 at its frame).
constexpr int ListOwnerType = 0x8, ListOwnerId = 0xc, ListState = 0x20, ListExpire = 0x24;  // expire: float frame
constexpr int ListOwnerSecond = 0x98;  // UnitStateList's second chain (D2R 0x2f5940 walks +0x90, then +0x98)
constexpr int MaxWoundLists = 64;      // other attackers' lists hidden at once, far above any real attacker count
constexpr int MaxUnitLists = 4096;     // a bound on the walk over all of a unit's stat lists

// D2R's default expiry callback of NewStateList (0x436240): ends the state (bit and clients). The free calls it as
// (dataFlag, unit, state, list) after the list is off the unit, so `list` is only compared, never read.
sigscan::Entry WoundsEndDefault {"StateListExpiredDefault", "crushing_blow", sigscan::Kind::Code, 0, 0,
                                 "48 89 5c 24 08 57 48 83 ec 20 48 8b ca 41 8b f8 48 8b da e8 ?? ?? ?? ?? 48 8b c8 44 8b cf 41 "
                                 "b8 01 00 00 00 48 8b d3 e8 ?? ?? ?? ?? 48 8b cb e8 ?? ?? ?? ?? 85 c0 74 0e 8b d7 48 8b cb e8 "
                                 "?? ?? ?? ?? 85 c0 75 4b"};

// Calls fn(list) for each of the unit's stat lists of the state; fn returns false to stop
template <typename Fn>
void ForEachStateList(Unit* unit, int32_t state, Fn&& fn) noexcept {
	using namespace d2r::rva;
	const uint8_t* owner = At<const uint8_t*>(unit, UnitListOwner);
	if (owner == nullptr || At<int32_t>(owner, ListOwnerMark) >= 0) {
		return;
	}
	int guard = 0;
	for (const int chain : {ListOwnerFirst, ListOwnerSecond}) {
		for (uint8_t* list = At<uint8_t*>(owner, chain); list != nullptr && guard < MaxUnitLists;
		     list = At<uint8_t*>(list, ListNext), ++guard) {
			if (At<int32_t>(list, ListState) == state && !fn(list)) {
				return;
			}
		}
	}
}

auto ApplyOwnWounds(Game* game, Unit* unit, Unit* target, int32_t damage, int32_t* stacks, uint32_t* refreshLeft) noexcept
	-> void*;

// One attacker's open wounds list ended: the state stays while another attacker's list is still on the unit
void WoundsEnded(uintptr_t dataFlag, Unit* unit, int32_t state, void* list) noexcept {
	bool other = false;
	ForEachStateList(unit, state, [&](uint8_t* l) {
		other = l != list;
		return !other;
	});
	if (g_woundsTrace.load(std::memory_order_relaxed)) {
		plog::Info("wounds trace: a list ended on unit id %d, state %s",
		           d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__),
		           other ? "kept (another attacker's list runs)" : "ended");
	}
	if (!other) {
		d2r::Engine<void (*)(uintptr_t, Unit*, int32_t, void*) noexcept>(WoundsEndDefault)(dataFlag, unit, state, list);
	}
}

// PD2's list step (event 15, step 7) on one unit: below 3 stacks the hit adds to the old list's damage and a stack; at 3
// it only refreshes the time. `damage` is the hit's (the list holds it negative); returns the list, `stacks` the count,
// `refreshLeft` the frames a list already at 3 stacks had left (NoRefresh when the hit stacked or made a new list).
// Only this attacker's list counts: the others are hidden for the call (above).
constexpr uint32_t NoRefresh = UINT32_MAX;
auto ApplyWounds(Game* game, Unit* unit, Unit* target, int32_t damage, int32_t* stacks, uint32_t* refreshLeft) noexcept
	-> void* {
	using namespace d2r::rva;
	const int32_t type = At<int32_t>(unit, UnitType);
	const int32_t id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__);
	uint8_t* hidden[MaxWoundLists];
	int hiddenCount = 0;
	ForEachStateList(target, StateOpenWounds, [&](uint8_t* list) {
		if (At<int32_t>(list, ListOwnerType) != type || At<int32_t>(list, ListOwnerId) != id) {
			hidden[hiddenCount++] = list;
		}
		return hiddenCount < MaxWoundLists;
	});
	for (int i = 0; i < hiddenCount; ++i) {
		*reinterpret_cast<int32_t*>(hidden[i] + ListState) = 0;
	}
	void* list = ApplyOwnWounds(game, unit, target, damage, stacks, refreshLeft);
	for (int i = 0; i < hiddenCount; ++i) {
		*reinterpret_cast<int32_t*>(hidden[i] + ListState) = StateOpenWounds;
	}
	if (g_woundsTrace.load(std::memory_order_relaxed)) {
		const uint32_t dataFlag = d2r::DataFlag(game);
		const auto listStat = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
		int32_t lists = 0, total = 0;
		ForEachStateList(target, StateOpenWounds, [&](uint8_t* l) {
			++lists;
			total -= listStat(dataFlag, l, StatHpRegen, 0);
			return true;
		});
		const int32_t targetId =
			d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(target, __FILE__, __LINE__);
		plog::Info("wounds trace: frame %d, unit type %d id %d on unit id %d: stack %d, own %d/256 per frame, ends frame %d; "
		           "target: %d lists, %d/256 per frame",
		           At<int32_t>(game, GameFrame), type, id, targetId, *stacks,
		           list != nullptr ? -listStat(dataFlag, list, StatHpRegen, 0) : 0,
		           list != nullptr ? static_cast<int32_t>(At<float>(static_cast<uint8_t*>(list), ListExpire)) : 0, lists, total);
	}
	return list;
}

auto ApplyOwnWounds(Game* game, Unit* unit, Unit* target, int32_t damage, int32_t* stacks, uint32_t* refreshLeft) noexcept
	-> void* {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto listStat = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
	const auto setStat = d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat);
	void* old = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(target, StateOpenWounds);
	*stacks = 1;
	*refreshLeft = NoRefresh;
	if (old != nullptr) {
		*stacks = listStat(dataFlag, old, StatOpenWoundsStack, 0);
		if (*stacks >= MaxWoundStacks) {  // PD2 reads the end before the refresh, unsigned (an ended list: huge)
			*refreshLeft = static_cast<uint32_t>(static_cast<int32_t>(At<float>(static_cast<uint8_t*>(old), ListExpire)) -
			                                     At<int32_t>(game, GameFrame));
		} else {
			++*stacks;
			damage -= listStat(dataFlag, old, StatHpRegen, 0);  // the older damage, negative
			setStat(dataFlag, old, StatHpRegen, -damage, 0);
		}
	}
	d2r::StateListRequest request {unit, target, 0, 1, OpenWoundsFrames, static_cast<int32_t>(StatHpRegen), -damage,
	                               StateOpenWounds,
	                               WoundsEndDefault.state == sigscan::State::Ok ? reinterpret_cast<void (*)()>(&WoundsEnded)
	                                                                            : nullptr};
	void* list = d2r::Engine<void* (*)(d2r::StateListRequest*) noexcept>(d2r::sig::NewStateList)(&request);
	if (list != nullptr) {
		setStat(dataFlag, list, StatOpenWoundsStack, *stacks, 0);
	}
	return list;
}

// PD2 credits its meter from event 15 itself (0x1034681b: the attacker must be a player, no owner walk). The counter
// shows damage to monsters only, so a hostile player target credits nothing here either.
auto CreditWounds(Unit* unit, Unit* target, int32_t damage, uint32_t refreshLeft) noexcept -> void {
	using namespace d2r::rva;
	if (At<int32_t>(unit, UnitType) != 0 || At<int32_t>(target, UnitType) != 1) {
		return;
	}
	CreditPlayer(unit, pd2r::dps::OpenWoundsCredit(damage, refreshLeft != NoRefresh, refreshLeft, Stat(target, StatLife)));
}

// PD2's open wounds on a hit, one roll per event node of the stat (PD2's dispatcher runs each node):
// - chance: the node's stat on the attacker, % 100 on its seed;
// - damage per frame (1/256 life): the level table + 5 x deep_wounds. On a player, the level part times 8 / 6 / 4%
//   by difficulty; deep_wounds the same (half again from a Blood Golem), the Deep Wounds passive's part a third of
//   that;
// - less the target's damageresist after the attacker's passive_dmg_pierce (a negative result counts half; 100 or
//   more ignores the pierce): a player loses at most 50%. A monster a player owns takes a quarter;
// - on one of Rathma's clones with both boss slots set, the damage is halved and the other clone,
//   unless it is dying or dead or has resistall (state 8), gets the same half on its own list (#645; the lookup is common/rathma_pair.h,
//   shared with core-events' rathma_life.cpp);
// - hpregen on the target's open wounds list (125 frames). Below 3 stacks the hit adds to the list's damage and a
//   stack; at 3 it only refreshes the time (NewStateList keeps an older list of the same skill and level).
// - one list per attacker (PD2's 0x102fc880, #3366): each attacker's stacks and timer are its own, and the lists add up.
// - PD2's damage meter (#3386): a player attacker's hit credits its own meter once (the DPS Counter companion's
//   service), PD2's amount (dps_credit_v1.h); a pet's or hireling's open wounds credit nothing, as in PD2.
// Not ported: no damage to a player inside PD2's PvP maps, cut (not in the merged data).
auto OpenWounds(Game* game, Unit* unit, Unit* target, uint32_t stat) noexcept -> void {
	using namespace d2r::rva;
	const int32_t chance = Stat(unit, stat);
	if (chance <= 0) {
		return;
	}
	const int32_t roll = static_cast<int32_t>(d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit), 100));
	if (roll >= chance) {
		return;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto listStat = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
	const auto stateList = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList);
	const bool player = At<int32_t>(target, UnitType) == 0;
	int32_t base = WoundsByLevel(std::max(Stat(unit, StatLevel), 1));
	int32_t deep = Stat(unit, StatDeepWounds);
	if (player) {
		const uint8_t difficulty = std::min<uint8_t>(At<uint8_t>(game, GameDifficulty), 2);
		const double percent = PlayerWoundPercent[difficulty];
		base = Percent(base, percent);
		const double deepPercent =
			At<int32_t>(unit, UnitType) == 1 && At<int32_t>(unit, UnitClassId) == BloodGolem ? percent * 0.5 : percent;
		void* passive = stateList(unit, StateDeepWounds);
		const int32_t fromPassive = passive != nullptr ? listStat(dataFlag, passive, StatDeepWounds, 0) : 0;
		deep = passive != nullptr ? Percent(deep - fromPassive, deepPercent) + Percent(fromPassive, deepPercent / 3.0)
		                          : Percent(deep, deepPercent);
	}
	int32_t damage = base + deep * 5;
	const int32_t resist = Stat(target, StatDamageResist);
	int32_t r = resist < 100 ? resist - Stat(unit, StatPhysPierce) : 100;
	if (r < 0) {
		r /= 2;
	}
	damage = player && r > 50 ? Percent(damage, 50.0) : Percent(damage, 100.0 - r);
	if (!player && OwnedByPlayer(game, target)) {
		damage /= 4;
	}
	Unit* other = pd2::rathma::Other(game, target);
	if (other != nullptr) {
		damage = pd2::rathma::Half(damage);
	}
	int32_t stacks = 0;
	uint32_t refreshLeft = NoRefresh;
	ApplyWounds(game, unit, target, damage, &stacks, &refreshLeft);
	CreditWounds(unit, target, damage, refreshLeft);
	if (other != nullptr) {
		const int32_t mode = At<int32_t>(other, UnitMode);
		const bool otherList = mode != 0 && mode != 12 &&
			d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(other, StateResistAll) == 0;
		int32_t otherStacks = 0;
		uint32_t otherLeft = NoRefresh;
		if (otherList) {
			ApplyWounds(game, unit, other, damage, &otherStacks, &otherLeft);  // PD2 credits only the first clone
		}
	}
	++g_wounds;
}

}  // namespace itemrules

void SetWoundsTrace(bool on) noexcept {
	itemrules::g_woundsTrace.store(on, std::memory_order_relaxed);
}

// Item rules (item/registry.h): the order numbers keep InstallItemRules' earlier call order.
static void InstallItemCrushingBlowRoll(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	itemrules::g_dpsContext = context;
	const bool blowRoll = PatchHitEvents(context);
	// Only the direct missile damage path passes this call. Leave the global HitEvents gate intact.
	const bool multiShot = blowRoll && RedirectCall(context,
		"f6 43 04 01 74 ?? 41 b9 01 00 00 00 48 89 5c 24 20 4d 8b c7 48 8b d6 49 8b ce e8 ?? ?? ?? ?? 4c 8b cb",
		26, reinterpret_cast<uint64_t>(&MultipleShotHitEvents), &g_missileHitEventsAddress);
	rule(multiShot, "multiple shot outer effects", " FAILED (hit event signature or relay)");
	// Without it the lists end with NewStateList's own callback: the state bit may end before another attacker's list
	sigscan::Entry* const woundsEnd[] = {&itemrules::WoundsEndDefault};
	sigscan::Resolve(woundsEnd, std::size(woundsEnd), context->exeBase, nullptr, 0);
	plog::Info("open wounds: state kept while another attacker's list runs %s",
	           itemrules::WoundsEndDefault.state == sigscan::State::Ok ? "on" : "FAILED (signature)");
	rule(blowRoll, "crushing blow roll", " FAILED (call sites)");
	plog::Info("slow: skip prime evils %s", blowRoll ? "on" : "FAILED");  // rides on the HitEvent relay
}
PD2R_ITEM_RULE(InstallItemCrushingBlowRoll, 40)

static void InstallItemCrushingBlowRow(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	rule(InstallCrushingBlowListener(context), "crushing blow row", " FAILED (combat service)");
}
PD2R_ITEM_RULE(InstallItemCrushingBlowRow, 60)
