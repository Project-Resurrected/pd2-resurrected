#include "skill/royal_fire_seeds.h"

#include <cstdio>

using pd2r::skills::RoyalFireSeeds;
using Side = RoyalFireSeeds::Side;

int main() {
	constexpr uint32_t id = 0x12345678, first = 0x45678;
	RoyalFireSeeds host;
	if (host.Next(Side::Server, id) != first || host.Next(Side::Server, id + 1) != first + 1 ||
	    host.Next(Side::Server, id) != pd2r::skills::CastStep(first) || host.Next(Side::Client, id) != first) {
		std::puts("Casts must advance independently per controller and side");
		return 1;
	}

	const auto listener = host.Listener();
	if (listener.kind != D2RL::Lifecycle::GameplayEventKind::GameLeft) {
		return 1;
	}
	listener.callback(nullptr, nullptr, listener.userData);
	RoyalFireSeeds guest;
	for (int cast = 1; cast <= 4; ++cast) {
		const auto server = host.Next(Side::Server, id);
		const auto client = host.Next(Side::Client, id);
		const auto fresh = guest.Next(Side::Client, id);
		if (server != fresh || client != fresh) {
			std::printf("Game 2 cast %d: server %u, client %u, fresh guest %u\n", cast, server, client, fresh);
			return 1;
		}
	}
	return 0;
}
