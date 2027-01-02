// A missile that passes through its targets leaves each of them alone for the time of its range, as PD2's does (#3406).
// LastCollide keeps a missile off the unit it just hit. D2R stores one unit (missile data +0x20 / +0x24, set by 0x3bd580,
// read by 0x3be5b0), so with two units inside one missile's footprint the collision takes them in turns, one each frame:
// A, B, A, B. PD2 keeps one timed event (type 0x10) per target (ProjectDiablo.dll 0x1037c1e0, 0x103a9420, 0x103a94a0) until
// hit frame + Range + missile level x LevRange, both from the missile's row, and its table counts on that: Fissure's cracks
// and Strafe's arrows have no NextHit there. Once the event is gone the missile may hit that target again, also the last one.
//
// The server's three calls go through the two functions below: the collision 0x4639a0 tests and stores, the default
// step's unit search 0x467aa0 tests. The targets go into D2R's own Next Hit Delay table (game +0x1aa80) under a key of
// the missile's id, which D2R checks, expires and frees like a cast's entry. No SDK service sees a collision before D2R
// accepts it. Rows with NextHit keep D2R's rule (the owner's choice, docs/research/pd2/next-hit-delay-2011.md).
#include "shared.h"

#include "../item_rules.h"
#include "../skill/registry.h"
#include "sig.h"

namespace missiles {

constexpr int GameHitDelays = 0x1aa80;  // Game: the Next Hit Delay table, as the collision passes it at 0x463a82
constexpr int MsFlags = 0x24, MsRange = 0xbc, MsNextHit = 0x1b0;
constexpr uint8_t LastCollide = 1;      // MsFlags bit 0
constexpr uint32_t MissileKey = 0x80000000u;  // cast ids count up from 1, so a missile's key never meets one

using LastTargetFn = int32_t (*)(Unit* missile, Unit* unit) noexcept;   // 0x3be5b0: 1 for the unit hit last
using KeepTargetFn = void (*)(Unit* missile, Unit* unit) noexcept;      // 0x3bd580
LastTargetFn g_lastTarget = nullptr;
KeepTargetFn g_keepTarget = nullptr;
// All three calls are redirected. Each goes in by itself and stays when a later one fails, and the store without both tests
// would take D2R's own memory away. Until then the two functions below only call D2R's.
bool g_historyOn = false;

auto HitKey(Unit* missile) noexcept -> uint32_t { return MissileKey | At<uint32_t>(missile, d2r::rva::UnitIdField); }

auto AlreadyHit(Unit* missile, Unit* unit) noexcept -> int32_t {
	const int32_t last = g_lastTarget(missile, unit);
	Game* game = missile != nullptr && unit != nullptr ? At<Game*>(missile, d2r::rva::UnitGame) : nullptr;
	if (last != 0 || game == nullptr || !g_historyOn) {
		return last;
	}
	// 1 when nothing blocks the hit
	const int32_t open = d2r::Engine<int32_t (*)(void*, uint32_t, uint32_t, int32_t, int32_t) noexcept>(
	    d2r::sig::HitDelayOpen)(reinterpret_cast<uint8_t*>(game) + GameHitDelays, HitKey(missile),
	                            At<uint32_t>(unit, d2r::rva::UnitIdField), At<int32_t>(unit, d2r::rva::UnitType),
	                            At<int32_t>(game, d2r::rva::GameFrame));
	return open != 0 ? 0 : 1;
}

// The frames PD2 keeps a target. D2R's Range cell is a formula that holds PD2's Range and LevRange, worked out as the missile's
// creation does (0x5377b0). The frames the missile still has do not count, nor does a life its maker set.
auto TargetFrames(Game* game, Unit* missile, const uint8_t* row) noexcept -> int32_t {
	Unit* owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile);
	if (owner == nullptr) {
		return MissileInt(d2r::sig::MissileSrvFrames, missile);  // the formula needs an owner: until the missile ends
	}
	using EvalFn = int32_t (*)(uint32_t, Unit*, Unit*, int32_t, int32_t, int32_t) noexcept;
	return d2r::Engine<EvalFn>(d2r::sig::EvalMissileCalc)(
	    d2r::DataFlag(game), missile, owner, At<int32_t>(row, MsRange), MissileInt(d2r::sig::MissileSkill, missile),
	    MissileInt(d2r::sig::MissileLevel, missile));
}

void RememberHit(Unit* missile, Unit* unit) noexcept {
	g_keepTarget(missile, unit);
	if (!g_historyOn) {
		return;
	}
	Game* game = missile != nullptr && unit != nullptr ? At<Game*>(missile, d2r::rva::UnitGame) : nullptr;
	const auto* row = game != nullptr ? d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MissileRecord)(
	                                        d2r::DataFlag(game), At<int32_t>(missile, d2r::rva::UnitClassId))
	                                  : nullptr;
	if (row == nullptr || (At<uint8_t>(row, MsFlags) & LastCollide) == 0 || At<uint8_t>(row, MsNextHit) != 0) {
		return;
	}
	// Events of a frame run in the order they were made (the queue 0x48be80 fills, 0x48cc10 walks), so PD2's is gone when the
	// missile steps on its last frame. The table still blocks on the frame it stores (0x324a50): one frame less.
	const int32_t delay = std::max(TargetFrames(game, missile, row) - 1, 0);
	d2r::Engine<int32_t (*)(void*, uint32_t, uint32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, int32_t) noexcept>(
	    d2r::sig::HitDelayAdd)(reinterpret_cast<uint8_t*>(game) + GameHitDelays, HitKey(missile),
	                           At<uint32_t>(unit, d2r::rva::UnitIdField), At<int32_t>(unit, d2r::rva::UnitType),
	                           At<int32_t>(game, d2r::rva::GameFrame), delay, At<int32_t>(missile, d2r::rva::UnitOwnerType),
	                           At<uint32_t>(missile, d2r::rva::UnitOwnerId), MissileInt(d2r::sig::MissileSkill, missile));
	// From here the table alone decides on this unit. D2R's own memory has no end, so its type goes and its test finds only a
	// unit the missile was made to skip (0x4620c0, 0x462760, 0x4627d0). The id stays: Blessed Hammer counts hits by it.
	if (auto* data = At<uint8_t*>(missile, d2r::rva::UnitData); data != nullptr) {
		*reinterpret_cast<int32_t*>(data + d2r::rva::MdLastHitType) = -1;
	}
}

}  // namespace missiles

auto InstallMissileTargetHistory(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	// the collision's test and store (0x463aae, 0x463abd), and the unit search's test (0x467b5c)
	static constexpr char Collision[] = "49 8b d7 49 8b ce e8 ?? ?? ?? ?? 85 c0 75 2f 49 8b d7 49 8b ce e8 ?? ?? ?? ?? 49 8b ce e8";
	static constexpr char Search[] = "48 8b d5 49 8b cc e8 ?? ?? ?? ?? 85 c0 75 33 4d 85 ff 74 1b";
	bool on = true;
	for (const sigscan::Entry* entry : {&d2r::sig::HitDelayOpen, &d2r::sig::HitDelayAdd, &d2r::sig::MissileRecord,
	                                    &d2r::sig::MissileSrvFrames, &d2r::sig::MissileSkill, &d2r::sig::MissileLevel,
	                                    &d2r::sig::MissileOwner, &d2r::sig::EvalMissileCalc}) {
		on = on && entry->state == sigscan::State::Ok;
	}
	on = on && RedirectCall(context, Collision, 21, reinterpret_cast<uint64_t>(&RememberHit), reinterpret_cast<uint64_t*>(&g_keepTarget)) &&
	     RedirectCall(context, Collision, 6, reinterpret_cast<uint64_t>(&AlreadyHit), reinterpret_cast<uint64_t*>(&g_lastTarget)) &&
	     RedirectCall(context, Search, 6, reinterpret_cast<uint64_t>(&AlreadyHit), reinterpret_cast<uint64_t*>(&g_lastTarget));
	g_historyOn = on;
	plog::Info("missile target history %s", on ? "on" : "FAILED");  // own line: the skills report is full (#2286)
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; missile target history%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallMissileTargetHistory, 890)
