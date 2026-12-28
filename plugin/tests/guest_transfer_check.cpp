// Exercise the real channel callbacks with delayed game-thread work and recycled peers.
#include "../core-ui/binds/transfer.cpp"
#include <cstdio>

namespace hotkeys::binds {
namespace {
void* queued;
uint64_t welcome;
unsigned executed;
bool stale, busy, reassigned;
int failures;
void Check(bool ok, const char* label) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}
}

void Execute(D2RL::PlayerHandle player, const Request& r) noexcept {
	Check(player == 21 && r.id == 7, "resolved guest and clicked unit");
	++executed;
}

int Test() {
	D2RL::NetworkService mock {};
	mock.getPeerPlayer = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = peer + (reassigned ? 11 : 10);
		return stale ? net::Result::StaleHandle : net::Result::Success;
	};
	mock.sendToClient = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle, uint16_t id,
	                       const void* data, uint32_t size) noexcept {
		Check(id == Welcome && size == sizeof(welcome), "connection epoch");
		std::memcpy(&welcome, data, size);
		return net::Result::Success;
	};
	network = &mock;
	D2RL::ThreadService queue {};
	queue.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback callback, void* token) noexcept {
		Check(callback == Dispatch, "game callback");
		queued = token;
		return busy ? D2RL::Threads::Result::Busy : D2RL::Threads::Result::Success;
	};
	threads = &queue;
	active = true;
	const auto hello = [] { Receive(nullptr, channel, 11, Welcome, &Version, sizeof(Version), nullptr); };
	hello();
	Request r {welcome, 1, 7, 42, C::Inventory, 2, 3, 8};
	items::ItemInfo item {.code = 42, .runtimeId = 7, .container = C::Inventory, .x = 2, .y = 3, .quantity = 8};
	Check(Matches(r, item), "backpack source");
	++item.x;
	Check(!Matches(r, item), "moved source");
	--item.x;
	--item.quantity;
	Check(!Matches(r, item), "changed stack");
	auto send = [&] { Receive(nullptr, channel, 11, Transfer, &r, sizeof(r), nullptr); };
	Receive(nullptr, channel, 12, Transfer, &r, sizeof(r), nullptr);
	Receive(nullptr, channel, 11, Transfer, &r, sizeof(r) - 1, nullptr);
	r.from = C::SharedStash;
	send();
	r.from = C::PersonalStash;
	send();
	r.from = C::Inventory;
	r.code = Box;
	send();
	Check(!queued, "wrong peer, malformed, stored and self moves rejected");
	r.code = 42;
	send();
	Dispatch(nullptr, queued);
	hello();
	Check(welcome == r.session, "hello retry keeps epoch");
	send();
	Dispatch(nullptr, queued);
	Check(executed == 1, "replay rejected");
	r.from = C::Cube;
	++r.serial;
	send();
	const auto old = queued;
	net::ConnectionEvent event {.peer = 11, .state = net::ConnectionState::Disconnected};
	Connection(nullptr, &event, nullptr);
	hello();
	++r.serial;
	send();
	Check(queued == old && welcome != r.session, "old session rejected");
	r.session = welcome;
	send();
	Dispatch(nullptr, old);
	Check(executed == 1, "discarded callback cannot steal work");
	Dispatch(nullptr, queued);
	Check(executed == 2, "Cube return");
	stale = true;
	++r.serial;
	send();
	Dispatch(nullptr, queued);
	stale = false;
	busy = true;
	++r.serial;
	send();
	busy = false;
	send();
	Dispatch(nullptr, queued);
	Check(executed == 2, "stale peer and queue failure");
	++r.serial;
	send();
	Dispatch(nullptr, queued);
	Check(executed == 3, "queue recovers");
	reassigned = true;
	++r.serial;
	send();
	Dispatch(nullptr, queued);
	Check(executed == 3, "changed player on same connection");
	// #3728: twenty guests join and leave without a Disconnected event; guest 11 stays.
	static net::PeerHandle here;
	mock.sendToClient = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
	                       const void* data, uint32_t) noexcept {
		if (peer != 11 && peer != here) return net::Result::StaleHandle;
		if (id == Welcome) std::memcpy(&welcome, data, sizeof(welcome));
		return net::Result::Success;
	};
	const auto stays = r.session;
	bool all = true;
	for (net::PeerHandle peer = 100; peer < 120; ++peer) {
		here = peer;
		welcome = 0;
		Receive(nullptr, channel, peer, Welcome, &Version, sizeof(Version), nullptr);
		all = all && welcome;
	}
	Check(all, "each new guest gets a connection epoch");
	hello();
	Check(welcome == stays, "the guest that stays keeps its epoch");
	guest = true;
	mock.sendToHost = [](const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size) noexcept {
		Request wire {};
		if (size == sizeof(wire)) std::memcpy(&wire, data, size);
		Check(id == Transfer && wire.session == welcome && wire.id == 7 && wire.serial, "guest intent");
		return net::Result::Success;
	};
	Check(!Send(item), "no transfer before handshake");
	Accept(nullptr, channel, Welcome, &welcome, sizeof(welcome), nullptr);
	Check(Send(item), "send after handshake");
	const auto oldConnection = CurrentGuest();
	++generation;
	Check(!Send(item, oldConnection), "reused epoch cannot resume an earlier withdrawal");
	const life::GameplayEvent left {.kind = life::GameplayEventKind::GameLeft};
	Reset(nullptr, &left, nullptr);
	Check(!Send(item), "no transfer after exit");
	return failures;
}
}

int main() { return hotkeys::binds::Test(); }
