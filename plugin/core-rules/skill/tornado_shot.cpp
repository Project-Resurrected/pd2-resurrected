// A straight arrow needs a release point independent of collision and of the archer's next attack.
// Neither Guided Arrow's steering nor the fixed lifetime of Frozen Orb provides one. Use the existing
// skill and missile registries. The SDK has no service for a missile's per-instance target data.
#include "common.h"
#include "registry.h"
#include "tornado_shot.h"

namespace {
using d2r::At;
using d2r::Game;
using d2r::Unit;
using namespace pd2::tornado;

constexpr int SkillId = 22;  // PD2R, still the same save byte and item skill

auto Launch(Game* game, Unit* unit, int level) noexcept -> int {
	using namespace d2r::rva;
	if (!unit) {
		return 0;
	}
	const auto bank = game ? d2r::DataFlag(game) : d2r::api.unitDataFlag(unit);
	const auto* skill = d2r::api.getSkillRecord(bank, SkillId);
	Point start {}, end {};
	if (!skill || !d2r::UnitXY(unit, &start.x, &start.y) ||
	    !(game ? d2r::api.skillTargetXY(game, unit, &end.x, &end.y)
	           : d2r::api.clientSkillTargetXY(unit, &end.x, &end.y))) {
		return 0;
	}
	const double dx = end.x - start.x, dy = end.y - start.y;
	const double distance = std::hypot(dx, dy);
	if (distance == 0) {
		return 0;
	}
	const double scale = std::min(1.0, 32.0 / distance);
	end = {start.x + static_cast<int>(std::round(dx * scale)), start.y + static_cast<int>(std::round(dy * scale))};
	const Point heading {static_cast<int>(std::round(dx * 32 / distance)), static_cast<int>(std::round(dy * 32 / distance))};
	d2r::MissileParams p {};
	p.flags = MissileFromOrigin;
	p.owner = p.origin = unit;
	p.missile = At<int16_t>(skill, game ? SkSrvMissileA : SkCltMissileA);
	if (!d2r::ValidMissile(bank, p.missile)) {
		return 0;
	}
	p.skill = SkillId;
	p.skillLevel = level;
	p.targetX = end.x;
	p.targetY = end.y;
	d2r::api.setUnitSkillFlag(unit, 1);
	if (game) {
		p.callback = MissileCallbackDamagePercent;
		p.callbackArg = d2r::EvalCalc(game, unit, skill, SkCalc1, SkillId, level);
	}
	Unit* arrow = game ? d2r::api.createMissile(game, &p) : d2r::api.clientCreateMissile(&p, 0);
	if (!arrow) {
		return 0;
	}
	// As in charge_up, the non-bouncing missile owns this scratch field for its entire flight.
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(SetMissileBounces)(arrow, Pack(end, heading));
	return 1;
}

auto Server(Game* game, Unit* unit, int id, int level) noexcept -> int64_t {
	return game && id == SkillId ? Launch(game, unit, level) : 0;
}

auto Client(Unit* unit, int id, int level) noexcept -> int32_t {
	return id == SkillId ? Launch(nullptr, unit, level) : 0;
}
}  // namespace

PD2R_ROUTE(53, SkillId, Server)
PD2R_SLOT(70, CltDo, 129, static_cast<pd2r::skills::CltDoFn>(Client), "tornado shot")
