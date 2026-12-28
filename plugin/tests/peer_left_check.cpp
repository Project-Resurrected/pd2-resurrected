// Guests that left a TCP/IP game free their slots when the next one joins (#3728), with the loader's answers and no
// Disconnected event. common/peer_left.h, and the event players' channel behind the Sacrifice Altar and the map stacks.
#include "../core-events/maps/event_players.cpp"
#include "peer_left.h"

#include <cstdio>
#include <set>

namespace entrance_look {
void Joined(uint64_t) noexcept {}
void Received(const void*, uint32_t) noexcept {}
void Reset() noexcept {}
}  // namespace entrance_look
namespace altar {
void Host(Peer, uint16_t, const void*, uint32_t) noexcept {}
void Client(uint16_t, const void*, uint32_t) noexcept {}
}  // namespace altar

namespace {
using D2RL::Network::PeerHandle;
using D2RL::Network::Result;
std::set<PeerHandle> here;
Result live = Result::Success;
unsigned asked = 0;
bool lockFree = true;
int fail = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	fail += ok ? 0 : 1;
}

// Loader 1.4.0-beta's sendToClient
auto Send(const D2RL::PluginContext*, D2RL::Network::ChannelHandle, PeerHandle peer, uint16_t, const void* data, uint32_t size) noexcept
	-> Result {
	++asked;
	if (event_players::g_lock.try_lock()) event_players::g_lock.unlock();
	else lockFree = false;
	if (!data || !size) return Result::InvalidArgument;
	return here.contains(peer) ? live : Result::StaleHandle;
}

auto Listed(PeerHandle peer) -> bool {
	for (const auto p : event_players::Current().peers) {
		if (p == peer) return true;
	}
	return false;
}

void Join(PeerHandle peer) {
	here.insert(peer);
	const uint8_t hello = 1;
	event_players::OnHello(nullptr, 1, peer, event_players::Hello, &hello, sizeof(hello), nullptr);
}
}  // namespace

int main() {
	D2RL::NetworkService network {};
	network.sendToClient = Send;

	here = {5};
	Check(!pd2::peers::Left(network, nullptr, 1, 5), "a guest that is here has not left");
	Check(pd2::peers::Left(network, nullptr, 1, 6), "a stale handle has");
	for (const Result busy : {Result::Busy, Result::RateLimited, Result::Unavailable, Result::NotConnected, Result::NotFound}) {
		live = busy;
		Check(!pd2::peers::Left(network, nullptr, 1, 5), "any other answer keeps the guest");
	}
	live = Result::Success;
	asked = 0;
	Check(!pd2::peers::Left(network, nullptr, 1, 0) && asked == 0, "an empty slot is not asked");

	event_players::g_network = &network;
	event_players::g_session = {.generation = 77, .localId = 1, .local = 10};
	here = {};
	Join(1);  // the host's own in-process connection
	Join(2);  // a guest that stays
	const auto stays = event_players::Current().connections[1];
	bool all = true;
	for (PeerHandle peer = 3; peer < 23; ++peer) {
		Join(peer);
		all = all && Listed(peer);
		here.erase(peer);  // it leaves; the loader sends no event
	}
	Check(all, "each of twenty guests in a row gets a slot");
	Check(Listed(1) && Listed(2) && event_players::Current().connections[1] == stays, "the host and the guest that stays keep theirs");
	here.insert(22);
	for (PeerHandle peer = 30; peer < 35; ++peer) Join(peer);
	Check(Listed(1) && Listed(2) && Listed(22) && Listed(30) && Listed(34), "a full game of eight all have one");
	asked = 0;
	Join(34);
	Check(asked == 0, "a repeated hello asks nobody");
	Check(lockFree, "no SDK call under the table's lock");

	std::printf("%s\n", fail ? "FAILED" : "ALL PASS");
	return fail ? 1 : 0;
}
