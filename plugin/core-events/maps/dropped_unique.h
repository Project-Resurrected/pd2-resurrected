// PD2's maker of a named unique (ProjectDiablo.dll 0x103841d0) clears the row's bit in the game's dropped-uniques mask for
// the make and puts it back after (docs/research/items/ir6-cube-rules.md). D2R's unique roll (0x443910) refuses a named
// row whose bit is set, so without this a unique that already dropped this game is not made.
#pragma once

#include "pd2_engine.h"

#include <cstdint>

class DroppedUniqueHold {
public:
	DroppedUniqueHold(d2r::Game* game, int32_t row) noexcept
		: word_ {reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(game) + d2r::rva::GameUniquesDropped) + (row >> 5)},
		  bit_ {1u << (row & 31)},
		  before_ {*word_ & bit_} {
		*word_ &= ~bit_;
	}
	~DroppedUniqueHold() noexcept { *word_ = (*word_ & ~bit_) | before_; }
	DroppedUniqueHold(const DroppedUniqueHold&) = delete;
	auto operator=(const DroppedUniqueHold&) -> DroppedUniqueHold& = delete;

private:
	uint32_t* word_;
	uint32_t bit_;
	uint32_t before_;
};
