// Two event-14 games reuse even the game allocation. All deaths here allow treasure and lack BossState.
#include "maps/wanderer_boss.h"

#include <cstdio>

namespace {
alignas(8) uint8_t gameBytes[d2r::rva::GameCounters + sizeof(int32_t)] {};

int32_t* Counter(uint8_t* counters, uint32_t*) noexcept {
	return reinterpret_cast<int32_t*>(counters);
}
}

int main() {
	d2r::sig::GameCounter.address = reinterpret_cast<uint64_t>(&Counter);
	d2r::sig::GameCounter.state = sigscan::State::Ok;
	auto* game = reinterpret_cast<d2r::Game*>(gameBytes);
	gameBytes[d2r::rva::GameIdField] = 7;
	wanderer::RecordBoss(game, 42);

	// Exit with the boss alive. Only D2R's game storage is reset.
	std::memset(gameBytes, 0, sizeof(gameBytes));
	gameBytes[d2r::rva::GameIdField] = 7;
	if (wanderer::ClaimBoss(game, 42)) {
		std::puts("FAIL unrelated monster inherited the previous boss reward");
		return 1;
	}
	wanderer::RecordBoss(game, 43);
	if (wanderer::ClaimBoss(game, 42) || !wanderer::ClaimBoss(game, 43) || wanderer::ClaimBoss(game, 43)) {
		std::puts("FAIL only the new boss should claim the reward once");
		return 1;
	}
	return 0;
}
