#pragma once

#include "player_persistence.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace d2r { struct Game; struct Unit; }
namespace D2RL { struct PluginContext; }

namespace pd2::lan {

using Digest = std::array<uint8_t, 32>;
using Ticket = std::array<uint8_t, 16>;

inline constexpr char TimeBindPrefix[] = "time-bind ";
inline constexpr char TimeDisplayPrefix[] = "time-display ";
inline constexpr uint16_t TimeBindingMessage = 3;
struct TimeBinding {
	persistence::HomeIdentity identity;
	Digest digest;
	uint32_t unitId;
	char nonce[17];
};

void Start(const D2RL::PluginContext* context) noexcept;
void Stop() noexcept;
void GameLeft() noexcept;
auto ProgressAvailable() noexcept -> bool;
void RememberProgressHost(d2r::Game* game, d2r::Unit* player, const persistence::HomeIdentity& identity) noexcept;
auto ResolveProgressActor(d2r::Game* game, uint32_t unitId, persistence::LanWrite& write) noexcept -> bool;
auto Snapshot(void* client, Digest& digest, persistence::ProgressMode& mode) noexcept -> bool;
auto BeforeSave(d2r::Game* game, void* client, const Digest* digest, Ticket& ticket) noexcept -> bool;
auto AfterSave(d2r::Game* game, void* client, d2r::Unit* player, const Ticket& ticket,
               persistence::HomeIdentity& identity) noexcept -> bool;
auto TicketActive(const Ticket& ticket) noexcept -> bool;
auto IsCosmeticDisplay(const char* text, uint32_t size) noexcept -> bool;
auto GuestPortal(d2r::Game* game, d2r::Unit* unit, uint32_t clientId) noexcept -> int;
void SetGuestPortal(const Ticket& ticket, int choice) noexcept;
// The guest's aura; genesis, angelic and wings only with a held, verified presentation listing that look (#3540).
auto GuestAura(d2r::Game* game, d2r::Unit* unit, uint32_t clientId,
               bool& genesis, bool& angelic, bool& wings) noexcept -> int;
void SetGuestAura(const Ticket& ticket, int choice, int footsteps, int back) noexcept;
// Verified presentation (#3540): the companion's game token for this game, and a guest's signed presentation, which
// waits for its peer to bind to an admitted slot (presentation::link::Session holds both).
auto OpenPresentation(uint64_t epoch, std::string_view game, int64_t expires) noexcept -> bool;
void OfferPresentation(const D2RL::PluginContext* context, uint64_t channel, uint64_t peer,
                       const char* text, uint32_t size) noexcept;
// The host's own player: the name the game gives it (empty: none), and its presentation, checked and relayed like a
// guest's (#3603).
void HostName(char (&out)[16]) noexcept;
void PresentHost(std::string_view text) noexcept;
auto StillBound(d2r::Game* game, void* client, d2r::Unit* player, const Ticket& ticket) noexcept -> bool;
void RequestChat(const D2RL::PluginContext* context, uint64_t channel, uint64_t peer,
                 const char* text, uint32_t size) noexcept;
void PeerLeft(uint64_t peer) noexcept;

}  // namespace pd2::lan

void QueueBoundHostChat(const D2RL::PluginContext* context, uint32_t clientId, uint32_t unitId,
                        const pd2::lan::Ticket& ticket, const pd2::persistence::HomeIdentity& identity,
                        const char* text, uint32_t size) noexcept;
