#include "generic/event_players.h"

int main() {
	event_players::Session start {77, 1, 10};
	start.Join(2);
	start.Join(2);
	start.Join(3);
	if (start.peers[1] != 3) return 1;
	auto now = start;
	auto owner = [&](unsigned actor, unsigned inventory, bool live = true) {
		return start.Owner(now, actor, [=](auto peer) { return live ? peer * 10 : 0; },
		                   [=](auto player) { return player == inventory; });
	};
	if (owner(1, 10) != 10 || owner(1, 20) || owner(2, 10)) return 2;
	if (owner(2, 20) != 20 || owner(3, 30) != 30 || owner(2, 20, false)) return 3;
	now.Leave(2);
	now.Join(4);
	if (owner(2, 20) || owner(2, 40) || owner(3, 30) != 30) return 4;
	++now.generation;
	if (owner(3, 30) || owner(1, 10)) return 5;
	now = {};
	if (owner(1, 10) || owner(2, 20)) return 6;
	return 0;
}
