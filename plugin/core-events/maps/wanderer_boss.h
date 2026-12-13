#pragma once

#include "pd2_engine.h"

namespace wanderer {

// The SDK death event has no session generation. Keep the ID in the game's counters
// like the map event itself, so leaving a live boss behind discards its reward.
inline auto BossCounter(d2r::Game* game) noexcept -> int32_t* {
	uint32_t key = 0x44574253;  // DWBS
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

inline void RecordBoss(d2r::Game* game, uint32_t id) noexcept {
	if (auto* boss = BossCounter(game)) {
		*boss = static_cast<int32_t>(id);
	}
}

inline bool ClaimBoss(d2r::Game* game, uint32_t id) noexcept {
	auto* boss = BossCounter(game);
	if (boss == nullptr || id == 0 || static_cast<uint32_t>(*boss) != id) {
		return false;
	}
	*boss = 0;
	return true;
}

}  // namespace wanderer
