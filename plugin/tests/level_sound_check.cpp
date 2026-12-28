// The sound ids of packet 0x2c (#3778): every sounds.txt row comes back as itself, and none is one of D2R's own messages.
#include "level_fx.h"

#include <cstdio>

int main() {
	constexpr int32_t LastMessage = 0x68;  // D2R's client (0x106390) acts on ids up to this one
	int failed = 0;
	for (int32_t row = 1; row < LowRowMark; ++row) {
		const int32_t id = SoundId(row);
		failed += id <= LastMessage || id > 0xffff || SoundRow(id) != row;
	}
	for (int32_t message = 0; message <= LastMessage; ++message) {
		failed += SoundRow(message) != 0;
	}
	// The Catalyst altar's shards and the Spire of Darkness: quest_hellforge_smash and quest_hellforge_soul_1
	failed += SoundId(0x23) != 0x8023 || SoundId(0x24) != 0x8024 || SoundId(0xa78) != 0xa78;
	std::printf(failed == 0 ? "PASS level sounds\n" : "FAIL level sounds: %d\n", failed);
	return failed == 0 ? 0 : 1;
}
