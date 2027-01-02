// Socketed gems and runes apply their gems.txt mods once (#450), socket_rules.cpp.
#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

namespace d2r {
struct Game;
struct Unit;
}

// Hooks the socket mods function; `report` gets one entry. Returns how many rules were installed.
auto InstallSocketRules(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
auto SocketRuleCount() noexcept -> int;
// Live counters for the status command.
auto SocketRuleCounters(char* out, size_t size) noexcept -> void;
// Marks a gem or rune compact, as the hook does after it is socketed. Returns true when the flag was newly set.
auto MarkSocketedCompact(d2r::Unit* filler) noexcept -> bool;
// Game thread: split the player's stack `item` (on the cursor or in the inventory) in a later game update, leaving `keep`
// on it and the rest in the inventory (#2616). False when no split can be queued; the stack then stays whole.
auto QueueStackSplit(d2r::Unit* player, uint32_t item, int32_t keep) noexcept -> bool;
// Host, a hosted game (cube_stacks.cpp, #2129): whether a remote player's core-rules named its unit id on the sockets'
// channel, and that player's handle (game thread only). Unit ids start again in each game, so a name can be another game's
// guest. A handle is only given when its player is this game's unit (player_proof.h).
auto RemotePlayerNamed(uint32_t unitId) noexcept -> bool;
auto RemotePlayerHandle(const D2RL::PluginContext* context, d2r::Game* game, uint32_t unitId, D2RL::PlayerHandle* player) noexcept -> bool;
// Host, game thread (#3508): the unit ids remote players of this game named on the sockets' channel, and one Season
// Challenges credit for one of them, sent until its guest acknowledges. False when that guest sent no hello (no feature,
// or Standard).
auto RemotePlayerIds(d2r::Game* game, uint32_t (&out)[16]) noexcept -> int;
auto CreditRemotePlayer(d2r::Game* game, uint32_t unitId, const char* key, uint8_t mode) noexcept -> bool;
// Client: sends a chat command's text to the host over the sockets' channel (#1144); false when not connected.
auto SocketChatAvailable() noexcept -> bool;
namespace pd2::combat { struct Display; }
auto SendCombatDisplay(const D2RL::PluginContext* context, const pd2::combat::Display& report) noexcept -> bool;
auto SendChatCommandToHost(const D2RL::PluginContext* context, const char* text, uint32_t size) noexcept -> bool;
// The same from any thread: a client's host connection answers only on the UI thread (a worker-thread send returns
// NotConnected, #3431), so this queues the send there. True when queued.
auto QueueChatCommandToHost(const D2RL::PluginContext* context, const char* text, uint32_t size) noexcept -> bool;
