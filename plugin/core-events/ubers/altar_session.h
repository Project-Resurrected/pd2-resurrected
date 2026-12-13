#pragma once

#include "maps/event_players.h"

#include <cstring>

namespace altar {
using Peer = D2RL::Network::PeerHandle;
enum Message : uint16_t { Open = 2, Confirm, Cancel, Recover };

// Only the host creates tickets, after a real operate. Item handles are process-local.
struct Command {
	uint64_t ticket;
	uint32_t runtimeId;
	uint32_t reserved;
};
inline auto Decode(uint16_t message, const void* data, uint32_t size, Command& cmd) noexcept -> bool {
	if (!data || size != sizeof cmd) return false;
	std::memcpy(&cmd, data, sizeof cmd);
	if (cmd.reserved) return false;
	switch (message) {
	case Confirm: return cmd.ticket && cmd.runtimeId != UINT32_MAX;
	case Cancel: return cmd.ticket && !cmd.runtimeId;
	case Recover: return !cmd.ticket && cmd.runtimeId != UINT32_MAX;
	default: return false;
	}
}

struct Grant {
	uint64_t session;
	uint64_t gameKey;
	uint16_t gameId;
	uint32_t playerId;
	Peer peer;
	D2RL::PlayerHandle owner;
	uint64_t ticket;
	uint64_t connection;

	auto Take(uint64_t generation, uint64_t live, Peer sender, D2RL::PlayerHandle player, uint64_t token) noexcept -> bool {
		if (!live || connection != live || !generation || session != generation || !sender || sender != peer || !player || player != owner ||
		    !token || token != ticket) return false;
		ticket = 0;
		return true;
	}
};

// Server character names survive reconnects. Never evict a spent attempt to
// admit another character. A fresh kill resets stage to 8 before the first roll.
struct Attempts {
	using Name = std::array<char, 16>;
	std::array<Name, 64> spent {};
	size_t count {};

	auto Available(const char* name) const noexcept -> bool {
		if (!name || !*name || count == spent.size()) return false;
		for (size_t i = 0; i < count; ++i)
			if (std::strncmp(name, spent[i].data(), spent[i].size()) == 0) return false;
		return true;
	}
	auto Spend(const char* name) noexcept -> bool {
		if (!Available(name)) return false;
		auto& key = spent[count++];
		for (size_t i = 0; i < key.size() && name[i]; ++i) key[i] = name[i];
		return true;
	}
};

template<class Move, class Roll>
auto ConfirmItem(uint32_t requested, uint32_t current, Move move, Roll roll) noexcept -> bool {
	if (requested != current || !move()) return false;
	roll();
	return true;
}

void Host(Peer, uint16_t, const void*, uint32_t) noexcept;
void Client(uint16_t, const void*, uint32_t) noexcept;
}  // namespace altar
