// #3523: a map entrance (red portal 60 in Harrogath to the map level just opened) takes its opener's portal look, in
// the town portal's index space (core-rules cosmetics/portal.h). Other red portals, the entrance's linked return
// portal and an opener without a portal cosmetic (stock blue, explicit or not) keep index 0, the stock red.
//
// The host records the look and its opener's name keyed by the map level before D2R creates the entrance, and sends the
// game's records to each guest of that game at its join and at every opening (#4172). D2R's HD unit setup reads the look when it builds the
// portal on a client, 7 ms after the opening and again at each re-entry, with the destination already set (#3523 trace
// on 95032).
//
// Archangel's Wake, on an entrance or a town portal (object 59, whose look the engine carries itself), is drawn only when
// this client may show it for the opener (portal_state.h WakeService::shown, #3603); until then the portal stays red or
// blue. One it has shown keeps its look for the game, whatever happens to its opener's proof later.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace d2r {
struct Game;
}

namespace entrance_look {

// portal_permanent.json's VfxVariantComponent, in town_portal.json's order: [0] stock red, [1] Chronicle gold,
// [2] the retired Angelic Portal (#3537, never carried over), [3] Black Invader, [4] Archangel's Wake (#3541).
constexpr int Variants = 5;
constexpr int Gold = 1, Retired = 2, Invader = 3, Wake = 4;
constexpr int32_t Harrogath = 109;

// The opener's look as D2R's town portal sender reads it (stat 364 under state 220, else 0: blue). Anything else
// stays stock red: an index at or past the list size crashes every client that draws the portal.
constexpr auto OpenerVariant(bool hasState, int stat) noexcept -> int {
	return hasState && (stat == Gold || stat == Invader || stat == Wake) ? stat : 0;
}

// At opening the host checks Wake again before recording or relaying it.
// Other variants retain their existing state and bounds checks.
constexpr auto OpeningVariant(bool hasState, int stat, bool wakeAllowed) noexcept -> int {
	return stat == Wake && !wakeAllowed ? 0 : OpenerVariant(hasState, stat);
}

constexpr int Capacity = 16;
constexpr int MaxOpener = 16;  // a D2R character name and its terminator
using Opener = std::array<char, MaxOpener>;

// Empty when the name does not fit: no character has it.
constexpr auto OpenerOf(std::string_view name) noexcept -> Opener {
	Opener out {};
	if (name.size() < out.size())
		for (size_t i = 0; i < name.size(); ++i) out[i] = name[i];
	return out;
}

struct Entry {
	int32_t level;     // the map level the entrance leads to
	uint32_t variant;  // Gold, Invader or Wake
	Opener opener;     // whose look it is
};

// The table and the host-to-guest payload: fixed size and trivially copyable.
struct Looks {
	uint32_t count = 0;
	std::array<Entry, Capacity> entries {};

	// Host: the entrance to `level` is about to open. Variant 0 records nothing; the newest record per level wins.
	constexpr void Record(int32_t level, int variant, const Opener& opener = {}) noexcept {
		if (level <= 0) return;
		Forget(level);
		if (OpenerVariant(true, variant) == 0) return;
		if (count == Capacity) {
			for (uint32_t i = 1; i < count; ++i) entries[i - 1] = entries[i];
			--count;
		}
		entries[count++] = {level, static_cast<uint32_t>(variant), opener};
	}

	constexpr void Forget(int32_t level) noexcept {
		uint32_t kept = 0;
		for (uint32_t i = 0; i < count; ++i)
			if (entries[i].level != level) entries[kept++] = entries[i];
		for (uint32_t i = kept; i < count; ++i) entries[i] = {};
		count = kept;
	}

	// Renderer: the look of a red portal standing in `where` and leading to `level`; 0 for anything not recorded.
	// opener: whose it is, for the Wake check.
	constexpr auto Lookup(int32_t where, int32_t level, Opener* opener = nullptr) const noexcept -> int {
		if (where != Harrogath || level <= 0) return 0;
		for (uint32_t i = 0; i < count && i < Capacity; ++i) {
			if (entries[i].level != level) continue;
			if (opener) *opener = entries[i].opener;
			return OpenerVariant(true, static_cast<int>(entries[i].variant));
		}
		return 0;
	}

	// Guest: the host's whole snapshot, or nothing when any part of it is out of shape.
	constexpr auto Accept(const Looks& host) noexcept -> bool {
		if (host.count > Capacity) return false;
		for (uint32_t i = 0; i < Capacity; ++i) {
			const Entry& e = host.entries[i];
			if (i >= host.count) {
				if (e.level || e.variant || e.opener != Opener {}) return false;
				continue;
			}
			if (e.level <= 0 || e.opener.back() || OpenerVariant(true, static_cast<int>(e.variant)) == 0) return false;
			for (uint32_t j = 0; j < i; ++j)
				if (host.entries[j].level == e.level) return false;
		}
		*this = host;
		return true;
	}
};

// Client: a map entrance the HD setup built before its record arrived (a guest at the opening, a guest opener, a late
// joiner), or either portal before its opener's proof did. The refresh redoes the setup's stream step for it once both
// are in; an entry lives at most MaxAge ms, and a later one waits for the next time the portal is built.
struct Late {
	uint32_t entity;  // the HD entity (entt id with its version), 0 for a free slot
	uint32_t unit;    // the client object's unit id
	int32_t level;    // an entrance's destination; 0 for a town portal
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

	constexpr void Expire(uint64_t now) noexcept {
		for (auto& slot : slots)
			if (now - slot.since > MaxAge) slot = {};
	}
	constexpr void Remove(uint32_t entity) noexcept {
		for (auto& slot : slots)
			if (slot.entity == entity) slot = {};
	}

	constexpr auto Empty() const noexcept -> bool {
		for (const auto& slot : slots)
			if (slot.entity) return false;
		return true;
	}
};

// Client: the portals this game has shown with the Wake, by unit and opener, so a rebuilt one keeps it.
struct Shown {
	struct Portal {
		uint32_t unit;
		Opener opener;
		constexpr auto operator==(const Portal&) const noexcept -> bool = default;
	};
	std::array<Portal, 64> portals {};
	size_t next = 0;

	constexpr auto Has(const Portal& p) const noexcept -> bool {
		for (const auto& portal : portals)
			if (p.opener[0] && portal == p) return true;
		return false;
	}
	constexpr void Add(const Portal& p) noexcept {
		if (p.opener[0] && !Has(p)) portals[next++ % portals.size()] = p;  // the oldest goes when full
	}
};

// The HD unit setup's whole variant block, 0x77902c-0x7791b6 on 95032 (394 bytes): "cmp [rax],2; jne; cmp [rax+4],0x3b;
// jne; movzx r15d,byte [rax+0x1bb]", the VFX slot call (rdi, r12d), the stream storage and its index, the effect handle,
// the release of the old effect and the new one. Calls and RIP displacements are wildcards. The scanner takes at most
// sigscan::MaxPattern (256) bytes, so Head (through the handle call) locates the block and must match once; Tail must
// match at Head + TailOffset. The patch starts at the class test.
constexpr const char* Head =
    "83 38 02 0f 85 ?? ?? ?? ?? 83 78 04 3b 0f 85 ?? ?? ?? ?? 44 0f b6 b8 bb 01 00 00 41 8b d4 48 8b cf e8 ?? ?? "
    "?? ?? 48 8b 57 30 48 8b f0 48 8b 4f 38 41 8b c4 48 2b ca 25 ff ff 0f 00 48 c1 f9 02 41 8b dc 48 3b c1 73 06 "
    "44 39 24 82 74 14 48 8d 4c 24 54 c6 44 24 54 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b cf e8 ?? ?? ?? ?? 4c 8b "
    "f0 48 8b d3 48 c1 ea 08 81 e2 ff 0f 00 00 48 8b 40 08 49 8b 4e 10 48 2b c8 48 c1 f9 03 48 3b d1 73 35 48 8b "
    "0c d0 48 85 c9 74 2c 0f b6 c3 8b 0c 81 81 e1 ff ff 0f 00 81 f9 ff ff 0f 00 74 18 41 8b d4 49 8b ce e8 ?? ?? "
    "?? ?? 48 69 d8 98 00 00 00 49 03 5e 38 eb 02 33 db 48 85 f6 0f 84 ?? ?? ?? ?? 48 85 db 0f 84 ?? ?? ?? ?? 4d "
    "8b f7 4c 3b 7b 08 72 14 48 8d 4c 24 55 c6 44 24 55 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 49 8b d6 48 8b cb e8 ?? "
    "?? ?? ??";
constexpr const char* Tail =
    "48 8b 08 0f b6 81 c8 00 00 00 3c 04 74 14 48 8d 4c 24 56 c6 44 24 56 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b "
    "0e 48 85 c9 74 27 49 8b d6 48 8b cb e8 ?? ?? ?? ?? 48 8b 0e 48 8b 00 48 39 41 08 74 0b 48 8b ce e8 ?? ?? ?? "
    "?? 48 8b 0e 48 85 c9 75 3a 4c 8b 3d ?? ?? ?? ?? 49 8b d6 48 8b cb e8 ?? ?? ?? ?? 48 8b 08 48 89 4d d0 48 85 "
    "c9 74 0d b8 01 00 00 00 f0 0f c1 81 c4 00 00 00 48 8d 55 d0 49 8b cf e8 ?? ?? ?? ?? 48 89 06";
constexpr int TailOffset = 0xff, BlockSize = 394;
// The end of D2R's HD frame step (0x7804af in 0x780120): "call wait for the VFX jobs, which opens the registry; call wait for
// the terrain; call the registry; xor edx,edx; mov rcx,rax; call open(registry, false); call; mov eax,3; xchg [state],eax"
constexpr const char* FrameClose = "e8 ?? ?? ?? ?? e8 ?? ?? ?? ?? e8 ?? ?? ?? ?? 33 d2 48 8b c8 e8 ?? ?? ?? ?? e8 ?? ?? ?? ?? b8 03 00 00 00 87 05";
constexpr int WaitCall = 5, RegistryCall = 10;
// The calls here the pinned loot filter checks before its light beams go on (SceneMutation::Install); never patch one (#3633).
constexpr int FilterCalls[] = {0, RegistryCall, 20};

// event_players' session events: GameLeft clears this client's looks and late entrances (the host's records for its guests
// go with their own game, game_records.h). LocalPlayerReady keeps them:
// D2R sets up the town's units, the entrances among them, before it reports the local player ready.
constexpr auto ClearsOn(bool localPlayerReady) noexcept -> bool { return !localPlayerReady; }

constexpr uint16_t Message = 6;  // event_players' channel: 1 Hello, 2-5 the altar

// Host game thread: before D2R opens the entrance to `level` for `player`, and after a failed opening.
void Opening(d2r::Game* game, void* player, int32_t level) noexcept;
void Failed(d2r::Game* game, int32_t level) noexcept;
// event_players: a guest joined (host), the host's records arrived (guest), the local game changed (both).
void Joined(uint64_t peer) noexcept;
void Received(const void* data, uint32_t size) noexcept;
void Reset() noexcept;  // on ClearsOn only

}  // namespace entrance_look
