// Two games in one process for the checks of state kept per game (#2141): each has its own counters, as in D2R, and a game
// that ends takes them along. Nothing here sends an event of the local player.
#pragma once

#include "pd2_engine.h"
#include "sig.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace two_games {

inline std::map<std::pair<const void*, uint32_t>, int32_t> counters;
inline auto Counter(uint8_t* table, uint32_t* key) noexcept -> int32_t* { return &counters[{table, *key}]; }

struct TestGame {
	alignas(8) std::array<uint8_t, d2r::rva::GameCounters + 8> bytes {};
	operator d2r::Game*() noexcept { return reinterpret_cast<d2r::Game*>(bytes.data()); }
	void Frame(int32_t frame) noexcept { std::memcpy(bytes.data() + d2r::rva::GameFrame, &frame, sizeof(frame)); }
	// The game ends and a new one is made at the same address
	void Recreate() noexcept {
		std::erase_if(counters, [&](const auto& c) { return c.first.first == bytes.data() + d2r::rva::GameCounters; });
		bytes = {};
	}
};
inline TestGame first, second;

struct TestUnit {
	alignas(8) std::array<uint8_t, 0x400> bytes {};
	operator d2r::Unit*() noexcept { return reinterpret_cast<d2r::Unit*>(bytes.data()); }
	template <class T>
	void Put(int at, T value) noexcept { std::memcpy(bytes.data() + at, &value, sizeof(value)); }
	TestUnit(d2r::Game* game, int32_t type, uint32_t id) noexcept {
		Put(d2r::rva::UnitGame, game);
		Put(d2r::rva::UnitType, type);
		Put(d2r::rva::UnitIdField, id);
	}
};

template <class Fn>
void Bind(sigscan::Entry& entry, Fn fn) noexcept {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

inline void Check(bool ok, const char* name) noexcept {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}

}  // namespace two_games
