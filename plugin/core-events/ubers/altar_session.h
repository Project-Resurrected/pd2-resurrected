#pragma once

#include "maps/event_players.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/threads.h>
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
	uint64_t ticket;
	uint64_t connection;

	auto Take(uint64_t generation, uint64_t live, Peer sender, uint64_t token) noexcept -> bool {
		if (!live || connection != live || !generation || session != generation || !sender || sender != peer ||
		    !token || token != ticket) return false;
		ticket = 0;
		return true;
	}
};

// A listen host can have a connected loopback channel. Only a remote client
// lacks a game thread. Busy and other scheduling failures retry locally.
inline auto Remote(D2RL::Threads::Result queued) noexcept -> bool {
	return queued == D2RL::Threads::Result::Unavailable;
}

// What the altar page takes (altar_page.cpp): every misc.txt code of item type amul. The Viper Amulet is one too (#3825):
// PD2's altar gives it back, as any amulet that is not corrupted.
constexpr auto TakesCode(uint32_t code) noexcept -> bool {
	using D2RL::Items::MakeItemCode;
	return code == MakeItemCode("amu") || code == MakeItemCode("vip") || code == MakeItemCode("ram");
}

// Even in SP the UI sees the client item. Carry only its unit id across
// threads and use the freshly enumerated server slot's handle (stack_split.cpp).
inline auto SlotId(const D2RL::Items::ItemInfo& slot) noexcept -> uint32_t {
	return slot.handle ? slot.runtimeId : UINT32_MAX;
}

template<class Move>
auto ReturnItem(uint32_t expected, const D2RL::Items::ItemInfo& current, Move move) noexcept -> bool {
	return expected != UINT32_MAX && expected == SlotId(current) && move(current.handle);
}

// Both local and guest confirms run serially on the authoritative game thread.
// Claim the game's stage after item validation and before drawing any random number.
inline auto ClaimAttempt(int32_t& stage, int32_t ready, int32_t spent) noexcept -> bool {
	if (stage != ready) return false;
	stage = spent;
	return true;
}

template<class Move, class Roll>
auto ConfirmItem(uint32_t requested, const D2RL::Items::ItemInfo& current, Move move, Roll roll) noexcept -> bool {
	if (!ReturnItem(requested, current, move)) return false;
	roll(current.handle);
	return true;
}

void Host(Peer, uint16_t, const void*, uint32_t) noexcept;
void Client(uint16_t, const void*, uint32_t) noexcept;
}  // namespace altar
