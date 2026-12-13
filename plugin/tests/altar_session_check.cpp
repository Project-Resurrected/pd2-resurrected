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
	Grant grant {7, 11, 12, 13, 2, 20, 42, before.connections[0]};
	if (grant.Take(8, 1, 2, 20, 42) || grant.Take(7, 1, 3, 20, 42) ||
	    grant.Take(7, 1, 2, 30, 42) || grant.Take(7, 1, 2, 20, 41) ||
	    grant.Take(7, now.connections[0], 2, 20, 42)) return 6;
	if (!grant.Take(7, 1, 2, 20, 42) || grant.Take(7, 1, 2, 20, 42)) return 7;

	int moves = 0, rolls = 0;
	auto move = [&] { return ++moves == 2; };
	auto roll = [&] { ++rolls; };
	if (ConfirmItem(123, 456, move, roll) || moves || rolls) return 8;
	if (ConfirmItem(123, 123, move, roll) || rolls) return 9;
	if (!ConfirmItem(123, 123, move, roll) || rolls != 1) return 10;
	Attempts attempts;
	if (attempts.Spend(nullptr) || attempts.Spend("") || !attempts.Spend("Guest") ||
	    !attempts.Spend("Host") || attempts.Spend("Guest") || !attempts.Spend("Other")) return 11;
	attempts = {};
	if (!attempts.Spend("Guest")) return 12;
	return 0;
}
