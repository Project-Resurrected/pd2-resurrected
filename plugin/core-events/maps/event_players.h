// Host work may outlive a connection. Carry only the peers present at submission,
// then resolve them again on the game thread. No player id comes from a client.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>

#include <array>
#include <cstdint>

namespace d2r {
struct Game;
}

namespace event_players {

// A server without a local player gets no LocalPlayerReady: its first guest opens this session, which serves the guests of
// all its games (#4173). The loader counts a local player's sessions up from 1.
constexpr uint64_t HostedGeneration = UINT64_MAX;
constexpr size_t MaxGuests = 64;  // eight full games

struct Session {
	uint64_t generation {};
	uint32_t localId {};
	D2RL::PlayerHandle local {};
	std::array<D2RL::Network::PeerHandle, MaxGuests> peers {};
	std::array<uint64_t, MaxGuests> connections {};
	uint64_t sequence {};

	auto Hosted() const noexcept -> bool { return generation == HostedGeneration; }

	auto Same(const Session& now, size_t i) const noexcept -> bool {
		return generation && generation == now.generation && peers[i] && peers[i] == now.peers[i] &&
		       connections[i] == now.connections[i];
	}

	void Join(D2RL::Network::PeerHandle peer) noexcept {
		if (!generation || !peer) return;
		for (auto p : peers) if (p == peer) return;
		for (size_t i = 0; i < peers.size(); ++i) {
			if (!peers[i]) {
				peers[i] = peer;
				connections[i] = ++sequence;
				return;
			}
		}
	}

	void Leave(D2RL::Network::PeerHandle peer) noexcept {
		for (auto& p : peers) if (p == peer) p = 0;
	}

	// The caller must first verify the item's native owner against the acting unit. That very item (IsUnit) in an SDK
	// inventory proves which handle to use.
	template<class Resolve, class Contains>
	auto Owner(const Session& now, uint32_t actor, Resolve resolve, Contains contains) const noexcept -> D2RL::PlayerHandle {
		if (!generation || generation != now.generation || localId != now.localId) return {};
		if (actor == localId) return local && local == now.local && contains(local) ? local : D2RL::InvalidPlayerHandle;
		for (size_t i = 0; i < peers.size(); ++i) {
			if (!Same(now, i)) continue;
			const auto player = resolve(peers[i]);
			if (player && player != now.local && contains(player)) return player;
		}
		return {};
	}
};

// Game thread: whether the SDK's item is this very unit. Every game counts its unit ids from the start, so another game's
// guest can hold an item with the same id (#4173).
inline auto IsUnit(const D2RL::PluginContext* context, const D2RL::ItemService& items, D2RL::ItemHandle item, const void* unit) noexcept
	-> bool {
	struct Same {
		const void* unit;
		bool yes;
	} same {unit, false};
	return unit != nullptr &&
	       items.editNativeItem(context, item, [](const D2RL::PluginContext*, void* native, void* user) noexcept {
		       auto& s = *static_cast<Same*>(user);
		       s.yes = native == s.unit;
	       }, &same) == D2RL::Items::Result::Success && same.yes;
}

auto Send(D2RL::Network::PeerHandle peer, uint16_t message, const void* data, uint32_t size) noexcept -> bool;
auto Current() noexcept -> Session;
auto Resolve(D2RL::Network::PeerHandle peer) noexcept -> D2RL::PlayerHandle;
// Game thread: the guest's own game (common/player_game.h); null when several are live and its game cannot be told
auto GameOf(D2RL::Network::PeerHandle peer) noexcept -> d2r::Game*;
auto LocalGame() noexcept -> d2r::Game*;  // the same for the local player
auto Left(D2RL::Network::PeerHandle peer) noexcept -> bool;
auto OnGameThread(D2RL::Threads::Callback callback, void* user) noexcept -> void;
auto Install(const D2RL::PluginContext*, const D2RL::InventoryService*, const D2RL::ThreadService*) noexcept -> bool;

}  // namespace event_players
