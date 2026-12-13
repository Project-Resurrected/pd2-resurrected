// Host work may outlive a connection. Carry only the peers present at submission,
// then resolve them again on the game thread. No player id comes from a client.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/network.h>

#include <array>
#include <cstdint>

namespace event_players {

struct Session {
	uint64_t generation {};
	uint32_t localId {};
	D2RL::PlayerHandle local {};
	std::array<D2RL::Network::PeerHandle, 8> peers {};

	void Join(D2RL::Network::PeerHandle peer) noexcept {
		if (!generation || !peer) return;
		for (auto p : peers) if (p == peer) return;
		for (auto& p : peers) {
			if (!p) {
				p = peer;
				return;
			}
		}
	}

	void Leave(D2RL::Network::PeerHandle peer) noexcept {
		for (auto& p : peers) if (p == peer) p = 0;
	}

	// The caller must first verify the item's native owner against the acting
	// unit. The same runtime item in an SDK inventory proves which handle to use.
	template<class Resolve, class Contains>
	auto Owner(const Session& now, uint32_t actor, Resolve resolve, Contains contains) const noexcept -> D2RL::PlayerHandle {
		if (!generation || generation != now.generation || localId != now.localId) return {};
		if (actor == localId) return local && local == now.local && contains(local) ? local : D2RL::InvalidPlayerHandle;
		for (size_t i = 0; i < peers.size(); ++i) {
			if (!peers[i] || peers[i] != now.peers[i]) continue;
			const auto player = resolve(peers[i]);
			if (player && player != now.local && contains(player)) return player;
		}
		return {};
	}
};

auto Current() noexcept -> Session;
auto Resolve(D2RL::Network::PeerHandle peer) noexcept -> D2RL::PlayerHandle;
auto Install(const D2RL::PluginContext*, const D2RL::InventoryService*, const D2RL::ThreadService*) noexcept -> bool;

}  // namespace event_players
