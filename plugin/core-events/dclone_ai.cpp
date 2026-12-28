// PD2's Dclone AI (ProjectDiablo.dll 0x1035b3f0; docs/pd2/uber-bosses-dll.md, section 5) for uberdiablonew:
// the heal when a player leaves, the immunity while his adds live, the three cold-nova phases at the arena centre, the
// three skeleton waves (UberDiabSummon, srvdo 177) and his attack picks. Every other Trap-Melee monster keeps D2R's think.
// The trapped souls' AI (0x1035bc60, monai row 99, #472) is here too: they cast while Dclone lives and die with him.
// That PD2 function's nihlathakMap branch (map boss 0x39a, #538) is in nihlathak_ai.cpp; this file registers it.
//
// Dclone registers on monai row 87 through ai_hooks (no SDK service runs monster AI; see ai_hooks.cpp). PD2 keeps the
// player count in a per-unit map and the last pick in the AI control; Dclone is one per game, so the port keeps both in
// D2R's per-game counters (rva::GameCounter), as lucion_ai.cpp does. PD2 reads the Hell column of every aip, whatever the
// difficulty; so does the port.
#include "dclone_ai.h"

#include "ai_common.h"
#include "ai_hooks.h"
#include "arena_spots.h"
#include "nihlathak_ai.h"
#include "log.h"
#include "placements.h"
#include "rathma.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <iterator>

namespace {

using namespace ai_common;
using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t Dclone = 806;                         // uberdiablonew (PD2 789)
constexpr int32_t FirstAdd = 903, LastAdd = 909;        // dcloneskele .. dclonebloodlord (PD2 886-892)
constexpr int32_t StatCooldown1 = 499, StatPhase = 500;  // mon_cooldown1/2 (PD2 446/447): the nova count, the phase
constexpr int32_t StatColdMastery = 331, StatColdPierce = 305;
constexpr int32_t StateResistAll = 8;  // PD2 0x10380770 sets it with the resists
constexpr int32_t ImmuneStats[] = {39, 43, 41, 45, 37, 36};  // fire, cold, lightning, poison, magic, damage resist
// The arena centre: the `centre` spot of the Dclone level he is in (Cartographer's arenaspots.txt on 145, #958;
// placements/dclone.cpp on 170, #2328); {0, 0} when none
auto Centre(int32_t level) noexcept -> placements::Spot {
	placements::Spot c{0, 0};
	ArenaSpotAt(level, "centre", &c);
	return c;
}
constexpr int32_t FarPlayer = 0x17c;                         // squared distance

constexpr uint32_t TierKey = 0x55425254;     // 'UBRT', as map_open.cpp
constexpr uint32_t PlayersKey = 0x55424450;  // 'UBDP': the players in his level last tick
constexpr uint32_t LastKey = 0x5542444c;     // 'UBDL': the last pick (0 cast or idle, 1 slot 4, 2 slot 7)
constexpr uint32_t ImmuneKey = 0x55424449;   // 'UBDI': 1 while immune (the six resists below are saved)
constexpr uint32_t ResistKeys[] = {0x55424430, 0x55424431, 0x55424432, 0x55424433, 0x55424434, 0x55424435};

constexpr int32_t TrapMeleeRow = 87, TrappedSoulRow = 99;  // monai.txt
constexpr int32_t FirstSoul = 807, LastSoul = 811;           // ubertrappedsoul1-5 (PD2 790-794)
constexpr int32_t ModeDead = 12;                             // monmode DD

// The souls' cast delay: aidel + 10 at tier 0, else aidel - 4 x (tier - 1), at least 20 (PD2 0x1035c186)
constexpr auto SoulDelay(int32_t aidel, int32_t tier) noexcept -> int32_t {
	return tier == 0 ? aidel + 10 : (aidel - 4 * tier + 4 > 20 ? aidel - 4 * tier + 4 : 20);
}
// The aimed souls' (aip8 2 or 3) spread around the target, 0 for none
constexpr auto SoulSpread(int32_t tier) noexcept -> int32_t {
	return tier < 3 ? 24 - 8 * tier : 0;
}
static_assert(SoulDelay(40, 0) == 50 && SoulDelay(40, 1) == 40 && SoulDelay(40, 2) == 36 && SoulDelay(22, 2) == 20);
static_assert(SoulSpread(0) == 24 && SoulSpread(1) == 16 && SoulSpread(2) == 8);

std::atomic<uint32_t> g_soulCasts {0};
std::atomic<uint32_t> g_soulDeaths {0};
std::atomic<uint32_t> g_thinks {0};
std::atomic<uint32_t> g_phases {0};
std::atomic<uint32_t> g_novas {0};
std::atomic<uint32_t> g_waves {0};
std::atomic<uint32_t> g_heals {0};
auto Stat(Unit* unit, int32_t stat) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, stat, 0);
}

auto SetStat(Unit* unit, int32_t stat, int32_t value) noexcept -> void {
	d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(unit, stat, value, 0);
}

auto Rand100(Unit* unit) noexcept -> int32_t {
	return static_cast<int32_t>(
		d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit), 100));
}

// PD2 0x10380770: on sets the six resists to 200 and state 8; off puts back what they were (PD2 reads monstats)
auto SetImmune(Game* game, Unit* unit, bool on) noexcept -> void {
	int32_t& immune = Counter(game, ImmuneKey);
	if (on == (immune != 0)) {
		return;
	}
	if (on) {
		for (size_t i = 0; i < std::size(ImmuneStats); ++i) {
			Counter(game, ResistKeys[i]) = BaseStat(unit, ImmuneStats[i]);
			SetStat(unit, ImmuneStats[i], 200);
		}
	} else {
		for (size_t i = 0; i < std::size(ImmuneStats); ++i) {
			SetStat(unit, ImmuneStats[i], Counter(game, ResistKeys[i]));
		}
	}
	// A bare state, set as D2R's 0x56bfe0: SetStateBit is the bit UnitHasState reads (#623)
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateBit)(unit, StateResistAll, on ? 1 : 0);
	if (on) {
		d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateGfxFlag)(unit, StateResistAll, 1);
	}
	immune = on ? 1 : 0;
}

// The live monsters in a level: any add alive, and the ones (not Dclone) standing on the centre spot
auto ScanMonsters(Game* game, Unit* self, int32_t level, Unit** onSpot, int max, int* spotCount) noexcept -> bool {
	using namespace d2r::rva;
	bool adds = false;
	for (int bucket = 0; bucket < 128; ++bucket) {
		for (auto* u = At<Unit*>(game, GameMonsters + bucket * 8); u != nullptr; u = At<Unit*>(u, UnitListNext)) {
			if (Dead(u) || LevelOf(u) != level) {
				continue;
			}
			const int32_t classId = At<int32_t>(u, UnitClassId);
			adds |= classId >= FirstAdd && classId <= LastAdd;
			if (onSpot != nullptr && u != self && *spotCount < max && Dist2(u, Centre(level).x, Centre(level).y) <= 10) {
				onSpot[(*spotCount)++] = u;
			}
		}
	}
	return adds;
}

auto LifePercent(Unit* unit) noexcept -> int32_t {
	const int32_t max = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitMaxLife)(unit);
	return max > 0 ? static_cast<int32_t>(static_cast<int64_t>(Stat(unit, d2r::rva::StatLife)) * 100 / max) : 100;
}

// The heal when a player leaves or dies: 20% of max life, capped at max. Summed in 64 bits (#3958): on tiers 1 and 2 with
// two players his max is int32's own (0x7fffffff), and from 80% life on the sum went below zero.
constexpr auto HealedLife(int32_t life, int32_t max) noexcept -> int32_t {
	return static_cast<int32_t>(std::min<int64_t>(static_cast<int64_t>(life) + max / 100 * 20, max));
}
static_assert(HealedLife(500 << 8, 1000 << 8) == 700 << 8 && HealedLife(900 << 8, 1000 << 8) == 1000 << 8);
static_assert(HealedLife(0x7fffffff, 0x7fffffff) == 0x7fffffff);

// The nova phases start at stat 447 = 2, 4, 6 below these life percents (PD2: 100 - phase / 2 * 25)
constexpr auto NovaPhase(int32_t phase, int32_t life) noexcept -> bool {
	return (phase == 2 || phase == 4 || phase == 6) && life < 100 - phase / 2 * 25;
}
static_assert(NovaPhase(2, 74) && !NovaPhase(2, 75) && NovaPhase(6, 24) && !NovaPhase(3, 1) && !NovaPhase(4, 50));

auto ThinkDclone(Game* game, Unit* unit, uint8_t* tick, const Mon& m) noexcept -> void {
	const int32_t tier = Counter(game, TierKey);
	const int32_t level = LevelOf(unit);
	int32_t ux = 0, uy = 0;
	d2r::UnitXY(unit, &ux, &uy);

	// The players in his level: how many, the nearest, and the farthest one's squared distance
	int32_t players = 0, farthest = 0, nearestD = 0x7fffffff;
	Unit* nearest = nullptr;
	for (auto* client = At<uint8_t*>(game, d2r::rva::GameClients); client != nullptr;
	     client = At<uint8_t*>(client, d2r::rva::ClientNext)) {
		Unit* p = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0);
		if (p == nullptr || Dead(p) || LevelOf(p) != level) {
			continue;
		}
		++players;
		const int32_t d = Dist2(p, ux, uy);
		farthest = d > farthest ? d : farthest;
		if (d < nearestD) {
			nearestD = d;
			nearest = p;
		}
	}
	// The idle window for a boss left alone (PD2 game+0x26fe): idle and immune, counting down while a player is here
	if (IdleWindow(game, unit, nearest != nullptr)) {
		Idle(game, unit, 10);
		SetImmune(game, unit, true);
		return;
	}
	const bool adds = ScanMonsters(game, unit, level, nullptr, 0, nullptr);
	const int32_t delay = m.AiDel() - 8 * tier + 8 > 25 ? m.AiDel() - 8 * tier + 8 : 25;

	// A player left or died: heal 20% of max life
	int32_t& lastPlayers = Counter(game, PlayersKey);
	if (players > 0) {
		if (lastPlayers > players) {
			const int32_t max = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitMaxLife)(unit);
			SetStat(unit, d2r::rva::StatLife, HealedLife(Stat(unit, d2r::rva::StatLife), max));
			++g_heals;
		}
		lastPlayers = players;
	}

	Unit* target = At<Unit*>(tick, d2r::rva::AiTickTarget);
	if (target == nullptr) {
		if (nearest == nullptr) {
			ai_registry::Vanilla(TrapMeleeRow)(game, unit, tick);  // PD2 0x103187c0, as for a row with no Hell aip3
			SetImmune(game, unit, true);
			return;
		}
		target = nearest;
	}

	int32_t phase = Stat(unit, StatPhase);
	const int32_t life = LifePercent(unit);
	++g_thinks;
	if (NovaPhase(phase, life)) {
		const int32_t pct = 100 - phase / 2 * 25;
		const int32_t max = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitMaxLife)(unit);
		SetStat(unit, d2r::rva::StatLife, static_cast<int32_t>(static_cast<int64_t>(max) * pct / 100));
		SetStat(unit, StatCooldown1, m.Aip(5));
		SetStat(unit, StatPhase, ++phase);
		++g_phases;
	}

	const int32_t novas = Stat(unit, StatCooldown1);
	// PD2 aims the path at the centre (0x103331e0) before the run: UberDiabRun's start (srvst 71) keeps that point
	const auto runToCentre = [&]() {
		d2r::Engine<void (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::PathSetTargetXY)(
			At<void*>(unit, d2r::rva::UnitPath), Centre(level).x, Centre(level).y);
		Cast(game, unit, m.Skill(7), m.Mode(7), nullptr, Centre(level).x, Centre(level).y, 50);
		SetImmune(game, unit, true);
	};
	if (novas == m.Aip(5)) {
		SetStat(unit, StatCooldown1, novas - 1);
		runToCentre();
		return;
	}
	if (novas > 0) {
		const int32_t d = Dist2(unit, Centre(level).x, Centre(level).y);
		if (d > 30) {
			runToCentre();
			return;
		}
		if (d > 2) {
			// Kill what stands on the centre spot, then teleport onto it
			Unit* onSpot[16] = {};
			int count = 0;
			ScanMonsters(game, unit, level, onSpot, 16, &count);
			for (int i = 0; i < count; ++i) {
				KillQuietly(game, onSpot[i]);
			}
			Cast(game, unit, m.Skill(8), m.Mode(8), nullptr, Centre(level).x, Centre(level).y, 50);
			return;
		}
		const int32_t cold = (m.Aip(5) - novas + 1) * m.Aip(6);
		SetStat(unit, StatColdMastery, cold);
		SetStat(unit, StatColdPierce, cold);
		SetStat(unit, StatCooldown1, novas - 1);
		++g_novas;
		Cast(game, unit, m.Skill(5), m.Mode(5), target, 0, 0, delay);
		SetImmune(game, unit, true);
		return;
	}

	SetStat(unit, StatColdMastery, 0);
	SetStat(unit, StatColdPierce, 0);
	int32_t& last = Counter(game, LastKey);
	int32_t runBonus = 8 * tier, idleBonus = -8 * tier, pickBonus = last == 1 ? 10 : 0;
	bool immune = phase == 0 || adds;
	if (farthest > FarPlayer) {
		runBonus += 25;
		immune = true;
		pickBonus = -20;
	} else if (farthest < 16) {
		runBonus = -15;
	}
	SetImmune(game, unit, immune);
	if (phase == 0) {
		SetStat(unit, StatCooldown1, 0);
		SetStat(unit, StatPhase, 1);
		Idle(game, unit, 50);
		return;
	}

	// The skeleton waves at phases 1, 3 and 5, below Param4-6 of slot 6's skill
	const auto* summon = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::GetSkillRecord)(
		d2r::DataFlag(game), m.Skill(6));
	if (summon != nullptr && ((phase == 1 && life < At<int32_t>(summon, d2r::rva::SkParam4)) ||
	                          (phase == 3 && life < At<int32_t>(summon, d2r::rva::SkParam5)) ||
	                          (phase == 5 && life < At<int32_t>(summon, d2r::rva::SkParam6)))) {
		SetStat(unit, StatPhase, phase + 1);
		++g_waves;
		Cast(game, unit, m.Skill(6), m.Mode(6), target, 0, 0, delay);
		last = 0;
		return;
	}

	if (last != 2 && Rand100(unit) < m.Aip(8) + runBonus) {
		Cast(game, unit, m.Skill(7), m.Mode(7), target, 0, 0, delay);
		last = 2;
		return;
	}
	if (Rand100(unit) + idleBonus < m.Aip(7)) {
		Idle(game, unit, delay);
		last = 0;
		return;
	}
	const int32_t r = Rand100(unit) + pickBonus;
	const int32_t a1 = m.Aip(1), a2 = a1 + m.Aip(2), a3 = a2 + m.Aip(3);
	int slot = 4;
	if (r < a1) {
		slot = 1;
	} else if (r < a2) {
		slot = 3;
	} else if (r < a3 && At<int32_t>(tick, d2r::rva::AiTickInMelee) != 0) {
		slot = 2;
	}
	Cast(game, unit, m.Skill(slot), m.Mode(slot), target, 0, 0, slot == 4 ? delay + 10 : delay);
	last = slot == 4 ? 1 : 0;
}

// PD2 0x1035bc60, the ubertrappedsoul1-5 branch. PD2 finds Dclone through its boss slot (game+0x2600); the port looks
// for him in the soul's level, and, as PD2 with an empty slot, leaves a soul without him to D2R's TrappedSoul think.
auto FindDclone(Game* game, int32_t level) noexcept -> Unit* {
	using namespace d2r::rva;
	for (int bucket = 0; bucket < 128; ++bucket) {
		for (auto* u = At<Unit*>(game, GameMonsters + bucket * 8); u != nullptr; u = At<Unit*>(u, UnitListNext)) {
			if (At<int32_t>(u, UnitClassId) == Dclone && LevelOf(u) == level) {
				return u;
			}
		}
	}
	return nullptr;
}

auto ThinkSoul(Game* game, Unit* unit, uint8_t* tick) noexcept -> void {
	using namespace d2r::rva;
	// #1271: the pillars are invulnerable, so any damage (sunder included) is undone on the next think
	if (const int32_t soul = At<int32_t>(unit, UnitClassId) - FirstSoul; soul >= 0 && soul <= LastSoul - FirstSoul) {
		const int32_t max = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitMaxLife)(unit);
		if (const int32_t life = Stat(unit, StatLife); max > 0 && life < max) {
			SetStat(unit, StatLife, max);
		}
	}
	Mon m {tick != nullptr ? At<const uint8_t*>(tick, AiTickMonStats) : nullptr};
	const int32_t level = LevelOf(unit);
	Unit* dclone = m.rec != nullptr ? FindDclone(game, level) : nullptr;
	if (dclone == nullptr) {
		ai_registry::Vanilla(TrappedSoulRow)(game, unit, tick);
		return;
	}
	const int32_t dMode = At<int32_t>(dclone, UnitMode);
	const int32_t dLife = LifePercent(dclone);
	if (dMode == ModeDeath || dMode == ModeDead || dLife <= 0) {
		++g_soulDeaths;
		KillQuietly(game, unit);
		return;
	}

	// The nearest live player in the level is the target when the tick has none
	if (IdleWindow(game, nullptr, false)) {
		Idle(game, unit, 10);
		return;
	}
	Unit*& target = *reinterpret_cast<Unit**>(tick + AiTickTarget);
	if (Unit* nearest = NearestPlayer(game, unit, level); nearest != nullptr) {
		target = nearest;
	}

	const int32_t tier = Counter(game, TierKey);
	const int32_t delay = SoulDelay(m.AiDel(), tier);
	const int32_t skip = m.Aip(6) - 5 * tier + 5 > 5 ? m.Aip(6) - 5 * tier + 5 : 5;
	// Each soul waits for Dclone's life to drop below its aip4 (+12 per tier above 1), and for his novas to end
	if (dLife > m.Aip(4) + (tier - 1) * 12 || Stat(dclone, StatCooldown1) != 0) {
		Idle(game, unit, m.AiDel());
		return;
	}
	const int32_t burst = Stat(unit, StatCooldown1);
	if (burst <= 0) {
		// The boulder on the target, then aip5 meteors
		Cast(game, unit, m.Skill(2), m.Mode(2), target, 0, 0, delay);
		SetStat(unit, StatCooldown1, m.Aip(5));
		return;
	}
	SetStat(unit, StatCooldown1, burst - 1);
	uint32_t* seed = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit);
	if (static_cast<int32_t>(d2r::RandomBelow(seed, 100)) < skip) {
		Idle(game, unit, m.AiDel());
		return;
	}
	int32_t x = 0, y = 0, tx = 0, ty = 0, spread = -1;
	if (m.Aip(8) != 2 && m.Aip(8) != 3) {
		// A random spot in the 50x50 square around the arena centre
		const placements::Spot c = Centre(level);
		x = c.x - 25 + static_cast<int32_t>(d2r::RandomBelow(seed, 50));
		y = c.y - 25 + static_cast<int32_t>(d2r::RandomBelow(seed, 50));
	} else {
		// At the target, spread over 24 - 8 x tier subtiles
		if (target == nullptr || !d2r::UnitXY(target, &x, &y)) {
			return;  // PD2 returns with no delay too
		}
		spread = SoulSpread(tier);
		tx = x;
		ty = y;
		if (spread > 0) {
			x += static_cast<int32_t>(d2r::RandomBelow(seed, spread)) - spread / 2;
			y += static_cast<int32_t>(d2r::RandomBelow(seed, spread)) - spread / 2;
		}
	}
	target = nullptr;
	if (auto* path = At<uint8_t*>(unit, UnitPath); path != nullptr) {
		*reinterpret_cast<Unit**>(path + PathTargetUnit) = nullptr;
	}
	const int32_t wait = static_cast<int32_t>(d2r::RandomBelow(seed, 8)) + delay - 4;
	++g_soulCasts;
	Cast(game, unit, m.Skill(1), m.Mode(1), nullptr, x, y, wait);
}

void Think(Game* game, Unit* unit, uint8_t* tick) noexcept {
	Mon m {tick != nullptr ? At<const uint8_t*>(tick, d2r::rva::AiTickMonStats) : nullptr};
	// PD2 hands a monstats row with no Hell aip3 to 0x103187c0 (a D2Game thunk); the port to D2R's Trap-Melee think
	if (m.rec == nullptr || m.Aip(3) == 0) {
		ai_registry::Vanilla(TrapMeleeRow)(game, unit, tick);
		return;
	}
	ThinkDclone(game, unit, tick, m);
}

}  // namespace

auto InstallDcloneAi(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const bool ok = ai_registry::RegisterAt(context, TrapMeleeRow, d2r::sig::AiTrapMelee.address, Dclone, &Think);
	int souls = 0;
	for (int32_t id = FirstSoul; id <= LastSoul; ++id) {
		souls += ai_registry::RegisterAt(context, TrappedSoulRow, d2r::sig::AiTrappedSoul.address, id, &ThinkSoul) ? 1 : 0;
	}
	const bool nihl = RegisterNihlathakAi(context);
	std::snprintf(report, reportSize,
	              "monai %d (Trap-Melee) think: uberdiablonew %s; monai %d (TrappedSoul): %d/5 souls, nihlathakMap %s",
	              TrapMeleeRow, ok ? "on" : "off", TrappedSoulRow, souls, nihl ? "on" : "off");
	return (ok ? 1 : 0) + (souls == 5 && nihl ? 1 : 0);
}

auto DcloneAiCounters(char* out, size_t size) noexcept -> void {
	uint32_t nihl[5] = {};
	NihlathakAiCounts(nihl);
	std::snprintf(out, size,
	              "dclone ai: %u thinks, %u nova phases, %u novas, %u waves, %u heals, %u casts; souls: %u meteors, %u "
	              "deaths; nihlathakMap: %u thinks, %u spawned, %u novas, %u deaths, %u loot drops",
	              g_thinks.load(), g_phases.load(), g_novas.load(), g_waves.load(), g_heals.load(), g_casts.load(),
	              g_soulCasts.load(), g_soulDeaths.load(), nihl[0], nihl[1], nihl[2], nihl[3], nihl[4]);
}
