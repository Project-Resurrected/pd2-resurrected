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

auto Hosting() noexcept -> bool;
void HostGame(std::string_view game) noexcept;   // its own token is open: its own player and client join in

// Guest and any client
void GuestGame(std::string_view game) noexcept;  // the host's token
void GuestLeft() noexcept;
auto TakePresentation(char* out, size_t cap) noexcept -> size_t;  // frame; this process's own player, host or guest
void Relayed(const Relay& relay) noexcept;
auto PeerAllows(uint32_t unitId, std::string_view name, std::string_view look, int64_t now) noexcept -> bool;  // Relays::Allows
auto PeerAllows(std::string_view name, std::string_view look, int64_t now) noexcept -> bool;
auto ForChat(uint32_t sender, std::string_view name, uint32_t local, int64_t now) noexcept -> ChatPrefix;

}  // namespace pd2::presentation::link
