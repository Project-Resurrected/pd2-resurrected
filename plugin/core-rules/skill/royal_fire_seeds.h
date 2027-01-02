#pragma once

#include "common.h"

#include <D2RLPlugin/lifecycle_events.h>

#include <map>
#include <mutex>

namespace pd2r::skills {

class RoyalFireSeeds {
public:
	enum class Side { Server, Client };

	auto Next(Side side, uint32_t id) noexcept -> uint32_t {
		std::lock_guard guard(lock_);
		return Step((side == Side::Server ? server_ : client_)[id].seed, id);
	}

	// As Next, but the sequence starts over when the last value is `pause` ms old. Both sides see the same pause, so a side
	// that missed a cast is back in step after it.
	auto Next(Side side, uint32_t id, uint64_t now, uint64_t pause) noexcept -> uint32_t {
		std::lock_guard guard(lock_);
		auto& [seed, at] = (side == Side::Server ? server_ : client_)[id];
		if (now - at >= pause) {
			seed = 0;
		}
		at = now;
		return Step(seed, id);
	}

	auto Listener() noexcept -> D2RL::Lifecycle::GameplayEventListener {
		using namespace D2RL::Lifecycle;
		return {.structSize = GameplayEventListenerSize, .kind = GameplayEventKind::GameLeft,
		        .callback = OnLeave, .userData = this};
	}

private:
	struct Sequence {
		uint32_t seed = 0;
		uint64_t at = 0;
	};

	static auto Step(uint32_t& seed, uint32_t id) noexcept -> uint32_t {
		// PD2 0x103805f0 seeds the first cast from the low 20 bits of the controller ID.
		return seed = seed == 0 ? id & 0xfffff : CastStep(seed);
	}

	static void OnLeave(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void* data) noexcept {
		auto& seeds = *static_cast<RoyalFireSeeds*>(data);
		std::lock_guard guard(seeds.lock_);
		seeds.server_.clear();
		seeds.client_.clear();
	}

	std::mutex lock_;
	std::map<uint32_t, Sequence> server_, client_;
};

}  // namespace pd2r::skills
