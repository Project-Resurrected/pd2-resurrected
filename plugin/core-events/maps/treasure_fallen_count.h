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

// All those rolls of this game, by a hit or a death. D2R keeps the monsters of a level nobody is in by class, place and
// life, and makes them again as new units (0x505090 and 0x505d70), so a wounded Fallen's own count is gone when the
// players come back. The event never owes more than PD2's nine for each Fallen it sent.
inline constexpr int32_t RollsPerFallen = 9;
inline auto Paid(d2r::Game* game) noexcept -> int32_t* {
	uint32_t key = 0x46545044;  // 'FTPD'
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

}  // namespace treasure_fallen
