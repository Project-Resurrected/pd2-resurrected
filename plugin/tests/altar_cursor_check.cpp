#include "ubers/altar_cursor.h"

#include <cstdio>
#include <initializer_list>

namespace {
using D2RL::Inventory::Result;
constexpr D2RL::PlayerHandle Host = 1, Guest = 2;
Result guestStatus = Result::Success;
D2RL::ItemHandle guestItem = 552;

auto Cursor(const D2RL::PluginContext*, D2RL::PlayerHandle player, D2RL::ItemHandle* held) noexcept -> Result {
	if (player == Host) return Result::NotFound;
	if (player != Guest) return Result::StaleHandle;
	*held = guestItem;
	return guestStatus;
}
}  // namespace

int main() {
	D2RL::InventoryService inventory {};
	int failures = 0;
	const auto check = [&](const char* name, bool ok) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
		if (!ok) ++failures;
	};
	const auto empty = [&](auto player) { return altar::CursorEmpty(nullptr, inventory, player); };
	check("missing cursor service blocks return", !empty(Guest));
	inventory.getCursorItem = Cursor;
	check("empty host cannot authorize a guest holding the ring", empty(Host) && !empty(Guest));
	guestStatus = Result::NotFound;
	check("inconsistent cursor read blocks return", !empty(Guest));
	guestItem = D2RL::InvalidItemHandle;
	for (auto status : {Result::Success, Result::Busy, Result::Unavailable, Result::StaleHandle, Result::OwnerMismatch}) {
		guestStatus = status;
		check("only explicit absence permits a move", !empty(Guest));
	}
	guestStatus = Result::NotFound;
	check("retry after placing the ring", empty(Guest));
	return failures;
}
