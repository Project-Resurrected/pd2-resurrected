#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace pd2::lucion {

class ClientDashes {
	struct Dasher {
		const void* unit;
		uint16_t targetX, targetY;
	};
	std::array<Dasher, 8> armed {};
	std::size_t oldest = 0;
	std::atomic<bool> resetPending {false};

public:
	// The SDK notifies the UI thread. Only the dash client touches the slots.
	void gameLeft() noexcept { resetPending.store(true); }

	template<class Velocity, class StartRing, class LandingRing>
	void frame(const void* unit, uint16_t targetX, uint16_t targetY, bool active, bool arrived,
	           Velocity velocity, StartRing startRing, LandingRing landingRing) noexcept {
		if (resetPending.exchange(false)) {
			armed = {};
			oldest = 0;
		}
		auto slot = std::find_if(armed.begin(), armed.end(), [&](const Dasher& d) { return d.unit == unit; });
		if (active && (slot == armed.end() || slot->targetX != targetX || slot->targetY != targetY)) {
			velocity();
			startRing();
			if (slot == armed.end()) {
				slot = std::find_if(armed.begin(), armed.end(), [](const Dasher& d) { return !d.unit; });
			}
			if (slot == armed.end()) slot = armed.begin() + (oldest++ % armed.size());
			*slot = {unit, targetX, targetY};
		} else if (slot != armed.end() && arrived) {
			*slot = {};
			landingRing();
		}
	}
};

}  // namespace pd2::lucion
