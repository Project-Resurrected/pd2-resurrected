// Client registration and host dispatch for PD2's server chat commands.
#pragma once

#include <D2RLPlugin/api.h>
#include <cstddef>
#include <cstdint>

#include "sig.h"

namespace d2r {
struct Game;
struct Unit;
}

auto InstallChatCommands(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
auto LanChatHostAvailable() noexcept -> bool;
auto CosmeticCommandsAvailable() noexcept -> bool;
void SelectCosmetic(const D2RL::PluginContext* context, const char* verb, const char* choice) noexcept;
void StopChatCommands() noexcept;
void NotifyPortalUnlock(void* client) noexcept;
void NotifyGuestTimeBinding(void* nativeClient, bool verified) noexcept;
extern sigscan::Entry* const ChatCommandUses[4];
namespace pd2::persistence { struct HomeIdentity; }
void RememberLocalHome(d2r::Game* game, d2r::Unit* player, const pd2::persistence::HomeIdentity* identity) noexcept;

auto NoExpAwardAvailable() noexcept -> bool;
void SetNoExpCommandAvailable(bool registered) noexcept;
auto ToggleNoExp(d2r::Unit* player) noexcept -> const char*;

// Home validation and initial town placement have independent engine dependencies.
auto ValidateHomeCommand(d2r::Game* game, d2r::Unit* player, int act) noexcept -> const char*;
auto HomePlacementAvailable() noexcept -> bool;
void InstallSetHomePlacement(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept;
extern sigscan::Entry* const SetHomePlacementUses[3];
