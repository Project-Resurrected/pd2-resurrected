// core-rules: this process's verified presentation parts (#3540), wired to the game, network and companion.
#pragma once

#include "presentation_link.h"

namespace pd2::presentation::link {

void Start() noexcept;  // reads PD2R_PRESENTATION_PIPE; without it guests show no account looks
void Stop() noexcept;

// Host
auto Session() noexcept -> HostSession&;
void OpenGame(uint64_t epoch) noexcept;          // Session().Begin(epoch) first; the token arrives through lan
void CloseGame(const char* token) noexcept;      // after Session().End

// Guest and any client
void GuestGame(std::string_view game) noexcept;  // the host's token
void GuestLeft() noexcept;
auto TakePresentation(char* out, size_t cap) noexcept -> size_t;  // frame
void Relayed(const Relay& relay) noexcept;
auto Peer(uint32_t unitId, int64_t now, Relay& out) noexcept -> bool;  // for the name display (#3542)

}  // namespace pd2::presentation::link
