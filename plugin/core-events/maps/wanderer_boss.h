#pragma once

#include "pd2_engine.h"

namespace wanderer {

// The SDK death event has no session generation. Keep the IDs in the game's counters
// like the map event itself, so leaving a live boss behind discards its reward.
// One slot per boss: the event sends up to three Wanderers, and their bosses can be alive together (#3990).
inline constexpr uint32_t BossSlots = 3;

inline auto BossCounter(d2r::Game* game, uint32_t slot) noexcept -> int32_t* {
	uint32_t key = 0x44574230 + slot;  // DWB0-DWB2
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

// Takes the first free slot. With none left (more Wanderers than the event sends) the last slot's boss gives way.
inline void RecordBoss(d2r::Game* game, uint32_t id) noexcept {
	for (uint32_t slot = 0; slot < BossSlots; ++slot) {
		auto* boss = BossCounter(game, slot);
		if (boss != nullptr && (*boss == 0 || slot + 1 == BossSlots)) {
			*boss = static_cast<int32_t>(id);
			return;
		}
	}
}

inline bool ClaimBoss(d2r::Game* game, uint32_t id) noexcept {
	for (uint32_t slot = 0; id != 0 && slot < BossSlots; ++slot) {
		auto* boss = BossCounter(game, slot);
		if (boss != nullptr && static_cast<uint32_t>(*boss) == id) {
			*boss = 0;
			return true;
		}
	}
	return false;
}

}  // namespace wanderer
