// A TCP/IP guest asks its host for a plugin channel for a time, not for a number of frames (#4068): with a fast screen it
// still says hello when the link takes a few seconds. common/connect_time.h, the event players' channel (Sacrifice Altar,
// stacked maps, entrance looks) and the quick-move channel.
#include "../core-events/maps/event_players.cpp"
#include "../core-ui/binds/transfer.cpp"
#include "connect_time.h"

#include <cstdio>
#include <utility>

namespace entrance_look {
void Joined(uint64_t) noexcept {}
void Received(const void*, uint32_t) noexcept {}
void Reset() noexcept {}
}  // namespace entrance_look
namespace altar {
void Host(Peer, uint16_t, const void*, uint32_t) noexcept {}
void Client(uint16_t, const void*, uint32_t) noexcept {}
}  // namespace altar
namespace hotkeys::binds {
void Execute(D2RL::PlayerHandle, const Request&) noexcept {}
}  // namespace hotkeys::binds

namespace {
namespace net = D2RL::Network;
namespace th = D2RL::Threads;
namespace life = D2RL::Lifecycle;
using Context = const D2RL::PluginContext*;
net::ConnectionState link = net::ConnectionState::Connecting;
th::Callback frame = nullptr;
void* token = nullptr;
int hellos = 0, fail = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	fail += ok ? 0 : 1;
}
void Frames(int count) {
	for (int i = 0; i < count; ++i) {
		if (const auto call = std::exchange(frame, nullptr)) {
			call(nullptr, token);
		}
	}
}
}  // namespace

int main() {
	pd2::ConnectTime time;
	Check(!time.Left(5), "no time before a game");
	time.Start(1000);
	Check(time.Left(1000) && time.Left(1000 + 29'999) && !time.Left(1000 + 30'000), "30 seconds, whatever the frame rate");
	time.Start(90'000);
	Check(time.Left(90'001), "the next game starts it again");

	D2RL::NetworkService network {};
	network.getChannelInfo = [](Context, net::ChannelHandle, net::ChannelInfo* info) noexcept {
		info->connectionState = link;
		return net::Result::Success;
	};
	network.sendToHost = [](Context, net::ChannelHandle, uint16_t id, const void*, uint32_t) noexcept {
		hellos += id == 1 ? 1 : 0;
		return net::Result::Success;
	};
	D2RL::ThreadService threads {};
	threads.runOnUiThread = [](Context, th::Callback call, void* data) noexcept {
		frame = call;
		token = data;
		return th::Result::Success;
	};
	threads.runOnGameThread = [](Context, th::Callback, void*) noexcept { return th::Result::Unavailable; };  // a guest
	D2RL::InventoryService inventory {};
	inventory.getLocalPlayer = [](Context, D2RL::PlayerHandle* player) noexcept {
		*player = 21;
		return D2RL::Inventory::Result::Success;
	};
	const life::GameplayEvent ready {.kind = life::GameplayEventKind::LocalPlayerReady, .playerId = 1, .sessionGeneration = 3};

	event_players::g_network = &network;
	event_players::g_threads = &threads;
	event_players::g_inventory = &inventory;
	event_players::OnSession(nullptr, &ready, nullptr);
	Frames(2000);
	Check(hellos == 0, "no hello while the link is being made");
	link = net::ConnectionState::Connected;
	Frames(60);
	Check(hellos == 1, "event players: hello after 2000 frames");

	hellos = 0;
	link = net::ConnectionState::Connecting;
	hotkeys::binds::network = &network;
	hotkeys::binds::threads = &threads;
	hotkeys::binds::Reset(nullptr, &ready, nullptr);
	Frames(2000);
	link = net::ConnectionState::Connected;
	Frames(60);
	Check(hellos > 0, "quick moves: hello after 2000 frames");
	return fail;
}
