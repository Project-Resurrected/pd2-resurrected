// Exercise the registered SDK callbacks and delayed game work without a game.
#include "../core-rules/item/stack_split_network.h"
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/network.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

using namespace pd2::directsplit;
namespace net = D2RL::Network;
namespace life = D2RL::Lifecycle;
namespace th = D2RL::Threads;
using Context = const D2RL::PluginContext*;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

namespace {
net::ChannelRegistration reg {};
life::GameplayEventListener ready {};
th::Callback queued {};
void* ticket {};
bool available = true, busy = false, connected = true;
int transfers = 0, resolutions = 0;
Intent wire {};
constexpr uint64_t channel = 91, peer = 7;
D2RL::NetworkService network {sizeof(network), 1};
D2RL::LifecycleService lifecycle {sizeof(lifecycle), 1};
}

int main() {
	D2RL::PluginApi api {.apiSize = sizeof(api)};
	api.queryService = [](Context, D2RL::ServiceId id, uint32_t, const void** out) noexcept {
		if (id == network.Id) *out = &network;
		else if (id == lifecycle.Id) *out = &lifecycle;
		else return D2RL::ServiceQueryResult::Unavailable;
		return D2RL::ServiceQueryResult::Success;
	};
	D2RL::PluginContext ctx {.contextSize = sizeof(ctx), .api = &api};
	lifecycle.registerGameplayEventListener = [](Context, const life::GameplayEventListener* l, life::ListenerHandle*) noexcept {
		ready = *l;
		return life::Result::Success;
	};
	network.registerChannel = [](Context, const net::ChannelRegistration* r, net::ChannelHandle* handle) noexcept {
		reg = *r;
		*handle = channel;
		return net::Result::Success;
	};
	network.getChannelInfo = [](Context, uint64_t, net::ChannelInfo* info) noexcept {
		info->state = net::ChannelState::Active;
		info->connectionState = connected ? net::ConnectionState::Connected : net::ConnectionState::Rejected;
		info->compatibilityToken = SplitV1;
		return net::Result::Success;
	};
	network.sendToHost = [](Context c, uint64_t ch, uint16_t id, const void* data, uint32_t size) noexcept {
		if (size == sizeof(wire)) std::memcpy(&wire, data, size);
		reg.hostMessage(c, ch, peer, id, data, size, nullptr);
		return net::Result::CallbackFault; // delivery cannot be ruled out
	};
	network.sendToClient = [](Context c, uint64_t ch, uint64_t to, uint16_t id, const void* data, uint32_t size) noexcept {
		CHECK(to == peer);
		reg.clientMessage(c, ch, id, data, size, nullptr);
		return net::Result::Success;
	};
	network.getPeerPlayer = [](Context, uint64_t ch, uint64_t from, D2RL::PlayerHandle* player) noexcept {
		CHECK(ch == channel && from == peer);
		++resolutions;
		*player = 42;
		return available ? net::Result::Success : net::Result::NotConnected;
	};
	D2RL::ThreadService threads {sizeof(threads), 1};
	threads.runOnUiThread = [](Context, th::Callback, void*) noexcept { return th::Result::Success; };
	threads.runOnGameThread = [](Context, th::Callback fn, void* data) noexcept {
		if (busy) return th::Result::Busy;
		queued = fn;
		ticket = data;
		return th::Result::Success;
	};
	InstallChannel(&ctx, &threads, [](uint64_t player, const Intent&) noexcept {
		CHECK(player == 42);
		++transfers;
		return Result::Committed;
	});
	Intent click {.seen = {7, 11, 50, 0}, .grid = D2RL::Items::ItemContainer::Inventory};
	CHECK(reg.localChannelId == 2 && reg.compatibilityToken == SplitV1 && !SendSplit(click));
	// #4166: the host answers a guest before, or without, a local player
	static uint64_t early;
	const auto usual = network.sendToClient;
	network.sendToClient = [](Context, uint64_t, uint64_t, uint16_t, const void* data, uint32_t size) noexcept {
		std::memcpy(&early, data, size);
		return net::Result::Success;
	};
	reg.hostMessage(&ctx, channel, peer, 1, &SplitV1, sizeof(SplitV1), nullptr);
	CHECK(early);
	network.sendToClient = usual;
	ready.callback(&ctx, nullptr, nullptr);
	connected = false;
	CHECK(!SendSplit(click) && !queued);
	connected = true;
	busy = true;
	CHECK(SendSplit(click) && !queued);
	busy = false;
	CHECK(SendSplit(click) && queued && !resolutions);
	available = false;
	queued(&ctx, ticket);
	CHECK(resolutions == 1 && !transfers);
	available = true;
	CHECK(SendSplit(click));
	queued(&ctx, ticket);
	CHECK(transfers == 1);
	reg.hostMessage(&ctx, channel, peer, 2, &wire, sizeof(wire), nullptr);
	queued(&ctx, ticket);
	CHECK(transfers == 1 && resolutions == 3);
	CHECK(SendSplit(click));
	const auto stale = ticket;
	net::ConnectionEvent end {.structSize = sizeof(end), .channel = channel, .peer = peer, .state = net::ConnectionState::Disconnected};
	reg.connectionState(&ctx, &end, nullptr);
	CHECK(!SendSplit(click));
	ready.callback(&ctx, nullptr, nullptr);
	CHECK(SendSplit(click));
	queued(&ctx, stale);
	CHECK(transfers == 1);
	queued(&ctx, ticket);
	CHECK(transfers == 2);

	// #3728: twenty guests join and leave without a Disconnected event; the first guest stays.
	static uint64_t here, token;
	network.sendToClient = [](Context, uint64_t, uint64_t to, uint16_t id, const void* data, uint32_t) noexcept {
		if (to != peer && to != here) return net::Result::StaleHandle;
		if (id == 1) std::memcpy(&token, data, sizeof(token));
		return net::Result::Success;
	};
	const auto hello = [&](uint64_t from) {
		here = from;
		token = 0;
		reg.hostMessage(&ctx, channel, from, 1, &SplitV1, sizeof(SplitV1), nullptr);
		return token;
	};
	const auto stays = hello(peer);
	CHECK(stays);
	for (uint64_t from = 100; from < 120; ++from) CHECK(hello(from));
	CHECK(hello(peer) == stays);

	// #4166: the local player's game starts, or ends without naming a peer. The guest of another game is still connected, so
	// it keeps its token. The one that left gets a new slot.
	const auto other = hello(200);
	ready.callback(&ctx, nullptr, nullptr);
	CHECK(hello(200) == other);
	end.peer = net::InvalidPeerHandle;
	reg.connectionState(&ctx, &end, nullptr);
	CHECK(hello(200) == other);
	CHECK(hello(119) != 0 && hello(200) != other);

	// #4068: a guest whose link takes more frames than a fast screen draws in a few seconds still says hello.
	static th::Callback frame;
	static net::ConnectionState link;
	static int hellos;
	threads.runOnUiThread = [](Context, th::Callback fn, void*) noexcept {
		frame = fn;
		return th::Result::Success;
	};
	network.getChannelInfo = [](Context, uint64_t, net::ChannelInfo* info) noexcept {
		*info = {.compatibilityToken = SplitV1, .state = net::ChannelState::Active, .connectionState = link};
		return net::Result::Success;
	};
	network.sendToHost = [](Context, uint64_t, uint16_t id, const void*, uint32_t) noexcept {
		hellos += id == 1;
		return net::Result::Success;
	};
	link = net::ConnectionState::Connecting;
	ready.callback(&ctx, nullptr, nullptr);
	for (int i = 0; i < 2000; ++i) std::exchange(frame, [](Context, void*) noexcept {})(&ctx, nullptr);
	CHECK(!hellos);
	link = net::ConnectionState::Connected;
	for (int i = 0; i < 60; ++i) std::exchange(frame, [](Context, void*) noexcept {})(&ctx, nullptr);
	CHECK(hellos);
}
