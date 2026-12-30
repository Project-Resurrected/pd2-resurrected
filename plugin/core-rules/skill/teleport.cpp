// teleport
#include "common.h"
#include "registry.h"

#include "ai_registry.h"
#include "../item_rules.h"
#include "line_spread.h"
#include "log.h"
#include "../missile_functions.h"
#include "parry_roll.h"
#include "part_registry.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"
#include "skill_router.h"
#include "../skill_functions.h"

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

using namespace pd2r::skills;

namespace {

// --- Teleport (PD2 srvdofunc 155 -> router 190; docs/research/skills/sorceress-w26.md) -----------------------------------
std::atomic<uint32_t> g_markerChecks {0}, g_markerRefusals {0};

constexpr int32_t Teleport = 54, Blink = 429, LucionBlink = 642, MonBloodwarp = 682;  // merged ids

constexpr int32_t DisableTele = 260;  // merged states id of disable_tele (PD2 214, Rathma's prison)
// passive_fire/cold/ltng/pois_mastery, in the order PD2 sets them; the same itemstatcost ids in PD2 and D2R
constexpr int32_t Masteries[] = {329, 331, 330, 332};

// PD2 0x1036cd90 and 0x103800c0 (#4037). The SDK has no teleport destination or room collision query.
// PD2 object ids 613-615 are PD2R 631-633, independent of the boss gates (616-619).
constexpr int32_t BlockXY = 631, BlockX = 632, BlockY = 633;
constexpr uint16_t Mask = 0x80d;

constexpr bool Spans(int32_t a, int32_t b, int32_t point) noexcept {
	return std::min(a, b) <= point && point <= std::max(a, b);
}

constexpr bool Crosses(int32_t id, int32_t distance, int32_t x, int32_t y, int32_t sx, int32_t sy,
                       int32_t tx, int32_t ty) noexcept {
	const bool acrossX = Spans(sx, tx, x), acrossY = Spans(sy, ty, y);
	if (id == BlockXY) {
		return distance < 25 && (acrossX || acrossY);
	}
	return id == BlockX ? acrossX && Spans(sy - 24, sy + 24, y) : acrossY && Spans(sx - 24, sx + 24, x);
}

static_assert(Crosses(BlockX, 0, 5, 24, 10, 0, 5, 0) && !Crosses(BlockX, 0, 5, 25, 10, 0, 5, 0));
static_assert(Crosses(BlockY, 0, 4, 5, 0, 0, 0, 10) && !Crosses(BlockY, 0, 4, 5, 0, 6, 0, 10));
static_assert(Crosses(BlockXY, 24, 5, 7, 0, 0, 10, 0) && !Crosses(BlockXY, 25, 5, 7, 0, 0, 10, 10));
static_assert(!Crosses(BlockXY, 5, 5, 7, 0, 0, 3, 3));

bool Blocked(Unit* unit, void* room, void* target, int32_t tx, int32_t ty) noexcept {
	using namespace d2r::rva;
	int32_t sx, sy;
	if (!d2r::UnitXY(unit, &sx, &sy)) {
		return false;
	}
	// Nearest to the caster per class, over both sets of adjacent rooms. Equal distances keep the first.
	Unit* nearest[3] {};
	int32_t best[3] = {INT32_MAX, INT32_MAX, INT32_MAX};
	for (void* center : {room, target}) {
		void** rooms = nullptr;
		uint32_t count = 0;
		d2r::Engine<void (*)(void*, void***, uint32_t*) noexcept>(d2r::sig::NearRooms)(center, &rooms, &count);
		for (uint32_t r = 0; rooms != nullptr && r < count; ++r) {
			for (auto* u = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::RoomFirstUnit)(rooms[r]); u != nullptr;
			     u = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::NextUnitInRoom)(u)) {
				const int32_t id = At<int32_t>(u, UnitClassId);
				if (At<int32_t>(u, UnitType) != 2 || id < BlockXY || id > BlockY) {
					continue;
				}
				const int32_t d = d2r::Engine<int32_t (*)(Unit*, Unit*) noexcept>(d2r::sig::UnitDistance)(unit, u);
				if (d < best[id - BlockXY]) {
					best[id - BlockXY] = d;
					nearest[id - BlockXY] = u;
				}
			}
		}
	}
	for (int i = 0; i < 3; ++i) {
		int32_t x, y;
		if (!nearest[i] || !d2r::UnitXY(nearest[i], &x, &y) ||
		    !Crosses(BlockXY + i, best[i], x, y, sx, sy, tx, ty)) {
			continue;
		}
		// Crossing a marker only matters if the path or the 3x3 landing box collides.
		g_markerChecks.fetch_add(1);
		if (d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t, uint32_t) noexcept>(d2r::sig::UnitCollidesAt)(
		        unit, tx, ty, Mask)) {
			return true;
		}
		const auto at = d2r::Engine<uint64_t (*)(void*, int32_t, int32_t, uint16_t) noexcept>(d2r::sig::CollisionAt);
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				if (at(target, tx + dx, ty + dy, Mask)) {
					return true;
				}
			}
		}
		return false;
	}
	return false;
}

parts::CountersReg g_markerCounters(15, [](char* out, size_t size) noexcept {
	std::snprintf(out, size, "teleport marker checks %u, refused %u", g_markerChecks.load(), g_markerRefusals.load());
});

}  // namespace

namespace pd2r::skills {

// D2R's srvdo 27 handles all but the three PD2 marker levels (0 refuses, 2 checks collision).
// PD2's Hell-only level list (0x105de86c) is never filled, so it is left out.
// shortcut: PD2's "TeleportBlocked" chat line on a Teleport 0 refusal is left out: no ported level has Teleport 0.
// Upgrade when one does.
auto TeleportCore(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> bool {
	using namespace d2r::rva;
	if (d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(unit, DisableTele) != nullptr) {
		return false;
	}
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit);
	const int32_t area = room ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : 0;
	if (area == 189 || area == 194 || area == 212) {  // PD2 Teleport 3, stored as 1 in D2R
		int32_t xy[2] {};
		if (!d2r::Engine<int32_t (*)(Game*, Unit*, int32_t*, int32_t*) noexcept>(d2r::sig::SkillTargetXY)(
		        game, unit, &xy[0], &xy[1])) {
			return false;
		}
		const int32_t size = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitSize)(unit);
		auto* target = d2r::Engine<void* (*)(void*, int32_t*, int32_t, uint32_t, int32_t) noexcept>(
		    d2r::sig::TeleportFreePoint)(room, xy, size, Mask, 0);
		if (target && Blocked(unit, room, target, xy[0], xy[1])) {
			g_markerRefusals.fetch_add(1);
			return false;
		}
		// Same final call as srvdo 27, with the adjusted destination PD2 tested.
		return d2r::Engine<int32_t (*)(Game*, Unit*, void*, int32_t, int32_t, int32_t, int32_t) noexcept>(
		           d2r::sig::TeleportUnit)(game, unit, nullptr, xy[0], xy[1], 0, 0) != 0;
	}
	return VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable, SrvDoTeleport)(game, unit, skillId, level) != 0;
}

// PD2's debuff on one mastery stat: -(reduction + mastery% of it), the scaled part truncated (0x1037c4c0), so a
// mastery doesn't win the damage back.

}  // namespace pd2r::skills

namespace {

// PD2's debuff on one mastery stat: -(reduction + mastery% of it), the scaled part truncated (0x1037c4c0), so a
// mastery doesn't win the damage back.
constexpr auto TeleportDebuff(int32_t reduction, int32_t mastery) noexcept -> int32_t {
	const double scaled = static_cast<double>(mastery) * reduction / 100.0;
	return -((scaled > 2147483647.0 ? INT32_MAX : static_cast<int32_t>(scaled)) + reduction);
}

static_assert(TeleportDebuff(49, 0) == -49);

static_assert(TeleportDebuff(30, 50) == -45);   // a 50% mastery is lowered by half as much again

static_assert(TeleportDebuff(25, -10) == -23);  // -2.5 truncates to -2

// PD2 srvdo 155: the core, then a ring of calc2 srvmissilea at the new point (LucionBlink's nova), then aurastate
// (teleportdebuff) for auralencalc frames with each mastery lowered by Param2 - calc1 (TeleportDebuff). Named Pd2
// because rva::SrvDoTeleport is D2R's slot number.
// shortcut: an extended list's new timer is not sent to the client (PD2 sends packet 0x83), as for Blood Warp.
// Upgrade if the client's debuff runs out early in play.

// PD2 srvdo 155: the core, then a ring of calc2 srvmissilea at the new point (LucionBlink's nova), then aurastate
// (teleportdebuff) for auralencalc frames with each mastery lowered by Param2 - calc1 (TeleportDebuff). Named Pd2
// because rva::SrvDoTeleport is D2R's slot number.
// shortcut: an extended list's new timer is not sent to the client (PD2 sends packet 0x83), as for Blood Warp.
// Upgrade if the client's debuff runs out early in play.
auto SrvDoPd2Teleport(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr || !TeleportCore(game, unit, skillId, level)) {
		return 0;
	}
	int32_t x = 0, y = 0;
	d2r::UnitXY(unit, &x, &y);
	const int32_t count = d2r::EvalCalc(game, unit, skill, SkCalc2, skillId, level);
	const int32_t missile = At<int16_t>(skill, SkSrvMissileA);
	int32_t created = 0;
	if (count > 0 && d2r::ValidMissile(dataFlag, missile)) {
		created = ServerRing(game, unit, missile, x, y, count, skillId, level);
	}
	const int32_t state = At<int16_t>(skill, SkAuraState);
	const int32_t frames = state > 0 ? d2r::EvalCalc(game, unit, skill, SkAuraLenCalc, skillId, level) : 0;
	const int32_t reduction = At<int32_t>(skill, SkParam2) - d2r::EvalCalc(game, unit, skill, SkCalc1, skillId, level);
	int32_t mastery[std::size(Masteries)] {}, debuff[std::size(Masteries)] {};
	const char* list = "none";
	if (frames > 0) {  // PD2's state helper refuses a length under 1
		const auto unitStat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
		for (size_t i = 0; i < std::size(Masteries); i++) {
			mastery[i] = unitStat(unit, Masteries[i], 0);
			debuff[i] = TeleportDebuff(reduction, mastery[i]);
		}
		list = TimedStatList(dataFlag, unit, unit, skillId, level, frames, state,
		                     {{Masteries[0], debuff[0]}, {Masteries[1], debuff[1]}, {Masteries[2], debuff[2]},
		                      {Masteries[3], debuff[3]}});
	}
	return 1;
}

// --- Blood Warp (PD2 srvdofunc 157 -> router 190, srvstfunc 66 -> 80, cltstfunc 56 -> 63) --------------------------
// Read from ProjectDiablo.dll: srvdo 157 at 0x103b1aa0, srvst 66 at 0x103b6460, cltst 56 at 0x103acda0
// (docs/research/skills/w12-blood-warp.md). The cast costs life and never kills; the cost comes back as hpregen.

}  // namespace

PD2R_ROUTE(5, Teleport, SrvDoPd2Teleport)
PD2R_ROUTE(6, Blink, SrvDoPd2Teleport)
PD2R_ROUTE(7, LucionBlink, SrvDoPd2Teleport)
PD2R_ROUTE(8, MonBloodwarp, SrvDoPd2Teleport)
