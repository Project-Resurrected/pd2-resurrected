// The weapon swap works after Recreate Game too (#4105). D2R's client keeps the worn weapon set in a UI flag, on for set II.
// A client that joins a game on set II gets the swap message (0x97), which flips the flag, so the flag must be off when a
// game starts. D2R clears its UI flags only on the way to and from the main menu, and D2RLoader's Recreate Game skips the
// menu: after a game left on set II the flag flips to set I while the host has set II. A swap request (client command 0x50)
// names the set the client sees and the host refuses a wrong one without an answer, so W was dead for the whole game.
// Here the flag goes off with the first message of a game. No SDK service reaches D2R's UI flags. The two engine functions
// come from the place where a finished trade puts this flag back; nothing is hooked.
#include "part_registry.h"

#include "sig.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/server_commands.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iterator>

namespace weapon_set {
namespace {

using sigscan::Kind;

// D2R 3.4.0 0x1edcd8 (trade.cpp, a finished trade): call UiFlags; lea r8, value; mov rdx, WeaponSetFlag; call SetUiFlag
#define PD2R_TRADE_SETS_FLAG "48 89 1d ?? ?? ?? ?? e8 ?? ?? ?? ?? 4c 8d 05 ?? ?? ?? ?? 48 ba 12 82 c0 9c 8e cf d7 f2 48 8b c8 e8 ?? ?? ?? ??"
sigscan::Entry UiFlags {"UiFlags", "weaponset", Kind::Rip, 8, 12, PD2R_TRADE_SETS_FLAG};
sigscan::Entry SetUiFlag {"SetUiFlag", "weaponset", Kind::Rip, 33, 37, PD2R_TRADE_SETS_FLAG};
#undef PD2R_TRADE_SETS_FLAG
sigscan::Entry* const Own[] = {&UiFlags, &SetUiFlag};

constexpr uint64_t WeaponSetFlag = 0xf2d7cf8e9cc08212;  // the flag's name hash, as in the pattern: on while set II is worn
constexpr uint8_t GameFlagsOpcode = 0x01;               // the host sends it once per game, before anything else

using UiFlagsFn = void* (*)() noexcept;
using SetUiFlagFn = void (*)(void* flags, uint64_t name, const bool* value) noexcept;
UiFlagsFn g_flags = nullptr;
SetUiFlagFn g_set = nullptr;

// Runs where the client handles the swap message too, and before the game's own one
void OnGameFlags(const D2RL::PluginContext*, const D2RL::Network::ServerCommandEvent*, void*) noexcept {
	const bool setTwo = false;
	g_set(g_flags(), WeaponSetFlag, &setTwo);
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	sigscan::Resolve(Own, std::size(Own), context->exeBase, nullptr, 0);
	for (const sigscan::Entry* e : Own) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, size, "FAILED (%s: %s)", e->name, sigscan::StateText(e->state));
			return;
		}
	}
	g_flags = reinterpret_cast<UiFlagsFn>(UiFlags.address);
	g_set = reinterpret_cast<SetUiFlagFn>(SetUiFlag.address);
	const D2RL::NetworkService* network = nullptr;
	const D2RL::Network::ServerCommandObserverRegistration registration {
	    .structSize = D2RL::Network::ServerCommandObserverRegistrationSize,
	    .opcodes = D2RL::ServerCommands::MakeOpcodeMask(GameFlagsOpcode),
	    .callback = OnGameFlags};
	D2RL::Network::ServerCommandObserverHandle handle {};
	const bool on = context->QueryService(&network) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceUnobserveServerCommandsFieldEnd) &&
	                network->observeServerCommands(context, &registration, &handle) == D2RL::Network::Result::Success;
	std::snprintf(report, size, on ? "weapon swap starts each game in step with the host" : "FAILED (no server command observer)");
}

}  // namespace weapon_set

namespace {

parts::PartReg g_part(180, "weaponset", weapon_set::Install);  // W and the I/II tabs work after Recreate Game on set II (#4105)

}  // namespace
