#pragma once

#include "pd2_engine.h"

#include <atomic>

namespace d2r {

struct HostGame {
	Game* game;
	uint16_t id;
	uint64_t key;
};

// The live game with this id (an SDK event's game id), or an empty one: ids are reused, so the game must hold it too.
inline auto HostGameById(uint16_t id) noexcept -> HostGame {
	const auto keyOf = Engine<uint64_t (*)(uint16_t) noexcept>(sig::GameKey);
	const auto byKey = Engine<Game* (*)(uint64_t) noexcept>(sig::GameById);
	const uint64_t key = keyOf != nullptr && byKey != nullptr ? keyOf(id) : 0;
	auto* game = key != 0 ? byKey(key) : nullptr;
	return game != nullptr && At<uint16_t>(game, rva::GameIdField) == id ? HostGame{game, id, key} : HostGame{};
}

// Offline and on a TCP/IP host there is one authoritative game in this process.
// Resolve it afresh so a cached ID can never leave the caller with an old pointer.
inline auto FindHostGame() noexcept -> HostGame {
	static std::atomic<uint16_t> lastId {0};
	if (const auto current = HostGameById(lastId.load()); current.game != nullptr) {
		return current;
	}
	for (uint16_t id = 1; id <= 0x400; ++id) {  // GameKey accepts IDs 1 to 0x400.
		if (const auto current = HostGameById(id); current.game != nullptr) {
			lastId.store(id);
			return current;
		}
	}
	return {};
}

// Game thread: every live game, for work that is done per game (#2141).
template <class Fn>
void ForEachHostGame(Fn fn) noexcept {
	for (uint16_t id = 1; id <= 0x400; ++id) {
		if (const auto current = HostGameById(id); current.game != nullptr) {
			fn(current);
		}
	}
}

}  // namespace d2r
