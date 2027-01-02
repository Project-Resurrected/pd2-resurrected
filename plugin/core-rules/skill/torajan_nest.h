#pragma once

#include "pd2_engine.h"
#include "sig.h"

#include <cstdint>

// The monsters a nest has spawned: one of the game's own counters, so a new game starts without it and no other game sees
// it (#2141). The key is a tag byte and the nest's 24-bit unit id, as Infernal Descent's.
// A lookup may insert and move the others, so no reference is kept across another call.
inline auto NestCount(d2r::Game* game, uint32_t unitId) noexcept -> int32_t& {
	uint32_t key = 0x4c000000u | (unitId & 0xffffffu);
	return *d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}
