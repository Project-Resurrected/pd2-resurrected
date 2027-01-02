// Wire format and bounded state for core-ui's Monsters Remaining channel (#2132).
#pragma once

#include "monster_count.h"

#include <array>

namespace monsters_remaining::sync {

namespace mc = pd2::monstercount;
constexpr uint64_t RefreshMs = 250, LifetimeMs = 1500;
constexpr uint16_t Poll = 1, Snapshot = 2;

struct Request {
	uint64_t serial;
	uint32_t player;
	int32_t level;
};
struct Reply {
	uint64_t serial;
	uint64_t word;  // zero explicitly clears an empty ledger
	uint64_t area;  // PackArea, 0 when the host has none (#3718)
};
static_assert(sizeof(Request) == 16 && sizeof(Reply) == 24);

constexpr bool Eligible(int32_t level) noexcept {
	return level > 0 && level < mc::MaxLevel && !mc::IsTown(level);
}

template <class T>
bool Decode(uint16_t id, uint16_t expected, const void* data, uint32_t size, T& out) noexcept {
	if (id != expected || !data || size != sizeof(T)) return false;
	std::memcpy(&out, data, sizeof(T));
	return out.serial != 0;
}

constexpr uint64_t Pack(int32_t level, int32_t remaining, bool explored) noexcept {
	return 1ull << 63 | (explored ? 1ull << 62 : 0) | static_cast<uint64_t>(level & 0xffff) << 32 | static_cast<uint32_t>(remaining);
}

constexpr uint64_t PackArea(int32_t level, int32_t area) noexcept {
	return area > 0 ? 1ull << 63 | static_cast<uint64_t>(level & 0xffff) << 32 | static_cast<uint32_t>(area) : 0;
}

// Allow several polls in flight on a slow link. Never reuse a serial, even on a same-level rejoin.
struct Guest {
	uint64_t issued = 0, consumed = 0, expires = 0;
	std::array<uint64_t, LifetimeMs / RefreshMs> sent {};

	void Reset() noexcept {
		consumed = issued;
		expires = 0;
	}
	uint64_t Issue(uint64_t now) noexcept {
		++issued;
		sent[issued % sent.size()] = now;
		return issued;
	}
	bool Accept(Reply reply, int32_t level, uint64_t now) noexcept {
		if (!Eligible(level) || reply.serial <= consumed || reply.serial > issued || issued - reply.serial >= sent.size()) return false;
		const auto start = sent[reply.serial % sent.size()];
		const auto count = static_cast<uint32_t>(reply.word);
		if (now - start >= LifetimeMs || count > mc::MaxCount ||
		    (reply.word && reply.word != Pack(level, static_cast<int32_t>(count), (reply.word >> 62 & 1) != 0)) ||
		    (reply.area && reply.area != PackArea(level, static_cast<int32_t>(static_cast<uint32_t>(reply.area))))) return false;
		consumed = reply.serial;
		expires = start + LifetimeMs;
		return true;
	}
};

// At most one scheduled read per peer. A callback only owns its ticket, even if the peer slot is reused.
struct Pending {
	uint64_t peer = 0, ticket = 0, since = 0;
	Request request {};
};
struct Host {
	std::array<Pending, 64> slots {};  // a polling guest keeps its slot: eight full games
	uint64_t serial = 0;

	uint64_t Reserve(uint64_t peer, Request request, uint64_t now) noexcept {
		if (!peer || !request.serial || request.player == UINT32_MAX || !Eligible(request.level)) return 0;
		Pending* free = nullptr;
		for (auto& slot : slots) {
			if (slot.peer == peer) {
				if (now - slot.since < RefreshMs ||
				    (now - slot.since < LifetimeMs && (slot.ticket || request.serial <= slot.request.serial))) return 0;
				free = &slot;
				break;
			}
			if (!slot.peer || now - slot.since >= LifetimeMs) free = &slot;
		}
		if (!free) return 0;
		*free = {peer, ++serial, now, request};
		return serial;
	}
	Pending Take(uint64_t ticket, uint64_t now) noexcept {
		for (auto& slot : slots) {
			if (ticket && slot.ticket == ticket) {
				slot.ticket = 0;
				if (now - slot.since < LifetimeMs) return slot;
			}
		}
		return {};
	}
	void Forget(uint64_t peer = 0) noexcept {
		for (auto& slot : slots) {
			if (!peer || slot.peer == peer) slot = {};
		}
	}
};

}  // namespace monsters_remaining::sync
