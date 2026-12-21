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
auto GuestPortal(d2r::Unit* unit) noexcept -> int;
void SetGuestPortal(const Ticket& ticket, int choice) noexcept;
// The guest's aura; genesis and angelic only with a held, verified presentation listing that look (#3540).
auto GuestAura(d2r::Unit* unit, bool& genesis, bool& angelic) noexcept -> int;
void SetGuestAura(const Ticket& ticket, int choice, int footsteps) noexcept;
// Verified presentation (#3540): the companion's game token for this game, a guest's signed presentation, and the
// token the host broadcasts (generation changes when it does; empty while none holds).
void OpenPresentation(uint64_t epoch, std::string_view game, int64_t expires) noexcept;
void OfferPresentation(const D2RL::PluginContext* context, uint64_t channel, uint64_t peer,
                       const char* text, uint32_t size) noexcept;
auto PresentationGame(char (&out)[65], uint64_t& generation) noexcept -> bool;
auto StillBound(d2r::Game* game, void* client, d2r::Unit* player, const Ticket& ticket) noexcept -> bool;
void RequestChat(const D2RL::PluginContext* context, uint64_t channel, uint64_t peer,
                 const char* text, uint32_t size) noexcept;
void PeerLeft(uint64_t peer) noexcept;

}  // namespace pd2::lan

void QueueBoundHostChat(const D2RL::PluginContext* context, uint32_t clientId, uint32_t unitId,
                        const pd2::lan::Ticket& ticket, const pd2::persistence::HomeIdentity& identity,
                        const char* text, uint32_t size) noexcept;
