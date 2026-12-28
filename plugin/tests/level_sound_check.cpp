// The sound ids of packet 0x2c (#3778): every sounds.txt row comes back as itself, and none is one of D2R's own messages.
// Each sound is sent once, and a message D2R has waiting on the player stays.
#include "level_fx.h"

#include <cstdio>
#include <cstring>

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
	// A pickup's 0x66 waits with its mark (+0x124 bit 0x400) while the Spire sends two sounds in one frame
	alignas(8) uint8_t unit[0x200] {};
	auto* player = reinterpret_cast<d2r::Unit*>(unit);
	const auto field = [&]<class T>(int at, T value) { std::memcpy(unit + at, &value, sizeof(value)); };
	const auto message = [&] { uint16_t id = 0; std::memcpy(&id, unit + UnitMessage, sizeof(id)); return static_cast<int32_t>(id); };
	const auto to = [&] { d2r::Unit* p = nullptr; std::memcpy(&p, unit + UnitMessageTo, sizeof(p)); return p; };
	for (const uint32_t mark : {0u, 0x400u}) {
		field(UnitMessage, uint16_t {0x66});
		field(UnitMessageTo, static_cast<d2r::Unit*>(nullptr));
		field(0x124, mark);
		uint8_t before[sizeof(unit)];
		std::memcpy(before, unit, sizeof(unit));
		int sent = 0;
		for (const int32_t row : {0xa78, 0x24}) {
			WithMessage(player, SoundId(row), [&] {
				++sent;
				failed += message() != SoundId(row) || to() != player;
			});
		}
		failed += sent != 2 || std::memcmp(before, unit, sizeof(unit)) != 0;
	}
	std::printf(failed == 0 ? "PASS level sounds\n" : "FAIL level sounds: %d\n", failed);
	return failed == 0 ? 0 : 1;
}
