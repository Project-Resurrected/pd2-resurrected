// PD2's inventory hotkeys, configurable (#1567).
#pragma once

#include "hotkey_gate.h"
#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

namespace hotkeys {

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

// UI thread. True after a guest transfer was sent. Never queue another move on success.
auto SendGuestTransfer(pd2::hotkey_gate::Act act, const D2RL::Items::ItemInfo& item) noexcept -> bool;

// True when the stash bind is on and is Shift + right click (the stack tabs' take-out follows it, #2180).
auto StashBindIsShiftRight() noexcept -> bool;

// #2899, game thread: a Cube bind's move of a stack past its max stack (a stash tab holds 255, misc.txt 50): the max goes to
// the Cube and the rest stays home. One SDK transaction (debit in place + make in the Cube) when the SDK reads the count
// right; else stash_affinity::CutToCube (#1628). A failure moves nothing. A stack with rolls or a map's stats is not split
// and stays home. False: the stack fits, so the caller moves it whole.
auto CubeSplit(D2RL::PlayerHandle player, const D2RL::Items::ItemInfo& item, D2RL::Items::Result* status) noexcept -> bool;
}
