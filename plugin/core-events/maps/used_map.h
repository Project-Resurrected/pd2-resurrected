// The quality and forcing marker of the map a game has open, kept until its first room rolls the event (map_events.cpp).
#pragma once

#include "pd2_engine.h"

#include <cstdint>

namespace used_map {

struct Map {
	int32_t quality;  // the D2R item quality, 0 for no map
	bool forced;      // a Catalyst Shard's marker
};

inline constexpr int32_t ForcedBit = 0x100;  // above every item quality

// One of the game's own counters, as the event it leads to: no other game sees it and a new game starts without it.
// A lookup may insert and move the others, so no pointer is kept across another call.
inline auto Slot(d2r::Game* game) noexcept -> int32_t* {
	uint32_t key = 0x4d51414c;  // 'MQAL'
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

inline void Store(d2r::Game* game, int32_t value) noexcept {
	if (int32_t* slot = Slot(game); slot != nullptr) {
		*slot = value;
	}
}

// Runs `use`, D2R's own use of `map`, and returns whether that used the map up. The map is kept first, as its item is
// gone by the time a room could ask. A refused one (a map is open already, a gate) puts back what the game had.
template <class Use, class UsedUp>
auto Open(d2r::Game* game, Map map, Use use, UsedUp usedUp) noexcept -> bool {
	const int32_t* slot = Slot(game);
	const int32_t before = slot != nullptr ? *slot : 0;
	Store(game, map.quality | (map.forced ? ForcedBit : 0));
	use();
	const bool used = usedUp();
	if (!used) {
		Store(game, before);
	}
	return used;
}

// The open map, once: quality 0 when the game's map was opened another way
inline auto Take(d2r::Game* game) noexcept -> Map {
	const int32_t* slot = Slot(game);
	const int32_t value = slot != nullptr ? *slot : 0;
	Store(game, 0);
	return {value & ~ForcedBit, (value & ForcedBit) != 0};
}

}  // namespace used_map
