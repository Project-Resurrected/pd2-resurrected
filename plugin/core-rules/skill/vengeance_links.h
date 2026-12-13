#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace d2r {
struct Game;
struct Unit;
}

namespace pd2r::skills {

struct VengeanceLink {
	d2r::Unit* unit;
	uint32_t unitId;
	d2r::Game* game;
	int32_t casterType;
	uint32_t casterId;
	int32_t skillId, level, link;
};

class VengeanceLinks {
public:
	void Reset(bool joined) noexcept {
		links.fill({});
		next = 0;
		active = joined;
	}

	auto Add(VengeanceLink link) noexcept -> bool {
		if (!active) return false;
		// Shortcut: after 256 insertions a still-pending link in the reused slot is lost.
		links[next] = link;
		next = (next + 1) % links.size();
		return true;
	}

	auto Take(d2r::Game* game, d2r::Unit* unit, uint32_t id) noexcept -> VengeanceLink {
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
	bool active = false;
};

}  // namespace pd2r::skills
