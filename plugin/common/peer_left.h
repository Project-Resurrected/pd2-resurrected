// core-rules, core-events, core-ui: which guests left the host's TCP/IP game (#3728). Loader 1.4.0-beta does not tell the
// host: its Disconnected events name no peer, so a table that waits for one keeps every guest who ever joined and fills
// up. A peer handle is never used again.
//
// sendToClient answers StaleHandle for a peer that is no longer connected, on any thread. getPeerPlayer cannot tell: it
// answers NotConnected both for that peer and for a guest whose player is still loading, and only on the game thread.
#pragma once

#include <D2RLPlugin/network.h>

#include <cstdint>

namespace pd2::peers {

namespace net = D2RL::Network;

// No client handler reads this id, so a guest that is still here ignores it.
constexpr uint16_t Probe = 0xffff;

inline auto Left(const D2RL::NetworkService& network, const D2RL::PluginContext* context, net::ChannelHandle channel,
                 net::PeerHandle peer) noexcept -> bool {
	const uint8_t probe = 0;
	return peer != net::InvalidPeerHandle &&
	       network.sendToClient(context, channel, peer, Probe, &probe, sizeof(probe)) == net::Result::StaleHandle;
}

// When a new guest registers: forget(peer) for each listed guest that left. `listed` is a copy made under the table's lock.
// Call this without that lock, since no SDK call runs under one, and take it again in `forget`.
template <class Peers, class Forget>
void ForgetLeft(const D2RL::NetworkService& network, const D2RL::PluginContext* context, net::ChannelHandle channel,
                const Peers& listed, Forget forget) noexcept {
	for (const net::PeerHandle peer : listed) {
		if (Left(network, context, channel, peer)) {
			forget(peer);
		}
	}
}

// True only for a peer that is still connected: what a table keeps when the local player's session starts or ends, for the
// guests of other games in this process (#2141).
inline auto Here(const D2RL::NetworkService& network, const D2RL::PluginContext* context, net::ChannelHandle channel,
                 net::PeerHandle peer) noexcept -> bool {
	const uint8_t probe = 0;
	return peer != net::InvalidPeerHandle &&
	       network.sendToClient(context, channel, peer, Probe, &probe, sizeof(probe)) == net::Result::Success;
}

}  // namespace pd2::peers
