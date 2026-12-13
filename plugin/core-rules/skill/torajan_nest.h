#pragma once

#include <D2RLPlugin/lifecycle_events.h>

#include <cstdint>
#include <map>
#include <mutex>

// One authoritative game per process. The UI thread delivers GameLeft, so the cast holds
// the same lock through the spawn and charges the nest only on success.
struct TorajanNests {
	std::mutex mutex;

	auto Count(const void* game, uint32_t id, int32_t frame) -> uint32_t& {
		auto& nest = counts[{game, id}];
		if (frame < nest.frame) nest.count = 0;  // fallback if lifecycle registration failed
		nest.frame = frame;
		return nest.count;
	}

	auto Listener() noexcept -> D2RL::Lifecycle::GameplayEventListener {
		using namespace D2RL::Lifecycle;
		return {.structSize = GameplayEventListenerSize, .kind = GameplayEventKind::GameLeft,
		        .callback = GameLeft, .userData = this};
	}

private:
	struct Nest {
		uint32_t count;
		int32_t frame;
	};
	std::map<std::pair<const void*, uint32_t>, Nest> counts;

	static void GameLeft(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void* data) noexcept {
		auto& nests = *static_cast<TorajanNests*>(data);
		std::lock_guard lock(nests.mutex);
		nests.counts.clear();
	}
};
