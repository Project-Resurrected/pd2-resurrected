// PD2's AI for the Warlord of Blood (ProjectDiablo.dll 0x1035a930, PD2.gpr; #2295). PD2's AI table writer 0x10361150
// puts it on monai row 72 (DoomKnight); the class check at 0x1035a969 (hcIdx 0x424, merged 1077) takes the Warlord's
// branch. His monstats row leaves aip1-aip3 blank, so D2R's DoomKnight think (melee on aip1, approach on aip3) never
// acts for him: he stands idle. Distances are squared subtiles; the arena centre is PD2's fixed (0x5a4c, 0x25fe).
//
// Each think (rolls are the CRT's rand() % 100, as PD2's):
// - Target: the closest live player in his level (PD2 scans its 128 player slots and skips the dead) replaces the
//   tick's target; that player's distance to the centre is kept apart (none: both distances are INT_MAX).
// - The return point: the centre, or, while he is past 500 from it, the point 20 subtiles from him towards it
//   (0x1037d860) moved to a free spot (0x10389ad0).
// - After four blinks to the point (AI param 1) he turns his immunity off, clears both params and casts Skill2
//   (UberTalicWhirlwind) at the point.
// - His target past 700 from the centre outside phase 1: immunity on, phase 1 (AI param 0), Skill5 (Blink) to the point.
// - Past 650 from the centre in phase 0: a blink to the point. In phase 1, past 400: a blink to the point; within it he
//   idles 3-5 frames, waits his aidel and, once his target is within 700 of the centre, turns immunity off and clears
//   both params.
// - Otherwise (combat) immunity off, both params cleared, then by his distance to the target: past 600, r < 50 Skill1
//   (MonCharge), r < 80 Blink, else on; past 400 (or on from 600), r < 40 MonCharge, r < 80 Whirlwind, else on; then
//   r < 20 Skill4 (Bash) in melee or Whirlwind out of it, r < 45 Whirlwind, r < 50 MonCharge, r < 60 Skill3
//   (UberTalicBlaze), r < 80 in melee a swing, else a walk at the target and his aidel.
//
// The immunity is PD2's 0x10380770 with its state argument 1: on sets the six resists to 200, state 8 (resistall) on and
// strips poison and open wounds (ai_hooks.h ImmunityStates); off sets the six from the monstats row's Normal column
// (PD2 reads +0x148.. index 0 on every difficulty) and state 8 off. Combat runs it off on every think, as PD2 does.
//
// No PluginSDK service runs monster AI, so the think registers on row 72 through ai_registry (one table write); every
// other DoomKnight keeps D2R's think (PD2's other branch only acts for hcIdx past 0x49d, and no DoomKnight row is).
#include "ai_common.h"
#include "ai_hooks.h"
#include "part_registry.h"
#include "pd2_engine.h"
#include "warlord_rules.h"

#include <intrin.h>

#include <atomic>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace {

using ai_common::Dist2;
using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t Warlord = 1077;      // monstats WarlordOfBlood (PD2 1060, hcIdx 0x424)
constexpr int32_t DoomKnightRow = 72;  // monai.txt DoomKnight
// PD2's arena centre in the Hellcave Fortress (native 203 keeps PD2 182's OffsetX/Y, 4600/1925): the middle of
// native_unique.cpp's arena box, one subtile off the DS1's boss preset (0x5a4b, 0x25fd)
constexpr int32_t CentreX = 0x5a4c, CentreY = 0x25fe;
constexpr int32_t ModeA1 = 4;
// Stats PD2's immunity sets (fire, cold, lightning, poison, magic and damage resist) and D2R's monstats columns they
// come from: int16[3] each (Normal, N, H) from +0x196 in the order ResDm, ResMa, ResFi, ResLi, ResCo, ResPo (D2R's
// monstats field table, 0x39db30)
constexpr int32_t ImmuneStats[] = {39, 43, 41, 45, 37, 36};
constexpr int ResColumn[] = {2, 4, 3, 5, 1, 0};  // the column of each stat above
constexpr int MonResists = 0x196;

// 93847: 0x5b6ce0, monai row 72's think, read from the AI table (a sibling think differs from the jz on)
sigscan::Entry AiDoomKnight {"AiDoomKnight", "ai", sigscan::Kind::Code, 0, 0,
                             "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 48 89 7c 24 20 41 56 48 83 ec 20 41 8b 58 24 "
                             "48 8b e9 4d 8b 70 10 48 8b ca 49 8b f8 48 8b f2 e8 ?? ?? ?? ?? 4c 8b 57 28 48 8b d0 44 0f "
                             "b6 5f 38 8b 40 04 44 8b 0a 4d 69 c9 c5 90 c6 6a 85 db 74 51"};
sigscan::Entry* const Own[] = {&AiDoomKnight};
// No Uses list: ImmunityStates and ai_common call fixed 93847 RVAs, so the part stays on the image gate (as lucionai).

// D2R's walk at a target (1.13c D2Game 0xf2540), the one AiApproach wraps: (game, unit, target, mode, x, y, steps, w).
// AiApproach passes steps 1; PD2's 0x103186a0 call here passes 5. Taken from AiApproach's call at +0x1d.
using WalkFn = void (*)(Game*, Unit*, Unit*, int32_t, int32_t, int32_t, uint8_t, uint16_t) noexcept;
WalkFn g_walk = nullptr;

std::atomic<uint32_t> g_thinks {0};
std::atomic<uint32_t> g_phases {0};
std::atomic<uint32_t> g_blinks {0};
std::atomic<uint32_t> g_returns {0};
std::atomic<uint32_t> g_combat {0};

// PD2 rolls with the CRT's rand(), as guardian_ai.cpp: seed each thread once
auto Rand() noexcept -> int32_t {
	static thread_local const bool seeded = (std::srand(static_cast<unsigned>(__rdtsc())), true);
	(void)seeded;
	return std::rand();
}

auto SetStat(Unit* unit, int32_t stat, int32_t value) noexcept -> void {
	d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(unit, stat, value, 0);
}

// PD2 0x10380770(unit, on, 1)
auto Immune(Game* game, Unit* unit, const uint8_t* rec, bool on) noexcept -> void {
	for (size_t i = 0; i < std::size(ImmuneStats); ++i) {
		SetStat(unit, ImmuneStats[i], on ? 200 : At<int16_t>(rec, MonResists + 6 * ResColumn[i]));
	}
	ImmunityStates(game, unit, on, true);
}

struct Tick {
	Game* game;
	Unit* unit;
	const uint8_t* rec;
	Unit* target;
	bool melee;
	int32_t* params;  // AI control params: [0] phase, [1] blinks to the point
};

// PD2 0x103a1880 with monstats Skill<slot> and its mode
auto Cast(const Tick& t, int slot, Unit* target, int32_t x = 0, int32_t y = 0) noexcept -> void {
	const ai_common::Mon m {t.rec};
	ai_common::Cast(t.game, t.unit, m.Skill(slot), m.Mode(slot), target, x, y, 0);
}

auto AiDel(const Tick& t) noexcept -> int32_t {
	return At<uint8_t>(t.rec, d2r::rva::MonAiDel + At<uint8_t>(t.game, d2r::rva::GameDifficulty));
}

auto Reset(const Tick& t) noexcept -> void {
	Immune(t.game, t.unit, t.rec, false);
	t.params[0] = 0;
	t.params[1] = 0;
}

auto BlinkTo(const Tick& t, int32_t x, int32_t y) noexcept -> void {
	Cast(t, 5, nullptr, x, y);
	++t.params[1];
	++g_blinks;
}

// PD2 0x1037d860 then 0x10389ad0: 20 subtiles from (bx, by) towards the centre, then a free spot in his room
auto ReturnPoint(const Tick& t, int32_t bx, int32_t by, int32_t* x, int32_t* y) noexcept -> void {
	pd2::warlord::StepTowards(bx, by, CentreX, CentreY, 20, x, y);
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(t.unit);
	int32_t xy[2] = {*x, *y};
	void* found = nullptr;
	if (room != nullptr) {
		// shortcut: wanderer.cpp's mapping of 0x10389ad0 (size 3, mask 0x400), not PD2's path collision mask; pass the
		// unit's mask if blinks land in walls
		d2r::Engine<void (*)(Game*, void*, int32_t*, uint32_t, uint32_t, void**, uint64_t, int32_t) noexcept>(
			d2r::sig::FindFreeSpot)(t.game, room, xy, 3, 0x400, &found, 5, 100);
	}
	if (found != nullptr) {  // PD2 keeps the point when the spot's room does not hold it
		*x = xy[0];
		*y = xy[1];
	}
}

// 0x1035ac43-0x1035ae35
void Combat(const Tick& t, int32_t distance) noexcept {
	++g_combat;
	Reset(t);
	if (t.target == nullptr) {  // PD2 would cast at nothing; D2R's cast is not read for a null target
		ai_common::Idle(t.game, t.unit, AiDel(t));
		return;
	}
	using pd2::warlord::Act;
	switch (pd2::warlord::CombatAct(distance, t.melee, [] { return Rand() % 100; })) {
	case Act::Skill1: return Cast(t, 1, t.target);
	case Act::Skill2: return Cast(t, 2, t.target);
	case Act::Skill3: return Cast(t, 3, t.target);
	case Act::Skill4: return Cast(t, 4, t.target);
	case Act::Skill5: return Cast(t, 5, t.target);
	case Act::Swing:  // PD2 0x10356ea0
		d2r::Engine<void (*)(Game*, Unit*, int32_t, Unit*) noexcept>(d2r::sig::AiAttack)(t.game, t.unit, ModeA1, t.target);
		return;
	case Act::Walk: break;
	}
	g_walk(t.game, t.unit, t.target, 2, 0, 0, 5, 0);
	d2r::Engine<void (*)(Game*, Unit*, int32_t) noexcept>(d2r::sig::AiSetDelay)(t.game, t.unit, AiDel(t));
}

void Think(Game* game, Unit* unit, uint8_t* tick) noexcept {
	using namespace d2r::rva;
	auto* control = tick != nullptr ? At<uint8_t*>(tick, AiTickControl) : nullptr;
	const auto* rec = tick != nullptr ? At<const uint8_t*>(tick, AiTickMonStats) : nullptr;
	int32_t bx = 0, by = 0;
	if (control == nullptr || rec == nullptr || !d2r::UnitXY(unit, &bx, &by)) {
		ai_registry::Vanilla(DoomKnightRow)(game, unit, tick);
		return;
	}
	++g_thinks;
	Tick t {game, unit, rec, At<Unit*>(tick, AiTickTarget), At<int32_t>(tick, AiTickInMelee) != 0,
	        reinterpret_cast<int32_t*>(control + AiControlParams)};
	const int32_t bossCentre = Dist2(unit, CentreX, CentreY);
	int32_t distance = INT_MAX, targetCentre = INT_MAX;
	if (Unit* player = ai_common::NearestPlayer(game, unit, ai_common::LevelOf(unit)); player != nullptr) {
		t.target = player;
		distance = Dist2(player, bx, by);
		targetCentre = Dist2(player, CentreX, CentreY);
	}
	int32_t x = CentreX, y = CentreY;
	if (bossCentre > 500) {
		ReturnPoint(t, bx, by, &x, &y);
	}
	using pd2::warlord::Phase;
	switch (pd2::warlord::PhaseOf(t.params[1], t.params[0], targetCentre, bossCentre)) {
	case Phase::Return:
		Reset(t);
		Cast(t, 2, nullptr, x, y);
		++g_returns;
		return;
	case Phase::EnterArena:
		Immune(game, unit, rec, true);
		t.params[0] = 1;
		++g_phases;
		return BlinkTo(t, x, y);
	case Phase::Blink: return BlinkTo(t, x, y);
	case Phase::Combat: return Combat(t, distance);
	case Phase::Hold: break;
	}
	ai_common::Idle(game, unit, Rand() % 3 + 3);  // PD2 0x103a18d0(floor(rand() % 3) + 3.0)
	d2r::Engine<void (*)(Game*, Unit*, int32_t) noexcept>(d2r::sig::AiSetDelay)(game, unit, AiDel(t));
	if (targetCentre <= 700) {
		Reset(t);
	}
}

void InstallWarlordAiPart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	sigscan::Resolve(Own, std::size(Own), context->exeBase, nullptr, 0);
	const auto* approach = reinterpret_cast<const uint8_t*>(d2r::sig::AiApproach.address);
	if (approach != nullptr && approach[0x1d] == 0xe8) {
		g_walk = reinterpret_cast<WalkFn>(approach + 0x22 + *reinterpret_cast<const int32_t*>(approach + 0x1e));
	}
	if (AiDoomKnight.state != sigscan::State::Ok || g_walk == nullptr) {
		std::snprintf(report, size, "0/1 installed: off: signature AiDoomKnight %s, walk %s",
		              sigscan::StateText(AiDoomKnight.state), g_walk != nullptr ? "ok" : "not found at AiApproach+0x1d");
		return;
	}
	const bool on = ai_registry::RegisterAt(context, DoomKnightRow, AiDoomKnight.address, Warlord, &Think);
	std::snprintf(report, size, "%d/1 installed: Warlord of Blood (monai %d think)%s%s%s", on ? 1 : 0, DoomKnightRow,
	              on ? "" : " FAILED (", on ? "" : ai_registry::LastRefusal(), on ? "" : ")");
}

void WarlordAiCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "warlord ai: %u thinks, %u arena phases, %u blinks to the point, %u returns, %u combat thinks",
	              g_thinks.load(), g_phases.load(), g_blinks.load(), g_returns.load(), g_combat.load());
}

parts::PartReg r285(285, "warlordai", InstallWarlordAiPart);
parts::CountersReg c285(285, WarlordAiCounters);

}  // namespace
