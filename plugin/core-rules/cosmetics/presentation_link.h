// core-rules: the per-launch companion link and the guest side of verified presentation (#3540). The protocol is in
// docs/features/cosmetic-rewards.md#verified-presentation. Every pipe call runs on this module's worker thread; game,
// UI and frame callers only queue work or take finished results.
#pragma once

#include "presentation.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace pd2::presentation::link {

// host -> peers: the host's record of one accepted presentation (title and badge for #3542)
#pragma pack(push, 1)
struct Relay {
	uint32_t unitId;
	int64_t expires;
	uint32_t looks;
	char title[appearance::MaxIdSize + 1];
	char badge[appearance::MaxIdSize + 1];
};
#pragma pack(pop)

void Start() noexcept;  // reads PD2R_PRESENTATION_PIPE; without it account looks stay off for every guest
void Stop() noexcept;

// Host: ask the companion for this game's token; lan::OpenPresentation receives it with the same epoch.
void OpenGame(uint64_t epoch) noexcept;
void CloseGame(std::string_view game) noexcept;

// Guest: the host's game token arrived, or the game ended.
void GuestGame(std::string_view game) noexcept;
void GuestLeft() noexcept;
// Frame: the presentation to send to the host now, if any (size 0: none). Also starts due requests and refreshes.
auto TakePresentation(char* out, size_t cap) noexcept -> size_t;

// Host: accepted presentations to relay; any client: what the host relayed.
void QueueRelay(const Relay& relay) noexcept;
auto TakeRelays(Relay* out, size_t cap) noexcept -> size_t;
void Relayed(const Relay& relay) noexcept;
auto Peer(uint32_t unitId, int64_t now, Relay& out) noexcept -> bool;

}  // namespace pd2::presentation::link
