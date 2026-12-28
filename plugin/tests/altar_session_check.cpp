#include "ubers/altar_session.h"

int main() {
	using namespace altar;
	Command packet {42, 123}, cmd {};
	if (!Decode(Confirm, &packet, sizeof packet, cmd) || cmd.runtimeId != 123 ||
	    Decode(Confirm, nullptr, sizeof packet, cmd) || Decode(Confirm, &packet, sizeof packet - 1, cmd) ||
	    Decode(Open, &packet, sizeof packet, cmd) || Decode(Cancel, &packet, sizeof packet, cmd) ||
	    Decode(Recover, &packet, sizeof packet, cmd)) return 1;
	packet.reserved = 9;
	if (Decode(Confirm, &packet, sizeof packet, cmd)) return 2;
	packet = {0, 123};
	if (!Decode(Recover, &packet, sizeof packet, cmd) || Decode(Confirm, &packet, sizeof packet, cmd)) return 3;
	packet = {42, 0};
	if (!Decode(Cancel, &packet, sizeof packet, cmd)) return 4;

	event_players::Session before {7, 1, 10};
	before.Join(2);
	before.Join(3);
	auto now = before;
	now.Leave(2);
	now.Join(2);
	if (before.Same(now, 0) || !before.Same(now, 1)) return 5;
	Grant grant {7, 11, 12, 13, 2, 42, before.connections[0]};
	if (grant.Take(8, 1, 2, 42) || grant.Take(7, 1, 3, 42) ||
	    grant.Take(7, 0, 2, 42) || grant.Take(7, 1, 2, 41) ||
	    grant.Take(7, now.connections[0], 2, 42)) return 6;
	if (!grant.Take(7, 1, 2, 42) || grant.Take(7, 1, 2, 42)) return 7;

	// The page's amulets, the quest one too (#3825); a charm on another custom page is not ours.
	using D2RL::Items::MakeItemCode;
	if (!TakesCode(MakeItemCode("amu")) || !TakesCode(MakeItemCode("vip")) || TakesCode(MakeItemCode("cm1"))) return 21;

	// The same unit has distinct client and server handles, even on a listen host.
	using D2RL::Items::ItemInfo;
	const ItemInfo client {.handle = 101, .runtimeId = 9};
	const ItemInfo server {.handle = 202, .runtimeId = 9};
	const ItemInfo replacement {.handle = 303, .runtimeId = 10};
	const auto selected = SlotId(client);
	int moves = 0, rolls = 0;
	auto move = [&](auto handle) { return handle == server.handle && ++moves == 2; };
	auto roll = [&](auto handle) { if (handle == server.handle) ++rolls; };
	if (ConfirmItem(selected, replacement, move, roll) || moves || rolls) return 8;
	if (ConfirmItem(selected, server, move, roll) || rolls) return 9;
	if (!ConfirmItem(selected, server, move, roll) || rolls != 1) return 10;
	// Both SP and a connected listen host can queue the local return. A busy
	// queue must never redirect an item to the network.
	using Result = D2RL::Threads::Result;
	if (Remote(Result::Success) || Remote(Result::Busy) || Remote(Result::OwnerInactive) ||
	    !Remote(Result::Unavailable)) return 11;
	for (auto result : {Result::Success, Result::Unavailable}) {
		ItemInfo item = server;
		int transfers = 0;
		bool full = true;
		auto recover = [&] {
			return ReturnItem(selected, item, [&](auto handle) {
				if (full || handle != server.handle) return false;
				item = {};
				++transfers;
				return true;
			});
		};
		if (Remote(result) != (result == Result::Unavailable) || recover() || item.handle != server.handle) return 17;
		full = false;
		if (!recover() || recover() || transfers != 1) return 18;
	}
	auto unexpected = [](auto) { return true; };
	if (ReturnItem(selected, replacement, unexpected) || ReturnItem(SlotId({}), {}, unexpected) ||
	    ReturnItem(selected, ItemInfo {.runtimeId = 9}, unexpected)) return 19;

	// Both panels were granted before either player confirmed. The game thread
	// returns each original before trying to take the shared roll. Test both
	// orders and both legitimate outcomes, including a reconnect after the roll.
	for (bool guestFirst : {false, true}) {
		for (bool wins : {false, true}) {
			int32_t stage = 8;
			int returned[2] {}, successes[2] {}, bricks[2] {};
			auto confirm = [&](int who, bool space) {
				return ConfirmItem(selected, server, [&](auto) {
					if (!space) return false;
					++returned[who];
					return true;
				}, [&](auto) {
					if (!ClaimAttempt(stage, 8, 9)) return;
					if (wins) ++successes[who];
					else ++bricks[who];
				});
			};
			const int first = guestFirst ? 1 : 0, second = 1 - first;
			if (confirm(first, false) || stage != 8 || returned[first]) return 12;
			if (!confirm(first, true) || !confirm(second, true) || stage != 9) return 13;
			if (returned[first] != 1 || returned[second] != 1 || successes[first] != int(wins) ||
			    bricks[first] != int(!wins) || successes[second] || bricks[second]) return 14;
			now.Leave(2);
			now.Join(2);
			if (ClaimAttempt(stage, 8, 9)) return 15;
			stage = 8;  // next kill
			if (!ClaimAttempt(stage, 8, 9)) return 16;
		}
	}
	return 0;
}
