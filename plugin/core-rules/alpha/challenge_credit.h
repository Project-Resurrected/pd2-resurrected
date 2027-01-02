#pragma once

// Season Challenges guest credit (#3508; spec docs/features/season-challenges/README.md). Pure helpers: the wire
// messages on core-rules' sockets channel and the host's and guest's bookkeeping. The host credits each guest in the
// boss's level and resends until that guest acknowledges; the guest records each credit once.
//
// A guest names itself with a random token made once per game process, not its character name: names are not unique
// over time (#3506 research), and the facts file a credit lands in is the profile's mode total, which one process keeps.

#include "challenge_facts.h"
#include "uber_clears.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace pd2::alpha::credit {

// Ids on the sockets channel (socket_rules.cpp): 1-5 are taken.
constexpr uint16_t HelloMessage = 6;   // guest -> host: Hello, once connected
constexpr uint16_t CreditMessage = 7;  // host -> guest: Credit, until acknowledged
constexpr uint16_t AckMessage = 8;     // guest -> host: Ack, for every valid credit, repeats included

using Token = std::array<uint8_t, 16>;
constexpr size_t KeySize = 32;
struct Hello {
	Token token;
};
struct Credit {
	uint64_t game;  // the host's random id for its game
	uint32_t seq;   // per guest token, from 1
	uint8_t mode;   // persistence::ProgressMode: 1 softcore, 2 hardcore (the game's mode is every player's)
	uint8_t reserved[3];
	char key[KeySize];  // a registry kill key, NUL-terminated
};
struct Ack {
	uint64_t game;
	uint32_t seq;
	uint32_t reserved;
};
static_assert(sizeof(Hello) == 16 && sizeof(Credit) == 48 && sizeof(Ack) == 16);

constexpr auto KeysFit() noexcept -> bool {
	for (const auto& fact : KillFacts) {
		if (std::char_traits<char>::length(fact.key) >= KeySize) return false;
	}
	for (const auto* key : ClearKeys) {
		if (std::char_traits<char>::length(key) >= KeySize) return false;
	}
	return true;
}
static_assert(KeysFit());

// A guest credit carries only a registry kill key (map bosses and Hell Baal) or a solo Uber clear (#3509), never `level`.
inline auto CreditKey(const char* key) noexcept -> bool {
	for (const auto& fact : KillFacts) {
		if (std::strcmp(fact.key, key) == 0) return true;
	}
	for (const auto* clear : ClearKeys) {
		if (std::strcmp(clear, key) == 0) return true;
	}
	return false;
}

inline auto Valid(const Credit& credit) noexcept -> bool {
	return credit.seq != 0 && (credit.mode == 1 || credit.mode == 2) &&
	       std::memchr(credit.key, 0, KeySize) != nullptr && CreditKey(credit.key);
}

// Host side. Peers are the loader's PeerHandle values; 0 is none.
class Host {
public:
	static constexpr size_t MaxGuests = 32, MaxPending = 256;
	static constexpr uint64_t ResendMs = 3000;

	// A new hosted game: earlier guests and their unacknowledged credits belong to the old one.
	void Reset(uint64_t game) {
		Reset(game, [](uint64_t) { return false; });
	}

	// The same, but the guests whose peer is still `here` play in another game of this process and go on as they were.
	template <class Here>
	void Reset(uint64_t game, Here&& here) {
		game_ = game;
		std::erase_if(guests_, [&](const Guest& guest) { return !guest.peer || !here(guest.peer); });
	}

	// A guest's hello. A rejoin binds its new peer to the same token, and every credit it missed is due at once.
	// The newest peer wins: the loader does not name a guest that left (#3723), so its old peer still looks live here.
	// Only that guest's process and the host know its token.
	void Bind(uint64_t peer, const Token& token) {
		if (!peer) return;
		Guest* found = nullptr;
		for (auto& guest : guests_) {
			if (guest.token == token) found = &guest;
		}
		for (auto& guest : guests_) {
			if (guest.peer == peer) guest.peer = 0;  // one token per peer
		}
		if (!found) {
			if (guests_.size() >= MaxGuests) return;
			found = &guests_.emplace_back(Guest {token, game_, 0, 0, {}});
		}
		found->peer = peer;
		for (auto& pending : found->pending) pending.due = 0;
	}

	void Forget(uint64_t peer) {
		for (auto& guest : guests_) {
			if (guest.peer == peer) guest.peer = 0;
		}
	}

	// One credit for the guest on `peer`. False when no token is bound there (a guest without the feature or on
	// Standard sends no hello) or the guest's queue is full.
	auto Earn(uint64_t peer, const char* key, uint8_t mode) -> bool {
		if (!peer || std::strlen(key) >= KeySize) return false;
		for (auto& guest : guests_) {
			if (guest.peer != peer) continue;
			if (guest.pending.size() >= MaxPending) return false;
			guest.pending.push_back({++guest.seq, mode, key, 0});
			return true;
		}
		return false;
	}

	// Only the peer bound to the credit's guest can acknowledge it.
	void Acked(uint64_t peer, const Ack& ack) {
		if (!peer) return;
		for (auto& guest : guests_) {
			if (guest.peer != peer || ack.game != guest.game) continue;
			std::erase_if(guest.pending, [&](const Pending& pending) { return pending.seq == ack.seq; });
		}
	}

	// Every credit due at `now` to a connected guest: send(peer, credit). Each is sent again ResendMs later.
	template <class Send>
	void Due(uint64_t now, Send&& send) {
		for (auto& guest : guests_) {
			if (!guest.peer) continue;
			for (auto& pending : guest.pending) {
				if (pending.due > now) continue;
				Credit credit {guest.game, pending.seq, pending.mode, {}, {}};
				std::memcpy(credit.key, pending.key.c_str(), pending.key.size() + 1);
				send(guest.peer, credit);
				pending.due = now + ResendMs;
			}
		}
	}

	auto Unacknowledged() const -> size_t {
		size_t count = 0;
		for (const auto& guest : guests_) count += guest.pending.size();
		return count;
	}

private:
	struct Pending {
		uint32_t seq;
		uint8_t mode;
		std::string key;
		uint64_t due;
	};
	struct Guest {
		Token token;
		uint64_t game;  // game_ when it said hello first: its credits keep that id
		uint64_t peer;
		uint32_t seq;
		std::vector<Pending> pending;
	};
	uint64_t game_ = 0;
	std::vector<Guest> guests_;
};

// Guest side: which credits of which host game were recorded, so a resend, a repeat after a lost acknowledgement or a
// rejoin of the same game records nothing twice. Order does not matter.
class Guest {
public:
	static constexpr size_t MaxGames = 8;

	// True when the credit is new and must be recorded. Acknowledge every valid credit either way.
	auto Take(const Credit& credit) -> bool {
		if (!applied_.contains(credit.game) && applied_.size() >= MaxGames) applied_.erase(applied_.begin());
		return applied_[credit.game].insert(credit.seq).second;
	}

private:
	std::map<uint64_t, std::set<uint32_t>> applied_;
};

}  // namespace pd2::alpha::credit
