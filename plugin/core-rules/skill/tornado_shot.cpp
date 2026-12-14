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
	d2r::MissileParams p {};
	p.flags = MissileFromOrigin;
	p.owner = p.origin = unit;
	p.missile = At<int16_t>(skill, game ? SkSrvMissileA : SkCltMissileA);
	if (!d2r::ValidMissile(bank, p.missile)) {
		return 0;
	}
	p.skill = SkillId;
	p.skillLevel = level;
	// calc2 uses blvl. Never use the cast level here: bonuses and charges must not add arrows.
	const int count = std::clamp(d2r::api.evalSkillCalc(bank, unit, At<int32_t>(skill, SkCalc2), SkillId, level), 1, 3);
	d2r::api.setUnitSkillFlag(unit, 1);
	if (game) {
		p.callback = MissileCallbackDamagePercent;
		p.callbackArg = d2r::EvalCalc(game, unit, skill, SkCalc1, SkillId, level);
	}
	bool fired = false;
	for (int i = 0; i < count; ++i) {
		auto shot = p;
		const auto path = Aim(dx, dy, distance, 2 * i - (count - 1));
		shot.targetX = start.x + path.offset.x;
		shot.targetY = start.y + path.offset.y;
		Unit* arrow = game ? d2r::api.createMissile(game, &shot) : d2r::api.clientCreateMissile(&shot, 0);
		if (arrow) {
			// Each non-bouncing primary owns its own release point, even after the next cast.
			const auto aim = Pack({shot.targetX, shot.targetY}, path.heading);
			d2r::Engine<void (*)(Unit*, int32_t) noexcept>(SetMissileBounces)(arrow, aim);
			fired = true;
		}
	}
	return fired ? 1 : 0;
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
