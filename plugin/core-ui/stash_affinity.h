// Stash affinity (#1553): a map, bossing or map-material item quick-moved from the inventory into the stash goes to its
// reserved shared stash page and cell (common/stash_home.h), and the Maps tab's selected base's maps are swapped onto
// the Maps page.
#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

namespace stash_affinity {

// Starts the game-thread watch with the first game. Returns the report for the log.
void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

// The routing counters, for the status command.
void Counters(char* out, size_t size) noexcept;

// Any thread: the map base the Maps tab shows (its item code; 0 for none). The game thread moves the last base's maps
// back to their tier's page and this one's onto the Maps page.
void ShowBase(uint32_t code) noexcept;

// Any thread: whether the Maps or Bossing tab is on screen (and its shared page), so the game thread tidies their pages
// and the message hook refuses a drop into a cell that is not the item's own (#1726).
void SetTabOpen(bool open, uint32_t page = 0) noexcept;

// Any thread (#2620): whether the stash panel is up. While it is closed no tab counts as open; it opens again on the tab
// it kept.
void SetStashOpen(bool open) noexcept;

// Any thread: the shared page of the open Maps or Bossing tab, 0 when neither is open.
auto ViewPage() noexcept -> uint32_t;

// Any thread (#1744): queues a hand drop's stack of the cursor item (runtime id) onto a stored stack (runtime id) for
// the game thread, which merges them through Merge when the stack sits on its own cell of the open tab's page and both
// are the same stackable item; otherwise the cursor item stays. False when nothing could be queued.
auto StackOnto(uint32_t cursorId, uint32_t targetId) noexcept -> bool;

// Any thread (#1766): queues for the game thread a resend of the item (runtime id) a refused move left pending on the
// client: the cursor item, or a quick-moved item still in the inventory or Cube. False when nothing could be queued.
auto Resend(uint32_t itemId) noexcept -> bool;

// #2899, game thread: an item's count read off the native item (stat 70); the loader's ItemInfo.quantity misreads PD2's
// map currency and boss parts (#1628). 0 when it cannot be read.
auto StackCount(D2RL::ItemHandle item) noexcept -> int32_t;

// #2899, game thread: `take` units of a stash stack of `had` (read by StackCount) to the Cube, for the Cube binds when the SDK
// misreads the count and so cannot debit it. The take is made new in the Cube (createItem; these items carry no rolls) and
// the source is cut to the rest (natively past 50), each read back; a failed step puts it back as QuickWithdraw does. The
// source is then moved onto its own cell, so the client draws its new count.
auto CutToCube(D2RL::PlayerHandle player, const D2RL::Items::ItemInfo& item, int32_t had, int32_t take) noexcept -> D2RL::Items::Result;

// Any thread (#1772): queues for the game thread a click's take (0x46) of a reserved-page stack past WithdrawMax: the stack
// moves to the inventory, and the watch's next pass splits WithdrawMax of it onto the cursor and sends the rest home
// (Withdraw). False when nothing could be queued.
auto TakeOut(uint32_t itemId) noexcept -> bool;

struct GuestWithdrawal {
	uint32_t id, page, code;
	int32_t count;
	bool hand;
};
// Re-publish the source and actual cursor before the command's sender handle expires.
void RefreshGuest(D2RL::PlayerHandle player, const GuestWithdrawal& take) noexcept;
void WithdrawGuest(D2RL::PlayerHandle player, const GuestWithdrawal& take) noexcept;
// Match the sender during dispatch. The scheduled watch resolves the peer again for a stack.
auto StackGuest(D2RL::PlayerHandle player, uint32_t cursor, uint32_t target, uint32_t cell) noexcept -> bool;
auto RefuseGuestPut(D2RL::PlayerHandle player, uint32_t cursor, uint32_t page, uint32_t cell) noexcept -> bool;
// During dispatch, verify the backpack source on the sender before allowing a reserved quick deposit.
auto RefuseGuestDeposit(D2RL::PlayerHandle player, uint32_t id, uint32_t cell, uint32_t grid) noexcept -> bool;
auto SendGuestDeposit(uint32_t id, uint32_t code, int32_t x, int32_t y) noexcept -> bool;

// Any thread (#2116): the tabs (GlowMaps, GlowBossing) a quick-moved item went home to since the last call; clears them.
constexpr uint32_t GlowMaps = 1, GlowBossing = 2;
auto TakeGlow() noexcept -> uint32_t;
// Any thread (#2116): the bases (bit = base index) of the tier's maps quick-moved home since the last call; clears them.
auto TakeMapGlow(int32_t tier) noexcept -> uint32_t;

// Any thread: the base the Maps tab shows (0 for none).
auto WantedBase() noexcept -> uint32_t;

}  // namespace stash_affinity
