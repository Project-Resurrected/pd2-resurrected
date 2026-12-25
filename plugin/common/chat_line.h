// core-rules, core-ui: what only core-rules knows about a chat line of core-ui's own (#3597), over D2RLoader's
// PluginCommunicationService.
#pragma once

#include "player_store.h"

namespace pd2::chat {

inline constexpr char LineServiceName[] = "pd2r.chat-line";
struct LineService {
	// Any thread. The local character's mode; Unknown outside a game.
	persistence::ProgressMode (*mode)() noexcept;
	// UI thread. Runs show(arg), whose first chat push gets this badge id beside it, as a player's own line would.
	void (*badged)(const char* badge, void (*show)(void*) noexcept, void* arg) noexcept;
};

}  // namespace pd2::chat
