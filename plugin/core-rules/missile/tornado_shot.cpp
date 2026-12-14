// Both simulations follow the captured aim point. Only the host creates damaging arrows.
#include "shared.h"
#include "../skill/registry.h"
#include "tornado_shot.h"

namespace {
using namespace pd2::tornado;

auto Burst(Game* game, Unit* arrow) noexcept -> bool {
	using namespace d2r::rva;
	Point here {};
	const int aim = MissileInt(MissileBounces, arrow);
	if (!aim || !d2r::UnitXY(arrow, &here.x, &here.y) || !Reached(aim, here)) {
		return false;
	}
	// Consume once even when the client steps a partial frame.
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(SetMissileBounces)(arrow, 0);
	Unit* owner = game ? d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(MissileOwner)(game, arrow)
	                   : d2r::Engine<Unit* (*)(Unit*) noexcept>(ClientMissileOwner)(arrow);
	const auto bank = game ? d2r::DataFlag(game) : d2r::api.unitDataFlag(arrow);
	const int id = MissileInt(MissileSkill, arrow);
	const auto* skill = d2r::api.getSkillRecord(bank, id);
	if (!owner || !skill) {
		return true;
	}
	const int col = game ? SkSrvMissileA : SkCltMissileA;
	d2r::MissileParams p {};
	p.flags = MissileAtXY | MissileAimOffset;
	p.x = here.x;
	p.y = here.y;
	p.owner = owner;
	p.skill = id;
	p.skillLevel = MissileInt(MissileLevel, arrow);
	if (!game) {
		// Anchor the client arrows to the stationary vortex. HD interpolates Magic Arrow
		// from its owner, which would draw all five leaving the bow a second time.
		// The server always keeps the Amazon as owner for damage and hit checks.
		p.missile = At<int16_t>(skill, col + 4);
		if (d2r::ValidMissile(bank, p.missile)) {
			if (auto* vortex = d2r::api.clientCreateMissile(&p, 0)) {
				// The HD particles keep spinning and fading after emission stops. Legacy
				// has no particle tail, so let the sprite run for its full table duration.
				if (UsesHdParticles()) {
					constexpr int EmissionFrames = 2;
					d2r::Engine<void (*)(Unit*, int32_t) noexcept>(SetMissileFramesLeft)(vortex, EmissionFrames);
				}
				p.owner = vortex;
			}
		}
	}
	p.missile = At<int16_t>(skill, col + 2);
	if (!d2r::ValidMissile(bank, p.missile)) {
		return true;
	}
	if (game) {
		p.flags |= MissileNotTriggering;
		p.callback = MissileCallbackDamagePercent;
		p.callbackArg = d2r::EvalCalc(game, owner, skill, SkCalc1, id, p.skillLevel);
		// Keep every spoke on this cast's NextHit key, even if another shot has already left the bow.
		p.sourceKey = MissileInt(UnitStateKey, arrow);
	}
	for (int i = 0; i < SecondaryCount; ++i) {
		const Point dir = Spoke(Heading(aim), i);
		p.targetX = dir.x;
		p.targetY = dir.y;
		if (game) {
			d2r::api.createMissile(game, &p);
		} else if (auto* shard = d2r::api.clientCreateMissile(&p, 0)) {
			// Native LastCollide starts with the visual owner. Keep the vortex for HD
			// interpolation but skip the archer on the way back, as the server does.
			if (auto* data = At<uint8_t*>(shard, UnitData)) {
				*reinterpret_cast<int32_t*>(data + MdLastHitType) = At<int32_t>(owner, UnitType);
				*reinterpret_cast<uint32_t*>(data + MdLastHitId) = At<uint32_t>(owner, UnitIdField);
			}
		}
	}
	return true;
}

auto Fly(Game* game, Unit* arrow) noexcept -> int64_t {
	using namespace d2r::rva;
	if (Burst(game, arrow)) {
		return d2r::Engine<int64_t (*)(Game*, Unit*, Unit*, int32_t) noexcept>(MissileSrvEnd)(game, arrow, nullptr, 1);
	}
	return d2r::Engine<MissileSrvDoFn>(MissileSrvDoDefault)(game, arrow);
}

void Draw(Unit* arrow, float partFrame) noexcept {
	using namespace d2r::rva;
	if (Burst(nullptr, arrow)) {
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(SetMissileFramesLeft)(arrow, 0);
	}
	d2r::Engine<MissileCltDoFn>(MissileCltDoDefault)(arrow, partFrame);
}
}  // namespace

PD2R_SLOT(71, MissileSrvDo, 48, static_cast<MissileSrvDoFn>(Fly), "tornado shot")
PD2R_SLOT(72, MissileCltDo, 81, static_cast<MissileCltDoFn>(Draw), "tornado shot")
