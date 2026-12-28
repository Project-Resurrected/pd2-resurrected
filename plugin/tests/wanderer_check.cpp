// Two event-14 games reuse even the game allocation. All deaths here allow treasure and lack BossState.
// Then one game with three bosses alive at the same time (#3990).
#include "maps/wanderer_boss.h"

#include <cstdio>

namespace {
alignas(8) uint8_t gameBytes[d2r::rva::GameCounters + 4 * sizeof(int32_t)] {};

// One value per key: the last two bits tell the keys of wanderer_boss.h apart
int32_t* Counter(uint8_t* counters, uint32_t* key) noexcept {
	return reinterpret_cast<int32_t*>(counters) + (*key & 3);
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

	// Three Wanderers left before the first boss died. Twice, so a paid boss gives its place back.
	for (uint32_t first : {50u, 60u}) {
		for (uint32_t id = first; id < first + 3; ++id) {
			wanderer::RecordBoss(game, id);
		}
		for (uint32_t id : {first + 1, first, first + 2}) {
			if (!wanderer::ClaimBoss(game, id) || wanderer::ClaimBoss(game, id)) {
				std::printf("FAIL boss %u of three alive should claim its reward once\n", id);
				return 1;
			}
		}
	}
	return 0;
}
