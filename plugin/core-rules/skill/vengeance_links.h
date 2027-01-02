#pragma once

#include "pd2_engine.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace pd2r::skills {

struct VengeanceLink {
	d2r::Unit* unit;
	uint32_t unitId;
	int32_t game;  // d2r::GameNumber: a new game at an old one's address has another, so it takes no old link (#2141)
	int32_t casterType;
	uint32_t casterId;
	int32_t skillId, level, link;
};

class VengeanceLinks {
public:
	void Add(VengeanceLink link) noexcept {
		// Shortcut: after 256 insertions a still-pending link in the reused slot is lost.
		links[next] = link;
		next = (next + 1) % links.size();
	}

	auto Take(int32_t game, d2r::Unit* unit, uint32_t id) noexcept -> VengeanceLink {
		VengeanceLink due {};
		// Shortcut: without a marker identity, a marker removed without expiry can
		// leave a link for the same unit's next justhit expiry in this game.
		// Start at the oldest slot so the newest exact match wins even after wrap.
		// Retire all records for this address in this game, including superseded IDs.
		for (size_t i = 0; i < links.size(); ++i) {
			auto& entry = links[(next + i) % links.size()];
			if (entry.game == game && entry.unit == unit) {
				if (entry.unitId == id) due = entry;
				entry = {};
			}
		}
		return due;
	}

private:
	std::array<VengeanceLink, 256> links {};
	size_t next = 0;
};

}  // namespace pd2r::skills
