#pragma once

#include "pd2_engine.h"

namespace treasure_fallen {

// The drops a Treasure Fallen made while it was hit (PD2's n). One of the game's own counters, as wanderer_boss.h:
// a new game starts without it and no other game sees it. The key is 'TF' and the unit id's low half.
// A lookup may insert and move the others, so no pointer is kept across another call.
inline auto DropCount(d2r::Game* game, uint32_t unitId) noexcept -> int32_t* {
	uint32_t key = 0x54460000u | (unitId & 0xffffu);
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

}  // namespace treasure_fallen
