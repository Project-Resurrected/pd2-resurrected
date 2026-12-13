// #2191. Native stock withdrawals always run. Only a local mouse click or
// pad RB+A (#2131) can confirm consolidation of an observed, completed withdrawal.
#pragma once
#include <D2RLPlugin/inventory.h>
#include <array>
#include <cstdint>
#include <cstring>

namespace inventory_lock {
void CancelStock() noexcept;
bool GuestStock(D2RL::PlayerHandle player, void* slot, uint32_t wanted) noexcept;

namespace stock {
constexpr uint16_t Arm = 3, Offer = 4, Confirm = 5, Cancel = 6;
constexpr uint64_t Timeout = 2500;
constexpr uint32_t Cap = 50;

struct Click {
	uint64_t serial, lock;
	uint32_t slot, cls, bank, wanted;
	constexpr bool Valid() const noexcept {
		return serial && lock >= 2 && bank && bank <= 255 && wanted && wanted <= (bank < Cap ? bank : Cap);
	}
};
struct Challenge {
	uint64_t serial, ticket;
	constexpr bool operator==(const Challenge&) const = default;
};
// Both versions require exact wire sizes. A legacy 16-byte challenge
// and a counted 24-byte offer cannot be used by the other version.
struct CountedOffer {
	Challenge key;
	uint32_t accepted, reserved;
	constexpr bool operator==(const CountedOffer&) const = default;
};
static_assert(sizeof(CountedOffer) == 24);
struct Arrivals {
	std::array<uint32_t, Cap> ids {};
	uint32_t count = 0;
	constexpr bool operator==(const Arrivals&) const = default;
	constexpr bool Add(uint32_t id) noexcept {
		if (count >= Cap) return false;
		uint32_t pos = count;
		while (pos && ids[pos - 1] > id) { ids[pos] = ids[pos - 1]; --pos; }
		if (pos && ids[pos - 1] == id) return false;
		ids[pos] = id;
		++count;
		return true;
	}
};
struct Reply {
	Challenge challenge;
	Arrivals arrivals;
	uint32_t reserved;
};
static_assert(sizeof(Click) == 32 && sizeof(Challenge) == 16 && sizeof(Reply) == 224);

struct Cell {
	uint32_t id, cls;
	int32_t x, y, quantity;
	constexpr bool operator==(const Cell&) const = default;
};
struct Bag {
	std::array<Cell, 80> cells {};
	uint32_t n = 0;
	constexpr const Cell* Find(uint32_t id) const noexcept {
		for (uint32_t i = 0; i < n; ++i) if (cells[i].id == id) return &cells[i];
		return nullptr;
	}
	constexpr bool Add(Cell e) noexcept {
		if (n == cells.size() || e.x < 0 || e.x >= 10 || e.y < 0 || e.y >= 8 || Find(e.id)) return false;
		cells[n++] = e;
		return true;
	}
	constexpr bool Same(const Bag& other) const noexcept {
		if (other.n != n) return false;
		for (uint32_t i = 0; i < n; ++i) {
			const Cell* e = other.Find(cells[i].id);
			if (!e || !(*e == cells[i])) return false;
		}
		return true;
	}
};

// The UI compares SDK copies with SDK copies. Only the host checks native
// quantities. Never truncate a larger or mixed delta to the requested count.
constexpr bool Delta(const Bag& before, const Bag& after, const Click& click, bool native, Arrivals& out) noexcept {
	out = {};
	if (before.Find(click.slot) || after.Find(click.slot)) return false;
	for (uint32_t i = 0; i < before.n; ++i) {
		const auto* now = after.Find(before.cells[i].id);
		if (!now || !(*now == before.cells[i])) return false;
	}
	for (uint32_t i = 0; i < after.n; ++i) {
		const auto& e = after.cells[i];
		if (before.Find(e.id)) continue;
		if (e.cls != click.cls || (native && e.quantity != 1) || !out.Add(e.id)) return false;
	}
	return out.count <= click.wanted;
}

constexpr bool Paid(const Click& click, int remaining, const Arrivals& a) noexcept {
	return click.Valid() && a.count && a.count <= click.wanted && remaining >= 0 &&
	       static_cast<uint32_t>(remaining) == click.bank - a.count;
}

enum class Progress { Wait, Reject, Ready };
struct Inbox {
	uint64_t awaiting = 0;
	CountedOffer offer {};
	uint32_t observed = 0;
	bool invalid = false;

	void Receive(const void* data, uint32_t size) noexcept {
		if (!awaiting || invalid) return;
		if (!data || size != sizeof(CountedOffer)) { invalid = true; return; }
		CountedOffer incoming;
		std::memcpy(&incoming, data, size);
		if (incoming.key.serial != awaiting || !incoming.key.ticket || incoming.reserved ||
		    !incoming.accepted || incoming.accepted > Cap || (offer.key.ticket && offer != incoming)) {
			invalid = true;
			return;
		}
		offer = incoming;
	}

	// Replication can expose a matching bank decrement and inventory prefix
	// before the last single arrives. Only the host knows how many fit.
	Progress Poll(const Click& click, int remaining, Reply& reply) noexcept {
		if (invalid || !awaiting || awaiting != click.serial || !click.Valid() ||
		    reply.arrivals.count < observed || reply.arrivals.count > click.wanted) {
			invalid = true;
			return Progress::Reject;
		}
		observed = reply.arrivals.count;
		if (!offer.key.ticket) return Progress::Wait;
		if (offer.accepted > click.wanted || reply.arrivals.count > offer.accepted ||
		    remaining > static_cast<int>(click.bank) ||
		    (remaining >= 0 && remaining < static_cast<int>(click.bank - offer.accepted))) {
			invalid = true;
			return Progress::Reject;
		}
		if (reply.arrivals.count != offer.accepted || !Paid(click, remaining, reply.arrivals)) return Progress::Wait;
		reply.challenge = offer.key;
		awaiting = 0;
		return Progress::Ready;
	}
};

// One arm can match only the next stock command. An offer or confirmation
// arriving after replacement, cancellation or expiry has no authority.
enum class Phase { Idle, Armed, Running, Offered, Queued };
struct Gate {
	Click click {};
	uint64_t started = 0, ticket = 0;
	Phase phase = Phase::Idle;
	constexpr bool Live(uint64_t now) const noexcept { return now - started < Timeout; }
	constexpr void Start(Click c, uint64_t now) noexcept {
		if (!c.Valid() || c.serial <= click.serial) return;
		*this = {c, now, 0, Phase::Armed};
	}
	constexpr void Stop(uint64_t serial) noexcept {
		if (serial < click.serial) return;
		click.serial = serial;
		phase = Phase::Idle;
	}
	constexpr bool Begin(uint64_t now, uint64_t nonce) noexcept {
		const bool valid = phase == Phase::Armed && Live(now) && nonce;
		phase = valid ? Phase::Running : Phase::Idle;
		ticket = nonce;
		return valid;
	}
	constexpr bool Advance(Phase from, Phase to, Challenge key, uint64_t now) noexcept {
		if (phase != from || !Live(now) || key != Challenge {click.serial, ticket}) return false;
		phase = to;
		return true;
	}
};

// Keep every old stack in its cell. Only new singles can disappear. At
// most 50 arrivals and 50 old partials, but the SDK accepts only 64 inputs.
struct Plan {
	std::array<int32_t, 80> final {};
	uint32_t inputs = 0, outputs = 0;
	constexpr bool Build(const Bag& old, const Bag& now, uint32_t cls, bool locked, int firstLocked) noexcept {
		*this = {};
		for (uint32_t i = 0; i < now.n; ++i) {
			const auto& e = now.cells[i];
			final[i] = e.quantity;
			if (e.cls == cls && (e.quantity < 1 || e.quantity > 50 ||
			    (!old.Find(e.id) && (e.quantity != 1 || (locked && e.y >= firstLocked))))) return false;
		}
		for (uint32_t i = 0; i < now.n; ++i) {
			const auto& e = now.cells[i];
			if (e.cls != cls || old.Find(e.id)) continue;
			for (uint32_t j = 0; j < now.n; ++j) {
				const auto& dst = now.cells[j];
				if (dst.cls != cls || !final[j] || final[j] >= 50 || (locked && dst.y >= firstLocked) ||
				    (j >= i && !old.Find(dst.id))) continue;
				++final[j];
				final[i] = 0;
				break;
			}
		}
		int balance = 0;
		for (uint32_t i = 0; i < now.n; ++i) {
			if (final[i] == now.cells[i].quantity) continue;
			balance += final[i] - now.cells[i].quantity;
			++inputs;
			if (final[i]) ++outputs;
		}
		return balance == 0 && outputs && inputs <= D2RL::Items::MaxTransactionInputs;
	}
};
}
}
