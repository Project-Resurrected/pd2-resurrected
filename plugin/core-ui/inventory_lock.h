// PD2's Lock Inventory (#1578): the padlock at the bottom right of the inventory panel. Locked, no click, Ctrl/Shift
// click or pad press moves an item onto, off or between the player's or the mercenary's body slots.
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace inventory_lock {

constexpr size_t MaxGuests = 64;  // eight full games (#4174)

// One locked entry per connection. PlayerHandle values here come from getPeerPlayer.
class GuestLocks {
	struct Entry {
		uint64_t peer = 0;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		uint64_t update = 0;  // Increasing sequence in the high bits, desired lock state in bit 0.
	};
	std::array<Entry, MaxGuests> entries {};

public:
	constexpr uint64_t Version(uint64_t peer) const noexcept {
		for (const auto& entry : entries) if (peer && entry.peer == peer) return entry.update;
		return 0;
	}
	// Includes unlocked guests. Only compare a command handle during its callback.
	constexpr auto PeerFor(D2RL::PlayerHandle player) const noexcept -> uint64_t {
		for (const auto& entry : entries) {
			if (player != D2RL::InvalidPlayerHandle && entry.player == player) return entry.peer;
		}
		return 0;
	}

	constexpr auto Contains(D2RL::PlayerHandle player) const noexcept -> bool {
		for (const auto& entry : entries) {
			if (player != D2RL::InvalidPlayerHandle && entry.player == player && (entry.update & 1) != 0) {
				return true;
			}
		}
		return false;
	}

	constexpr void Remove(uint64_t peer) noexcept {
		for (auto& entry : entries) {
			if (entry.peer == peer) {
				entry = {};
				return;
			}
		}
	}

	template <typename IsConnected>
	void Prune(IsConnected connected) noexcept {
		for (auto& entry : entries) {
			if (entry.peer != 0 && !connected(entry.peer, entry.player)) {
				entry = {};
			}
		}
	}

	constexpr auto Set(uint64_t peer, D2RL::PlayerHandle player, uint64_t update) noexcept -> uint64_t {
		Entry* free = nullptr;
		for (auto& entry : entries) {
			if (entry.peer == peer) {
				if (entry.player != player || update > entry.update) {
					entry = {peer, player, update};
				}
				return entry.update;
			}
			if (entry.peer == 0 && free == nullptr) {
				free = &entry;
			}
		}
		if (free != nullptr) {
			*free = {peer, player, update};
			return update;
		}
		return 0;
	}
};

// The client-to-server messages (build 93847) that change a body slot. D2R's equipment slot widget (D2Client
// 0x15c600) sends 0x1a put the cursor item on, 0x1b/0x1d/0x1e/0x21 swap it with the worn item(s), 0x1c take the worn
// item, and 0x56-0x5a, the player's forms carrying a player id (0x58 is Shift+click unequip). The mercenary's slots:
// 0x51 swaps the cursor item with a merc body slot (93847 0x4c0e20), 0x5b swaps a merc body slot with a grid position
// (0x4c3dc0). 0x5c drops an item to the ground (0x4bdcc0) from a page (u32 +9 below 5) or a body location (otherwise),
// so only the latter counts. 0x22 (+1 the worn item, -1 from a grid) and 0x60 (+0x15 mode 1 swap, 2 take; 0 and 3 are
// grid moves) are list forms, also sent by the grids.
constexpr auto ChangesEquipment(const uint8_t* packet, size_t size) noexcept -> bool {
	if (packet == nullptr || size == 0) {
		return false;
	}
	switch (packet[0]) {
	case 0x1a: case 0x1b: case 0x1c: case 0x1d: case 0x1e: case 0x21:
	case 0x51: case 0x56: case 0x57: case 0x58: case 0x59: case 0x5a: case 0x5b:
		return true;
	case 0x5c:
		return size >= 0x0d && (packet[9] | packet[10] << 8 | packet[11] << 16 | uint32_t(packet[12]) << 24) >= 5;
	case 0x22:
		return size >= 5 && !(packet[1] == 0xff && packet[2] == 0xff && packet[3] == 0xff && packet[4] == 0xff);
	case 0x60:
		return size > 0x15 && (packet[0x15] == 1 || packet[0x15] == 2);
	default:
		return false;
	}
}

// The charm rows (#1727): the inventory grid's rows 5-8 (zero-based y 4-7 by an item's top row, d2r::CharmFirstRow; the grid is
// 10x8, #358), where charms count. rowOf(id) is the top row of a stored inventory-grid item, -1 when it is not one (a cursor,
// stash or cube item, none). Messages seen in game (the ids are u32 at the offsets below):
// 0x19 take an item off a grid (id +1); 0x5c Ctrl+click drop (id +1); 0x1f swap the cursor item with a grid item (the two ids
// at +1 and +5, in either order: the cursor item is never a stored one, so asking both is safe); 0x18 put the cursor item on
// a grid cell (id +1, x +5, y +9, page +13, 0 the inventory). 0x22 and 0x60, D2R's list forms: 0x22 at +1 and +5,
// 0x60 at +5 and +0x0d (+1 is a player id; Ghidra, handler 0x4aafa0; neither seen in game). A Ctrl+click's or the pad's quick-move
// (id +1; #3877) is 0x54 to the player's own stash or Cube and 0x55 to a shared page (both sent by client 0x15f8b0). A swap names the item it takes out, so a tall cursor item dropped above row 5 onto a charm is a 0x1f.
// The sounds.txt rows `<class>_needkey_2` ("it's locked"), by the player's class: what PD2 sends a player whose padlock refuses a
// move (0x1037f3b0). The HD rows `<class>_needkey_hd2` are the same file at the same volume (tools/tests/test_locked_line.py).
inline constexpr int32_t LockedLines[] = {2956, 3268, 3112, 3190, 3034, 3424, 3346, 4770};
constexpr auto LockedLine(int32_t classId) noexcept -> int32_t {
	return classId >= 0 && classId < static_cast<int32_t>(sizeof(LockedLines) / sizeof(LockedLines[0])) ? LockedLines[classId] : 0;
}

constexpr auto ReadU32(const uint8_t* p) noexcept -> uint32_t {
	return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24;
}
// rowOf(id) is the grid row of a stored inventory item, -1 for anything else; only charms are locked (#2181); isCharm(id) says whether
// the cursor item of a 0x18 put is a charm.
template <class RowOf, class IsCharm>
constexpr auto TouchesCharmRows(const uint8_t* packet, size_t size, RowOf rowOf, IsCharm isCharm) noexcept -> bool {
	if (packet == nullptr || size == 0) {
		return false;
	}
	const auto rawRows = [&](size_t at) { return size >= at + 4 && rowOf(ReadU32(packet + at)) >= d2r::CharmFirstRow; };
	const auto inRows = [&](size_t at) { return rawRows(at) && isCharm(ReadU32(packet + at)); };
	switch (packet[0]) {
	case 0x19: case 0x54: case 0x55: case 0x5c:
		return inRows(1);
	case 0x22:
		return inRows(1) || inRows(5);
	case 0x1f:  // a charm on the cursor swapped onto any item stored in rows 5-8 would put a charm there
		return inRows(1) || inRows(5) || (size >= 5 && isCharm(ReadU32(packet + 1)) && rawRows(5));
	case 0x60:  // +1 is a player id, not an item
		return inRows(5) || inRows(0x0d);
	case 0x18:
		return size >= 17 && isCharm(ReadU32(packet + 1)) && ReadU32(packet + 13) == 0 && ReadU32(packet + 9) >= uint32_t(d2r::CharmFirstRow) && ReadU32(packet + 9) < 8;
	default:
		return false;
	}
}

// The Maps and Bossing tabs (#1726): while one is open (viewPage, its shared page; 0 none), a drop onto the stash that is not the
// item's own cell is refused. 0x18 puts the cursor item on a free cell (page +13 is 4 for the stash: D2R's handler 0x4bff30
// clamps it to 0-4); put(id, x, y) says whether the item may go there. 0x1f (0x15 bytes, handler 0x4c0230) swaps the cursor item
// with a stored one: ids +1 and +5 (either order), page +9 (4 the stash, clamped the same), the stored item's cell +0x0d and the
// clicked cell +0x11, where the cursor item goes, each packed y << 16 | x (client 0x2c81d0, server 0x4c0230; #1744: read as two
// plain ints, a same-item drop on its own cell was refused); swap(a, b, x, y) says whether the cursor item may stand there. Any other page (inventory, cube) is not filtered. The page number of a shared tab is not in the message,
// so the open tab says which page the stash shows.
// #1749: a swap on a shared page is 0x14, not 0x1f (client 0x2c81d0 sends 0x14 when the grid's owner is not the player; server
// 0x4b4de0): 0x15 bytes, ids +1 (the cursor item) and +5, the page's owner unit id +9, the cells +0x0d and +0x11 as in 0x1f, the
// stash grid implied. Unfiltered, D2R swapped the stored item onto the cursor, where the client never drew it. A put there is
// 0x45, not 0x18 (client 0x15f8b0, server 0x4c5570): 0x0d bytes, the cursor item's id +1, the owner's id +5, the cell +9 packed.
// The client moves nothing before the server answers, but it marks the cursor item pending (0x2c81d0 calls 0x1c6ac0, state
// 0x36) and ignores stack and swap clicks with it until an item packet for it arrives (0x1c6a40). D2R's own failure branches
// send none (telemetry only), so a refusal queues stash_affinity::Resend, which sends the item again (#1766).
template <class Put, class Swap>
constexpr auto MisplacedOnTab(const uint8_t* packet, size_t size, uint32_t viewPage, Put put, Swap swap) noexcept -> bool {
	if (packet == nullptr || size == 0 || viewPage == 0) {
		return false;
	}
	switch (packet[0]) {
	case 0x18:
		return size >= 17 && ReadU32(packet + 13) == 4 &&
		       !put(ReadU32(packet + 1), static_cast<int32_t>(ReadU32(packet + 5)), static_cast<int32_t>(ReadU32(packet + 9)));
	case 0x45:
		return size >= 0x0d &&
		       !put(ReadU32(packet + 1), static_cast<int32_t>(ReadU32(packet + 9) & 0xffff), static_cast<int32_t>(ReadU32(packet + 9) >> 16));
	case 0x14:
	case 0x1f:
		return size >= 0x15 && (packet[0] == 0x14 || ReadU32(packet + 9) == 4) &&
		       !swap(ReadU32(packet + 1), ReadU32(packet + 5), static_cast<int32_t>(ReadU32(packet + 0x11) & 0xffff),
		             static_cast<int32_t>(ReadU32(packet + 0x11) >> 16));
	default:
		return false;
	}
}

// #1756: the shared page a message names. 0x14 (+9), 0x45 (+5) and 0x55 (+5) carry the page owner's unit id; pageOf(owner) is
// its page (0 a page that is neither Maps nor Bossing, UINT32_MAX unknown), else the open tab says (viewPage), as it does for
// 0x18 and 0x1f, which name no owner. So a tab switch between the click and the server's tick cannot split the two checks.
template <class PageOf>
constexpr auto MessagePage(const uint8_t* packet, size_t size, uint32_t viewPage, PageOf pageOf) noexcept -> uint32_t {
	if (packet == nullptr || size == 0) {
		return viewPage;
	}
	const size_t at = packet[0] == 0x14 ? 9 : (packet[0] == 0x45 || packet[0] == 0x55) ? 5 : 0;
	const uint32_t page = at != 0 && size >= at + 4 ? pageOf(ReadU32(packet + at)) : UINT32_MAX;
	return page != UINT32_MAX ? page : viewPage;
}

// #1757: 0x55 (0x1d bytes, client 0x15f8b0 on a Ctrl+click or the pad's quick-move, server 0x4c7690) moves a stored item (id
// +1) with an empty cursor between the player and a shared page's owner (+5): from grid +9 cell +0x0d to grid +0x11 cell
// +0x15 (packed y << 16 | x); +0x19 is 0 into the owner's grid, 1 out of it (the client sends 1 when the source grid is 4).
// The client picks the first free cell (0x3865b0, not the cell tests the red cells hook), so a homed item lands anywhere and
// the affinity watch routes it, as for any quick-move; only an item with no home (homeless(id)) is refused, the one the tidy
// pass would move back to the inventory (#1737's flicker).
template <class Homeless>
constexpr auto QuickMoveOnTab(const uint8_t* packet, size_t size, uint32_t page, Homeless homeless) noexcept -> bool {
	return packet != nullptr && size >= 0x1d && page != 0 && packet[0] == 0x55 && ReadU32(packet + 0x19) == 0 &&
	       ReadU32(packet + 0x11) == 4 && homeless(ReadU32(packet + 1));
}

// #1744: 0x21 (0x15 bytes, handler 0x4c1940, sent by the client's click 0x2c81d0 when the items stack) stacks the cursor
// item (id +1) onto a stored one (id +5); +9 says the whole cursor stack fits, +0x0d is the target's grid (4 the stash,
// clamped below 5) and +0x11 its cell, packed y << 16 | x. D2R looks the target up by cell (0x472590 -> 0x474220) in the
// player's current inventory (0x34a360), which does not hold the Maps or Bossing page's stack: it logs "No item found
// at page: 4" and stacks nothing. So while one of those tabs is open, a stash 0x21 is the plugin's (StackOnto).
constexpr auto TabStack(const uint8_t* packet, size_t size, uint32_t viewPage) noexcept -> bool {
	return packet != nullptr && size >= 0x15 && viewPage != 0 && packet[0] == 0x21 && ReadU32(packet + 0x0d) == 4;
}

struct GuestMove {
	uint32_t stored, owner;
	bool swap;
};

constexpr auto GuestTake(const uint8_t* packet, size_t size, GuestMove& move) noexcept -> bool {
	if (packet == nullptr) return false;
	if (size == 0x15 && packet[0] == 0x14) {
		// +1 is the held item. Only the stored item can be withdrawn.
		move = {ReadU32(packet + 5), ReadU32(packet + 9), true};
		return true;
	}
	if ((size == 0x0d && packet[0] == 0x46) ||
	    (size == 0x1d && packet[0] == 0x55 && ReadU32(packet + 9) == 4 &&
	     ReadU32(packet + 0x11) == 0 && ReadU32(packet + 0x19) == 1)) {
		move = {ReadU32(packet + 1), ReadU32(packet + 5), false};
		return true;
	}
	return false;
}

// #1772: a take off a shared page is 0x46 (0x0d bytes: the item +1, the page's owner unit id +5; client 0x2c7080 via
// 0xec780, server 0x4c6480); 0x19 is the other grids' take. The client marks the item pending (0x1c6ac0). A Maps or Bossing
// stack past aff::WithdrawMax (up to StashMax, #1763) came onto the cursor whole and was not drawn. pageOf(owner) is the
// owner's page as for MessagePage (0 neither Maps nor Bossing, UINT32_MAX not found); big(id) says the item is such a stash
// stack. That take is the plugin's (stash_affinity::TakeOut), whose moves send the item again.
template <class PageOf, class Big>
constexpr auto BigTake(const uint8_t* packet, size_t size, PageOf pageOf, Big big) noexcept -> bool {
	if (packet == nullptr || size < 0x0d || packet[0] != 0x46) {
		return false;
	}
	const uint32_t page = pageOf(ReadU32(packet + 5));
	return page != 0 && page != UINT32_MAX && big(ReadU32(packet + 1));
}

// The host's game (offline or a TCP/IP host), null on a client or out of game. Signatures GameKey and GameById.
auto HostGame() noexcept -> void*;

// True while the padlock is on.
auto IsLocked() noexcept -> bool;
// For our own moves, which never reach the hooked messages: true while the padlock is on and this inventory item is a charm in
// the charm rows (any other item there stays movable, #2181). An item that cannot be read stays put. Holds takes the item's
// unit, the client's or the server's; HoldsHostItem finds the server's by its id on the game thread.
auto Holds(void* unit, int32_t row) noexcept -> bool;
auto HoldsHostItem(uint32_t id, int32_t row) noexcept -> bool;
// The same rule on the host for a TCP/IP guest's item; charms stay put until that guest's lock has arrived. Game thread.
auto GuestMoveAllowed(D2RL::PlayerHandle player, uint32_t id, int32_t row) noexcept -> bool;

// Hooks the server's message dispatch and listens for the padlock. Returns the report for the log.
void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

// The lock state and counters, for the status command.
void Counters(char* out, size_t size) noexcept;

}  // namespace inventory_lock
