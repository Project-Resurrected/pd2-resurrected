// core-rules: a number that names one game for as long as the process runs (#2141). No other plugin may call it: each would
// count for itself.
#pragma once

#include "pd2_engine.h"
#include "sig.h"

#include <atomic>
#include <cstdint>

namespace d2r {

// The first call in a game leaves the next free number in the game's own counters, so a new game has another number, also
// at an old one's address or with its id. Needs sig::GameCounter.
inline auto GameNumber(Game* game) noexcept -> int32_t {
	static std::atomic<int32_t> last {0};
	uint32_t key = 0x474e554d;  // 'GNUM'
	int32_t& number = *Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + rva::GameCounters, &key);
	if (number == 0) {
		number = ++last;
	}
	return number;
}

}  // namespace d2r
