#pragma once

#include "hotkey_gate.h"
#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/threads.h>

namespace hotkeys::binds {
namespace items = D2RL::Items;
using C = items::ItemContainer;
constexpr auto Box = items::MakeItemCode('b', 'o', 'x', ' ');

// Channel 4 v1 has one intent. The sender supplies no player, destination, handle or debit.
struct Request {
	uint64_t session, serial;
	uint32_t id, code;
	C from;
	int32_t x, y, quantity;
};
static_assert(sizeof(Request) == 40);

constexpr bool Valid(const Request& r) noexcept {
	return r.session && r.serial && r.id && r.code && r.code != Box && (r.from == C::Inventory || r.from == C::Cube);
}

constexpr bool Matches(const Request& r, const items::ItemInfo& item) noexcept {
	return Valid(r) && item.runtimeId == r.id && item.code == r.code && item.container == r.from &&
	       item.x == r.x && item.y == r.y && item.quantity == r.quantity;
}

void Execute(D2RL::PlayerHandle player, const Request& request) noexcept;
bool Install(const D2RL::PluginContext* context, const D2RL::ThreadService* threads) noexcept;
bool Send(const items::ItemInfo& item) noexcept;
struct ConnectionId {
	uintptr_t generation;
	uint64_t epoch;
	bool operator==(const ConnectionId&) const = default;
};
ConnectionId CurrentGuest() noexcept;
bool Send(const items::ItemInfo& item, ConnectionId expected) noexcept;
}  // namespace hotkeys::binds
