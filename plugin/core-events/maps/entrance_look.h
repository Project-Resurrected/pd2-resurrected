// #3523: a map entrance (red portal 60 in Harrogath to the map level just opened) takes its opener's portal look, in
// the town portal's index space (core-rules cosmetics/portal.h). Other red portals, the entrance's linked return
// portal and an opener without a portal cosmetic (stock blue, explicit or not) keep index 0, the stock red.
//
// The host records the look keyed by the map level before D2R creates the entrance, and sends the game's records to
// each guest at its join and at every opening. D2R's HD unit setup reads the look when it builds the portal on a client,
// 7 ms after the opening and again at each re-entry, with the destination already set (#3523 trace on 95032).
#pragma once

#include <array>
#include <cstdint>

namespace entrance_look {

// portal_permanent.json's VfxVariantComponent, in town_portal.json's order: [0] stock red, [1] Chronicle gold,
// [2] Angelic, [3] Black Invader.
constexpr int Variants = 4;
constexpr int Gold = 1, Angelic = 2, Invader = 3;
constexpr int32_t Harrogath = 109;

// The opener's look as D2R's town portal sender reads it (stat 364 under state 220, else 0: blue). Anything else
// stays stock red: an index at or past the list size crashes every client that draws the portal.
constexpr auto OpenerVariant(bool hasState, int stat) noexcept -> int {
	return hasState && stat > 0 && stat < Variants ? stat : 0;
}

constexpr int Capacity = 16;

struct Entry {
	int32_t level;     // the map level the entrance leads to
	uint32_t variant;  // Gold, Angelic or Invader
};

// The table and the host-to-guest payload: fixed size and trivially copyable.
struct Looks {
	uint32_t count = 0;
	std::array<Entry, Capacity> entries {};

	// Host: the entrance to `level` is about to open. Variant 0 records nothing; the newest record per level wins.
	constexpr void Record(int32_t level, int variant) noexcept {
		if (level <= 0) return;
		Forget(level);
		if (OpenerVariant(true, variant) == 0) return;
		if (count == Capacity) {
			for (uint32_t i = 1; i < count; ++i) entries[i - 1] = entries[i];
			--count;
		}
		entries[count++] = {level, static_cast<uint32_t>(variant)};
	}

	constexpr void Forget(int32_t level) noexcept {
		uint32_t kept = 0;
		for (uint32_t i = 0; i < count; ++i)
			if (entries[i].level != level) entries[kept++] = entries[i];
		for (uint32_t i = kept; i < count; ++i) entries[i] = {};
		count = kept;
	}

	// Renderer: the look of a red portal standing in `where` and leading to `level`; 0 for anything not recorded.
	constexpr auto Lookup(int32_t where, int32_t level) const noexcept -> int {
		if (where != Harrogath || level <= 0) return 0;
		for (uint32_t i = 0; i < count && i < Capacity; ++i)
			if (entries[i].level == level) return OpenerVariant(true, static_cast<int>(entries[i].variant));
		return 0;
	}

	// Guest: the host's whole snapshot, or nothing when any part of it is out of shape.
	constexpr auto Accept(const Looks& host) noexcept -> bool {
		if (host.count > Capacity) return false;
		for (uint32_t i = 0; i < Capacity; ++i) {
			const Entry& e = host.entries[i];
			if (i >= host.count) {
				if (e.level || e.variant) return false;
				continue;
			}
			if (e.level <= 0 || OpenerVariant(true, static_cast<int>(e.variant)) == 0) return false;
			for (uint32_t j = 0; j < i; ++j)
				if (host.entries[j].level == e.level) return false;
		}
		*this = host;
		return true;
	}
};

// Client: a map entrance the HD setup built before its record arrived (a guest at the opening, a guest opener, a late
// joiner). The refresh redoes the setup's stream step for it once the record is in; an entry lives at most MaxAge ms.
struct Late {
	uint32_t entity;  // the HD entity (entt id with its version), 0 for a free slot
	uint32_t unit;    // the client object's unit id
	int32_t level;    // its destination
	uint64_t since;   // tick of the setup
};

struct Lates {
	static constexpr uint64_t MaxAge = 60'000;
	std::array<Late, Capacity> slots {};

	constexpr void Add(const Late& late) noexcept {
		if (!late.entity) return;
		Late* oldest = &slots[0];
		for (auto& slot : slots) {
			if (slot.entity == late.entity || !slot.entity) {
				slot = late;
				return;
			}
			if (slot.since < oldest->since) oldest = &slot;
		}
		*oldest = late;
	}

	// Hands each entry whose record is in now to `visit`, which returns false to keep it for a later try (its effect
	// file not loaded yet). Entries past MaxAge are dropped.
	template <class Visit>
	constexpr void Take(const Looks& looks, uint64_t now, Visit visit) noexcept {
		for (auto& slot : slots) {
			if (!slot.entity) continue;
			if (now - slot.since > MaxAge) {
				slot = {};
				continue;
			}
			if (const int variant = looks.Lookup(Harrogath, slot.level)) {
				if (visit(slot, variant)) slot = {};
			}
		}
	}

	constexpr auto Empty() const noexcept -> bool {
		for (const auto& slot : slots)
			if (slot.entity) return false;
		return true;
	}
};

constexpr uint16_t Message = 6;  // event_players' channel: 1 Hello, 2-5 the altar

// Host game thread: before D2R opens the entrance to `level` for `player`, and after a failed opening.
void Opening(void* game, void* player, int32_t level) noexcept;
void Failed(int32_t level) noexcept;
// event_players: a guest joined (host), the host's records arrived (guest), the local game changed (both).
void Joined(uint64_t peer) noexcept;
void Received(const void* data, uint32_t size) noexcept;
void Reset() noexcept;

}  // namespace entrance_look
