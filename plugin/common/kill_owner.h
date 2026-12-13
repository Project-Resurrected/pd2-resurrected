// core-rules, core-events: server kill credit for LAN progression and invader death rolls.
#pragma once

#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/lifecycle_events.h>

namespace pd2::lan {

// The SDK supplies a killer identity but no summon owner. PD2 0x3749f0 follows the monster AI link
// and the native missile handle. Two links cover a projectile fired by a summon.
inline auto PlayerOwner(d2r::Game* game, D2RL::Lifecycle::UnitIdentity killer) noexcept -> d2r::Unit* {
	using D2RL::Lifecycle::UnitType;
	using d2r::At;
	using d2r::Game;
	using d2r::Unit;
	const auto find = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit);
	if (!game || !find || killer.id == D2RL::Lifecycle::InvalidUnitId ||
	    (killer.type != UnitType::Player && killer.type != UnitType::Monster && killer.type != UnitType::Missile)) {
		return nullptr;
	}
	auto* unit = find(game, static_cast<int32_t>(killer.type), killer.id);
	for (int depth = 0; unit && depth < 2; ++depth) {
		const auto type = static_cast<UnitType>(At<int32_t>(unit, d2r::rva::UnitType));
		if (type == UnitType::Player) return unit;
		if (type != UnitType::Monster && type != UnitType::Missile) return nullptr;
		Unit* owner = nullptr;
		if (type == UnitType::Monster) {
			// D2R AI owner getter (0x4a53c0). This link is independent of flag-ex 0x400.
			constexpr int MonDataAi = 0x30, AiGame = 0x60, AiOwnerId = 0x68, AiOwnerType = 0x6c;
			const auto* data = At<const uint8_t*>(unit, d2r::rva::UnitData);
			const auto* ai = data ? At<const uint8_t*>(data, MonDataAi) : nullptr;
			if (ai && At<Game*>(ai, AiGame) == game) {
				const auto ownerType = At<int32_t>(ai, AiOwnerType);
				const auto id = At<uint32_t>(ai, AiOwnerId);
				if ((ownerType == 0 || ownerType == 1) && id != D2RL::Lifecycle::InvalidUnitId) {
					owner = find(game, ownerType, id);
				}
			}
		}
		// MissileOwner checks flag-ex 0x400 before reading the handle. Never trust unflagged fields.
		if (!owner) {
			const auto nativeOwner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner);
			if (!nativeOwner) return nullptr;
			owner = nativeOwner(game, unit);
		}
		unit = owner;
	}
	return unit && At<int32_t>(unit, d2r::rva::UnitType) == 0 ? unit : nullptr;
}

}  // namespace pd2::lan
