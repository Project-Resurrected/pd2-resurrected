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
		auto& seed = (side == Side::Server ? server_ : client_)[id];
		// PD2 0x103805f0 seeds the first cast from the low 20 bits of the controller ID.
		seed = seed == 0 ? id & 0xfffff : CastStep(seed);
		return seed;
	}

	auto Listener() noexcept -> D2RL::Lifecycle::GameplayEventListener {
		using namespace D2RL::Lifecycle;
		return {.structSize = GameplayEventListenerSize, .kind = GameplayEventKind::GameLeft,
		        .callback = OnLeave, .userData = this};
	}

private:
	static void OnLeave(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void* data) noexcept {
		auto& seeds = *static_cast<RoyalFireSeeds*>(data);
		std::lock_guard guard(seeds.lock_);
		seeds.server_.clear();
		seeds.client_.clear();
	}

	std::mutex lock_;
	std::map<uint32_t, uint32_t> server_, client_;
};

}  // namespace pd2r::skills
