// core-rules, core-events, core-ui: a unit's waiting sound message (packet 0x2c), as D2R's SoundPacket (0x5397f0) reads it, and how
// to send one sound once.
#pragma once

#include <cstdint>

namespace d2r {
struct Unit;
}

namespace pd2 {

constexpr int UnitMessage = 0xb2, UnitMessageTo = 0xb8;  // the id, and the player it goes to

// The player says "I can't" (sounds.txt `<class>_impossible_1`), as a ClientMessage id. The client's table of a player's
// own lines (0x106b70) has it at 0x14; 1.13c and PD2 have it at 0x13, for which D2R's client has no player's line. PD2 sends it
// with no target (0x103b6d33, 0x103aa774, 0x103aa85f), so every client that gets the unit's update hears it.
constexpr int32_t SayCant = 0x14;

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

}  // namespace pd2
