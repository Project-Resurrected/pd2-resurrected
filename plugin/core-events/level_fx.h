// Level effects PD2 sends to players (level_fx.cpp): the act's darkness and a sound in a level.
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

// Packets 0x53 and 0x2c: the d2rAI-toolkit's knowledge/d2r-93847-addresses.md, "Level packets: act darkness (0x53) and level sound (0x2c)".
// PD2 0x1037dc70: switches the darkness (the act's eclipse, packet 0x53) of `unit`'s act for every client in game.
auto SetDarkness(d2r::Game* game, d2r::Unit* unit, bool on) noexcept -> void;
// SetDarkness for the act of `level`, found through a player in it (PD2 passes the level's act). False when no
// player is in the level.
auto SetLevelDarkness(d2r::Game* game, int32_t level, bool on) noexcept -> bool;
// A player's packet 0x2c carries D2R's own message ids up to 0x68 (0x1a-0x27 are its emotes), so a sounds.txt row that low
// goes with bit 15 set, which D2R's client drops (#3778). Rows end far below 0x8000.
constexpr int32_t LastSoundMessage = 0xff;
constexpr int32_t LowRowMark = 0x8000;
constexpr auto SoundId(int32_t row) noexcept -> int32_t { return row > LastSoundMessage ? row : row | LowRowMark; }
// The row a received id names, or 0 for one of D2R's messages.
constexpr auto SoundRow(int32_t id) noexcept -> int32_t { return id > LastSoundMessage ? id & ~LowRowMark : 0; }
// A unit's waiting sound message, as D2R's SoundPacket reads it: the id, and the player it goes to.
constexpr int UnitMessage = 0xb2, UnitMessageTo = 0xb8;
// Runs `send` with `id` for `player` as its message, then puts back what waited there. D2R's ClientMessage (0x491960) also
// marks the unit (+0x124 bit 0x400), and its next update then sends the message a second time.
template <class Send>
auto WithMessage(d2r::Unit* player, int32_t id, Send&& send) noexcept -> void {
	auto& message = *reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(player) + UnitMessage);
	auto& to = *reinterpret_cast<d2r::Unit**>(reinterpret_cast<uint8_t*>(player) + UnitMessageTo);
	const uint16_t oldMessage = message;
	d2r::Unit* const oldTo = to;
	message = static_cast<uint16_t>(id);
	to = player;
	send();
	message = oldMessage;
	to = oldTo;
}
// PD2 0x1037f240: plays sounds.txt row `sound` on each player in `level` (packet 0x2c), or on every player in game
// for a level of 0 or less (PD2's 0).
auto PlayLevelSound(d2r::Game* game, int32_t level, int32_t sound) noexcept -> void;
// The local player's HD look of a dark act in a map level (#3457): D2R's TaintedSun visual event, which the native
// client posts only in levels 40-46. Shown while the act's eclipse is on and the player is in a map level, cleared on
// its end, on leaving the maps and on the game's end. Returns 1 when installed.
auto InstallMapDarkness(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// The client side of PlayLevelSound (#3574): D2R's client drops a sounds.txt row in a player's packet 0x2c, so this plays
// it. Returns 1 when installed.
auto InstallSoundRows(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
