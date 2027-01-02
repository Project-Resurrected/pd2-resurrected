// What the host keeps for each live game and tells only that game's guests (#4172). A record goes with its game and with
// nothing else: the local player's own events say nothing about the other games.
#pragma once

#include "host_game.h"

#include <cstdint>
#include <vector>

namespace game_records {

// A number in the game's own counters. D2R clears those with the game, so one made again at the same address and with the
// same id has another number.
inline auto Number(d2r::Game* game) noexcept -> int32_t {
	static int32_t last = 0;  // game thread only
	uint32_t key = 0x4752454e;  // 'GREN'
	int32_t& number = *d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
	if (number == 0) {
		number = ++last;
	}
	return number;
}

// Find and Of are for the game thread
template <class T>
class Records {
public:
	// The game's record, or null. Records of games that are gone are dropped first.
	auto Find(d2r::Game* game) noexcept -> T* {
		std::erase_if(records_, [](const Record& r) {
			auto* live = d2r::HostGameById(r.id).game;
			return live == nullptr || live != r.game || Number(live) != r.number;
		});
		for (auto& r : records_) {
			if (r.game == game) return &r.value;
		}
		return nullptr;
	}
	// The game's record, made empty when it has none
	auto Of(d2r::Game* game) noexcept -> T& {
		if (auto* found = Find(game)) return *found;
		return records_.emplace_back(game, d2r::At<uint16_t>(game, d2r::rva::GameIdField), Number(game)).value;
	}
	auto Empty() const noexcept -> bool { return records_.empty(); }

private:
	struct Record {
		d2r::Game* game;
		uint16_t id;
		int32_t number;
		T value;
	};
	std::vector<Record> records_;
};

}  // namespace game_records
