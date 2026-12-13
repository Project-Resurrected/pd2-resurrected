// PD2's Megademon think (ProjectDiablo.dll 0x10357710, monai row 89; #1871) for megademonboss, Lieutenant of Sin, the
// boss of Cartographer's m06. It acts only when the monster's monstats aip7(H) is not 0 (1.13c record +0x7e; PD2 reads
// the Hell column whatever the difficulty) and counts down two cooldown stats, one step per think:
//   mon_cooldown1 < 1: cast Skill2 (Sk2mode) at the tick's target, at (0, 0), set it to aip7(H), end the think;
//   else take 1 off; mon_cooldown2 < 1: cast Skill3 (Sk3mode) the same way, set it to aip8(H) (+0x84), end the think;
//   else take 1 off and run the row's own Megademon think (1.13c D2Game +0x18ce0).
// No PluginSDK service runs code on a monster's AI tick, so the think registers on row 89 through ai_registry (one
// table write); every other Megademon keeps D2R's think. D2R's think is found by a signature of its own.
//
// The map bosses' AIs (#2364, recovered from old core-maps map_boss_ai.cpp, d50c5ecd^): PD2's AIs for three map bosses (ProjectDiablo.dll; its AI table writer 0x10361150, #624). Each casts the skill whose
// missile spawns its adds through core-rules' summon-on-hit (shit 6):
//
// - leoricMapBoss (0x1035da60, monai 114 ReanimatedHorde): when stat 446 (mon_cooldown1) has run out, Skill1
//   (LeoricSummonNova) at the target, and the timer becomes 15-24 thinks. Else it counts down; then, on one roll r of
//   100: r < 20 and no Bone Armor state: Skill3 (Bone Armor) at himself; r < 60: past 15 subtiles Skill4 (Joust) at
//   the target, else r < 30 within 10 subtiles Skill2 (MonCharge) at the target's spot after a delay of 30, else in
//   melee range Skill5 (MonSmite). Otherwise a swing in melee range, or a walk at the target and a delay of the Hell
//   aidel.
// - siegebeastMapBoss (0x1035f820, monai 115 SiegeBeast): on r < 50 with stat 446 run out, Skill2
//   (SiegeBeastClusterbomb) at the target, 446 = 4 + r % 3 and 447 = 30 + 10 x (r % 3). Else 446 counts down; while
//   447 runs, r < 447 casts Skill4 (SiegeBeastBuffNova) and clears it, or it drops by 10 (to 0 below 15). Then r < 30
//   within 15 subtiles Skill3 (SiegeBeastFireNova); r < 60 in melee range a swing; r < 50 Skill1 (SiegeBeastOrb); else
//   a walk at the target and a delay of the Hell aidel.
// - SharpToothBoss (0x1035dca0's branch for 0x451, monai 120 Overseer, beside Lucion's): without the armageddon state,
//   Skill1 (SharptoothArmageddon) at the target. Else r < 30, or r < 60 past 15 subtiles: Skill2; r < 70: Skill3 (both
//   SharptoothChainPoison); else a walk to a random spot 5 subtiles off (1.13c D2Game 0xf29b0).
//
// - westmarchMapBoss, Urzael (0x10358110's branch for hcIdx 0x3e4, monai 141 BaalMinion; #3080; urzael_rules.h): below
//   76% life (D2Common 11027), stat 446 at 0: Skill3 (BruteVigor) at the target and 446 = 1; then for up to 9 thinks
//   446 counts up and he walks at the target, or, in melee range, casts Skill4 (BruteShockWave), waits the Hell aidel
//   and sets 446 = 10. Otherwise: past 34 subtiles a walk at the target; else r <= aip6(H) Skill1 (BruteFireSlam),
//   r <= aip6(H) + aip7(H) Skill2 (BruteMoltenBoulder), else a walk at the target. Every walk is 0x103186b0 (D2Game
//   0xf2540, mode 2, 1 step) with no delay. D2R's BaalMinion think (0x5c7750) rolls aip1/aip2, both blank on his row,
//   so he idled. Every other BaalMinion (Belial, the blood golem, ...) keeps D2R's think.
// With no target each runs its row's D2R think, as PD2 runs 1.13c's (Urzael aside: see ThinkUrzael). Iskatu (monai 53 Summoner) needs no port: PD2's
// Summoner AI (0x10358510) has no branch for him and runs 1.13c's Summoner think (D2Game 0x85780), and D2R's
// (0x5b4d50) is the same think: both cast Skill5 (IskatuBlizzard) on the aip1 and aip2 rolls.
//
// Native table writes through ai_registry: no SDK service runs monster AI (ai_hooks.cpp). D2R's thinks of rows 114
// and 115 and its walk are found by signatures of their own.
#include "megademon_ai.h"

#include "urzael_rules.h"

#include "ai_hooks.h"
#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <atomic>
#include <cstdio>
#include <iterator>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t MegademonBoss = 763;  // monstats `megademonboss` (PD2 746)
constexpr int32_t MegademonRow = 89;    // monai.txt `Megademon`
constexpr int32_t Cooldown1 = 499, Cooldown2 = 500;  // mon_cooldown1, mon_cooldown2 (PD2 446, 447)
// aip6(H) to aip8(H) in D2R's record: the aip list is int16 (aip1, aip1(N), aip1(H), aip2, ...)
constexpr int Aip6Hell = d2r::rva::MonAiParams + 2 * (3 * 5 + 2), Aip7Hell = d2r::rva::MonAiParams + 2 * (3 * 6 + 2),
              Aip8Hell = d2r::rva::MonAiParams + 2 * (3 * 7 + 2);

// 93847: 0x5c04f0, monai row 89's think, read from the AI table
sigscan::Entry AiMegademon {"AiMegademon", "ai", sigscan::Kind::Code, 0, 0,
                            "48 89 5c 24 08 55 56 57 41 54 41 55 41 56 41 57 48 83 ec 40 41 8b 40 20 48 8b f1 45 8b 60 24 "
                            "48 8b ca 4d 8b 78 10 49 8b d8 48 8b fa 89 84 24 98 00 00 00 e8 ?? ?? ?? ?? 48 8b 6b 28 4c 8b f0"};

std::atomic<uint32_t> g_casts {0};

// Merged monstats ids (PD2 998, 1000, 1105)
constexpr int32_t Leoric = 1015, SiegeBeast = 1017, Sharptooth = 1122;
constexpr int32_t ReanimatedHordeRow = 114, SiegeBeastRow = 115, OverseerRow = 120;  // monai.txt
// 93847: 0x5c2f50 and 0x5c31a0, the thinks of rows 114 and 115, read from the AI table
sigscan::Entry AiReanimatedHorde {"AiReanimatedHorde", "ai", sigscan::Kind::Code, 0, 0,
                                  "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 ec 40 45 8b "
                                  "68 20 4c 8b f1 41 8b 78 24 48 8b ca 4d 8b 78 10 49 8b d8 48 8b f2 e8 ?? ?? ?? ?? 48 8b 6b 28"};
sigscan::Entry AiSiegeBeast {"AiSiegeBeast", "ai", sigscan::Kind::Code, 0, 0,
                             "48 89 5c 24 20 55 56 57 41 54 41 55 41 56 41 57 48 81 ec d0 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 "
                             "c4 48 89 84 24 c0 00 00 00 41 8b 40 20 48 8b e9 4d 8b 78 10 48 8b ca 89 44 24 44 49 8b d8"};
constexpr int32_t StatCooldown1 = 499, StatCooldown2 = 500;  // mon_cooldown1/2 (PD2 446/447)
constexpr int32_t StateBoneArmor = 14, StateArmageddon = 145;
constexpr int32_t ModeA1 = 4;
constexpr int32_t Hell = 2;
// 1.13c D2Game 0xf2540 / D2R 0x4a8a10 through its wrapper (93847 0x4a8850): (game, unit, x, y), a walk to the point
sigscan::Entry AiWalkTo {"AiWalkTo", "ai", sigscan::Kind::Code, 0, 0,
                         "48 83 ec 48 33 c0 66 89 44 24 38 c6 44 24 30 01 44 89 4c 24 28 44 89 44 24 20 44 8d 48 02 45 33 "
                         "c0 e8 ?? ?? ?? ?? 48 83 c4 48 c3"};

// Merged monstats westmarchMapBoss (PD2 996, hcIdx 0x3e4), Urzael, the Shadows of Westmarch boss
constexpr int32_t Urzael = 1013;
constexpr int32_t BaalMinionRow = 141;  // monai.txt
// 93847 and 3.4: 0x5c7750, monai row 141's think, read from the AI table
sigscan::Entry AiBaalMinion {"AiBaalMinion", "ai", sigscan::Kind::Code, 0, 0,
                             "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 57 41 56 41 57 48 83 ec 40 45 8b 70 24 48 8b f1 "
                             "49 8b 68 10 48 8b ca 45 0f b6 78 38 49 8b d8 48 8b fa e8 ?? ?? ?? ?? 48 8b 5b 28"};
constexpr int32_t StatLife = 6, StatMaxLife = 7;

std::atomic<uint32_t> g_thinks {0};
std::atomic<uint32_t> g_summons {0};
std::atomic<uint32_t> g_bossCasts {0};
std::atomic<uint32_t> g_vanilla {0};

struct Tick {
	Game* game;
	Unit* unit;
	const uint8_t* rec;
	Unit* target;
	int32_t distance;
	bool melee;
};

// PD2 0x1036f320: a roll on the unit's seed
auto Rand(Unit* unit, uint32_t n) noexcept -> int32_t {
	return static_cast<int32_t>(
		d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit), n));
}
auto Stat(Unit* unit, int32_t stat) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, stat, 0);
}
auto SetStat(Unit* unit, int32_t stat, int32_t value) noexcept -> void {
	d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(unit, stat, value, 0);
}
auto HasState(Unit* unit, int32_t state) noexcept -> bool {
	return d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(unit, state) != 0;
}

// PD2 0x103a1880: (skill, target, x, y, mode) of monstats Skill<slot>. `summon` marks the cast that spawns adds.
auto Cast(const Tick& t, int slot, Unit* target, int32_t x = 0, int32_t y = 0, bool summon = false) noexcept -> void {
	using namespace d2r::rva;
	const int32_t skill = At<int16_t>(t.rec, MonSkills + 2 * (slot - 1));
	const int32_t mode = At<uint8_t>(t.rec, MonSkillModes + slot - 1);
	if (skill < 0 || mode == 0) {  // an empty Skill<slot> (#3117): mode 0 is DT, which killed Leoric
		// no mode starts, so the delay is what brings the next think (without it he stood frozen)
		d2r::Engine<void (*)(Game*, Unit*, int32_t) noexcept>(d2r::sig::AiSetDelay)(
			t.game, t.unit, At<uint8_t>(t.rec, d2r::rva::MonAiDel + Hell));
		return;
	}
	d2r::Engine<int32_t (*)(Game*, Unit*, uint8_t, int32_t, Unit*, int32_t, int32_t, uint8_t) noexcept>(
		d2r::sig::AiUseSkill)(t.game, t.unit, static_cast<uint8_t>(mode), skill, target, x, y, 0);
	++(summon ? g_summons : g_bossCasts);  // counters only (the status command): no per-cast log line
}
// PD2 0x103a1910
auto Delay(const Tick& t, int32_t frames) noexcept -> void {
	d2r::Engine<void (*)(Game*, Unit*, int32_t) noexcept>(d2r::sig::AiSetDelay)(t.game, t.unit, frames);
}
// PD2 0x10356ea0
auto Swing(const Tick& t) noexcept -> void {
	d2r::Engine<void (*)(Game*, Unit*, int32_t, Unit*) noexcept>(d2r::sig::AiAttack)(t.game, t.unit, ModeA1, t.target);
}
// PD2 0x103186a0 (1.13c D2Game 0xf2540 with mode 2 at the target), then 0x103a1910 with the Hell aidel (PD2 reads
// monstats +0x51 whatever the difficulty)
auto ApproachAndWait(const Tick& t) noexcept -> void {
	d2r::Engine<void (*)(Game*, Unit*, Unit*, int32_t) noexcept>(d2r::sig::AiApproach)(t.game, t.unit, t.target, 0);
	Delay(t, At<uint8_t>(t.rec, d2r::rva::MonAiDel + Hell));
}

void ThinkLeoric(const Tick& t) noexcept {
	const int32_t r = Rand(t.unit, 100);
	const int32_t cd = Stat(t.unit, StatCooldown1);
	if (cd < 1) {
		SetStat(t.unit, StatCooldown1, r % 10 + 15);
		Cast(t, 1, t.target, 0, 0, true);
		return;
	}
	SetStat(t.unit, StatCooldown1, cd - 1);
	if (r < 60) {
		if (r < 20 && !HasState(t.unit, StateBoneArmor)) {
			Cast(t, 3, t.unit);
			return;
		}
		if (t.distance > 15) {
			Cast(t, 4, t.target);
			return;
		}
		if (r < 30 && t.distance < 10) {
			int32_t x = 0, y = 0;
			d2r::UnitXY(t.target, &x, &y);
			Delay(t, 30);
			Cast(t, 2, nullptr, x, y);
			return;
		}
		if (t.melee) {
			Cast(t, 5, t.target);
			return;
		}
	}
	t.melee ? Swing(t) : ApproachAndWait(t);
}

void ThinkSiegeBeast(const Tick& t) noexcept {
	const int32_t r = Rand(t.unit, 100);
	const int32_t cd1 = Stat(t.unit, StatCooldown1);
	int32_t cd2 = Stat(t.unit, StatCooldown2);
	if (cd1 < 1 && r < 50) {
		SetStat(t.unit, StatCooldown1, r % 3 + 4);
		SetStat(t.unit, StatCooldown2, (r % 3 * 5 + 15) * 2);
		Cast(t, 2, t.target, 0, 0, true);
		return;
	}
	if (cd1 > 0) {
		SetStat(t.unit, StatCooldown1, cd1 - 1);
	}
	if (cd2 > 0) {
		if (r < cd2) {
			SetStat(t.unit, StatCooldown2, 0);
			Cast(t, 4, t.target);
			return;
		}
		SetStat(t.unit, StatCooldown2, cd2 < 15 ? 0 : cd2 - 10);
	}
	if (r < 60) {
		if (r < 30 && t.distance < 15) {
			Cast(t, 3, t.target);
			return;
		}
		if (t.melee) {
			Swing(t);
			return;
		}
	}
	if (r < 50) {
		Cast(t, 1, t.target);
		return;
	}
	ApproachAndWait(t);
}

// 1.13c D2Game 0xf29b0 with range 5 (PD2 0x103a18b0(5, ...)): one axis `range`, the other a roll below it, each with
// a random sign, from the unit's spot; then a walk there
auto Wander(const Tick& t, int32_t range) noexcept -> void {
	int32_t x = 0, y = 0;
	if (!d2r::UnitXY(t.unit, &x, &y)) {
		return;
	}
	int32_t dx = range, dy = range;
	(Rand(t.unit, 2) != 0 ? dy : dx) = Rand(t.unit, static_cast<uint32_t>(range));
	dx = Rand(t.unit, 2) != 0 ? -dx : dx;
	dy = Rand(t.unit, 2) != 0 ? -dy : dy;
	d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(AiWalkTo)(t.game, t.unit, x + dx, y + dy);
}

void ThinkSharptooth(const Tick& t) noexcept {
	if (!HasState(t.unit, StateArmageddon)) {
		Cast(t, 1, t.target, 0, 0, true);
		return;
	}
	const int32_t r = Rand(t.unit, 100);
	if ((r < 60 && t.distance > 15) || r < 30) {
		Cast(t, 2, t.target);
		return;
	}
	if (r < 70) {
		Cast(t, 3, t.target);
		return;
	}
	Wander(t, 5);
}

// D2Common 11027 (PD2 0x1030dd70): life * 100 / max life, both in whole points
auto LifePercent(Unit* unit) noexcept -> int32_t {
	const int32_t max = Stat(unit, StatMaxLife) >> 8;
	return max != 0 ? (Stat(unit, StatLife) >> 8) * 100 / max : 0;
}

// PD2 0x10358110's Urzael branch. PD2 casts and walks at the tick's target even when there is none; here, with no
// target, Skill3 (BruteVigor, a buff on himself) goes at himself and the rest idle him for the Hell aidel instead of a
// walk at (0, 0) or a cast at nothing.
void ThinkUrzael(Game* game, Unit* unit, uint8_t* tick) noexcept {
	using namespace d2r::rva;
	const auto* rec = tick != nullptr ? At<const uint8_t*>(tick, AiTickMonStats) : nullptr;
	if (rec == nullptr) {
		++g_vanilla;
		ai_registry::Vanilla(BaalMinionRow)(game, unit, tick);
		return;
	}
	++g_thinks;
	const Tick t {game, unit, rec, At<Unit*>(tick, AiTickTarget), At<int32_t>(tick, AiTickDistance),
	              At<int32_t>(tick, AiTickInMelee) != 0};
	const int32_t cd = Stat(unit, StatCooldown1);
	using pd2::urzael::Act;
	const pd2::urzael::Step s = pd2::urzael::Decide(LifePercent(unit), cd, t.target != nullptr, t.melee, t.distance,
	                                                At<uint16_t>(rec, Aip6Hell), At<uint16_t>(rec, Aip7Hell), [&] { return Rand(unit, 100); });
	if (s.cooldown != cd) {
		SetStat(unit, StatCooldown1, s.cooldown);
	}
	if (s.act == Act::Skill3) {
		Cast(t, 3, t.target != nullptr ? t.target : unit);
		return;
	}
	if (t.target == nullptr) {
		Delay(t, At<uint8_t>(rec, MonAiDel + Hell));
		return;
	}
	switch (s.act) {
	case Act::Skill1: return Cast(t, 1, t.target);
	case Act::Skill2: return Cast(t, 2, t.target);
	case Act::Skill4:
		Cast(t, 4, t.target);
		return Delay(t, At<uint8_t>(rec, MonAiDel + Hell));  // PD2 reads monstats +0x51
	case Act::Skill3:
	case Act::Approach: break;
	}
	d2r::Engine<void (*)(Game*, Unit*, Unit*, int32_t) noexcept>(d2r::sig::AiApproach)(game, unit, t.target, 0);
}

template <int32_t Row, void (*Port)(const Tick&) noexcept>
void Think(Game* game, Unit* unit, uint8_t* tick) noexcept {
	using namespace d2r::rva;
	const auto* rec = tick != nullptr ? At<const uint8_t*>(tick, AiTickMonStats) : nullptr;
	Unit* target = tick != nullptr ? At<Unit*>(tick, AiTickTarget) : nullptr;
	if (rec == nullptr || target == nullptr) {
		++g_vanilla;
		ai_registry::Vanilla(Row)(game, unit, tick);
		return;
	}
	++g_thinks;
	Port(Tick {game, unit, rec, target, At<int32_t>(tick, AiTickDistance), At<int32_t>(tick, AiTickInMelee) != 0});
}

sigscan::Entry* const Own[] = {&AiMegademon, &AiReanimatedHorde, &AiSiegeBeast, &AiWalkTo, &AiBaalMinion};

// What one think does with the two cooldowns: the skill slot to cast (2, 3, or 0 for none) and the new values
struct Step {
	int slot;
	int32_t cd1, cd2;
};
constexpr auto Next(int32_t cd1, int32_t cd2, int32_t aip7, int32_t aip8) noexcept -> Step {
	if (cd1 < 1) {
		return {2, aip7, cd2};
	}
	return cd2 < 1 ? Step {3, cd1 - 1, aip8} : Step {0, cd1 - 1, cd2 - 1};
}
static_assert(Next(0, 0, 1350, 1350).slot == 2 && Next(0, 0, 1350, 1350).cd1 == 1350);
static_assert(Next(1350, 0, 1350, 1350).slot == 3 && Next(1350, 0, 1350, 1350).cd1 == 1349 &&
              Next(1350, 0, 1350, 1350).cd2 == 1350);
static_assert(Next(5, 7, 1350, 1350).slot == 0 && Next(5, 7, 1350, 1350).cd1 == 4 && Next(5, 7, 1350, 1350).cd2 == 6);

void Think(Game* game, Unit* unit, uint8_t* tick) noexcept {
	using namespace d2r::rva;
	const auto* rec = tick != nullptr ? At<const uint8_t*>(tick, AiTickMonStats) : nullptr;
	const int32_t aip7 = rec != nullptr ? At<uint16_t>(rec, Aip7Hell) : 0;
	if (aip7 != 0) {
		const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
		const auto set = d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat);
		const Step s = Next(stat(unit, Cooldown1, 0), stat(unit, Cooldown2, 0), aip7, At<uint16_t>(rec, Aip8Hell));
		set(unit, Cooldown1, s.cd1, 0);
		set(unit, Cooldown2, s.cd2, 0);
		if (s.slot != 0) {
			const int32_t skill = At<int16_t>(rec, MonSkills + 2 * (s.slot - 1));
			const int32_t mode = At<uint8_t>(rec, MonSkillModes + s.slot - 1);
			Unit* target = At<Unit*>(tick, AiTickTarget);
			const int32_t ok =
				d2r::Engine<int32_t (*)(Game*, Unit*, uint8_t, int32_t, Unit*, int32_t, int32_t, uint8_t) noexcept>(
					d2r::sig::AiUseSkill)(game, unit, static_cast<uint8_t>(mode), skill, target, 0, 0, 0);
			g_casts.fetch_add(1);
			return;
		}
	}
	ai_registry::Vanilla(MegademonRow)(game, unit, tick);
}

// The map bosses' thinks (old InstallMapBossAi); `report` gets their entry
auto InstallMapBossAi(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> void {
	const auto on = [&](sigscan::Entry& think, int32_t row, int32_t monster, ai_registry::ThinkFn fn) noexcept {
		return think.state == sigscan::State::Ok && ai_registry::RegisterAt(context, row, think.address, monster, fn);
	};
	const bool leoric = AiWalkTo.state == sigscan::State::Ok &&
	                    on(AiReanimatedHorde, ReanimatedHordeRow, Leoric, &Think<ReanimatedHordeRow, ThinkLeoric>);
	const bool siege = on(AiSiegeBeast, SiegeBeastRow, SiegeBeast, &Think<SiegeBeastRow, ThinkSiegeBeast>);
	const bool sharptooth = AiWalkTo.state == sigscan::State::Ok && d2r::sig::AiOverseer.state == sigscan::State::Ok &&
	                        ai_registry::RegisterAt(context, OverseerRow, d2r::sig::AiOverseer.address, Sharptooth,
	                                                &Think<OverseerRow, ThinkSharptooth>);
	const bool urzael = on(AiBaalMinion, BaalMinionRow, Urzael, &ThinkUrzael);
	std::snprintf(report, reportSize, "; Leoric (monai %d) %s, Siege Beast (%d) %s, Sharptooth (%d) %s, Urzael (%d) %s",
	              ReanimatedHordeRow, leoric ? "on" : "FAILED", SiegeBeastRow, siege ? "on" : "FAILED", OverseerRow,
	              sharptooth ? "on" : "FAILED", BaalMinionRow, urzael ? "on" : "FAILED");
}

}  // namespace

auto InstallMegademonAi(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	sigscan::Resolve(Own, std::size(Own), context->exeBase, nullptr, 0);
	char bosses[200] = "";
	InstallMapBossAi(context, bosses, sizeof(bosses));
	if (AiMegademon.state != sigscan::State::Ok) {
		std::snprintf(report, reportSize, "off: signature AiMegademon %s%s", sigscan::StateText(AiMegademon.state), bosses);
		return 0;
	}
	if (!ai_registry::RegisterAt(context, MegademonRow, AiMegademon.address, MegademonBoss, &Think)) {
		std::snprintf(report, reportSize, "off: monai %d think not swapped (%s)%s", MegademonRow, ai_registry::LastRefusal(), bosses);
		return 0;
	}
	std::snprintf(report, reportSize, "Lieutenant of Sin casts Skill2 and Skill3 on cooldowns (monai %d think)%s", MegademonRow, bosses);
	return 1;
}

auto MegademonAiCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "megademon ai: %u cooldown casts; map boss ai: %u thinks, %u summon casts, %u other casts, %u without a target",
	              g_casts.load(), g_thinks.load(), g_summons.load(), g_bossCasts.load(), g_vanilla.load());
}
