// core-rules: the clients that watch a server room, for a missile only the server makes (#2139). Header-only for its host check.
#pragma once

#include <cstdint>

namespace pd2::room_send {

// D2R 93847 room: +0x68 the watching clients (Client*, sorted), +0x70 their count (read by 0x2efb20, which the room
// change sync 0x48f4f0 diffs). Client +4: 4 in game.
constexpr int RoomClients = 0x68, RoomClientCount = 0x70;
constexpr int ClientState = 4, ClientInGame = 4;

// Calls send(client) once for each in-game client watching `room`; returns how many.
template <typename Send>
auto ToWatchers(const uint8_t* room, Send send) noexcept -> int {
	if (room == nullptr) {
		return 0;
	}
	void* const* clients = *reinterpret_cast<void* const* const*>(room + RoomClients);
	const uint64_t count = *reinterpret_cast<const uint64_t*>(room + RoomClientCount);
	int sent = 0;
	for (uint64_t i = 0; clients != nullptr && i < count; ++i) {
		const auto* client = static_cast<const uint8_t*>(clients[i]);
		if (client != nullptr && *reinterpret_cast<const int32_t*>(client + ClientState) == ClientInGame) {
			send(clients[i]);
			++sent;
		}
	}
	return sent;
}

}  // namespace pd2::room_send
