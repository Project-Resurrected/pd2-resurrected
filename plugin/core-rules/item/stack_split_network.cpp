// Private core-rules channel 2 (#363). Channel 1 belongs to socket_rules.
// Connect is also available in-process, so only the grid's Unavailable path
// ever sends an intent. The loader publishes item changes to the client.
#include "stack_split_network.h"
#include "connect_time.h"
#include "peer_left.h"
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/network.h>
#include <array>
#include <atomic>
#include <cstring>
#include <mutex>

namespace pd2::directsplit {
namespace {
namespace net = D2RL::Network;
constexpr uint16_t Hello = 1, Place = 2;
const D2RL::PluginContext* context;
const D2RL::ThreadService* queue;
const D2RL::NetworkService* network;
net::ChannelHandle channel;
Transfer transfer;
std::atomic<uint64_t> clientToken {}, serial {};
std::atomic<unsigned> attempts {};
ConnectTime connectTime;
std::atomic<bool> active {};

// One in-flight click per peer. Queued game work may be discarded by the
// loader on exit. Pass a ticket, never a pointer to abandoned heap storage.
struct Slot {
	Session session;
	uint64_t ticket;
	Intent pending;
};
std::mutex lock;
Slot slots[16] {};
uint64_t nextTicket {};

Slot* Find(uint64_t peer) noexcept {
	for (auto& slot : slots) if (slot.session.peer == peer) return &slot;
	return nullptr;
}

void ApplyPeer(const D2RL::PluginContext* ctx, void* data) noexcept {
	const auto ticket = reinterpret_cast<uintptr_t>(data);
	Slot copy {};
	{
		std::lock_guard guard(lock);
		for (auto& slot : slots) if (slot.ticket == ticket) copy = slot;
	}
	if (!copy.ticket) return;
	const auto resolve = [ctx, ticket](uint64_t peer) noexcept {
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (network->getPeerPlayer(ctx, channel, peer, &player) != net::Result::Success)
			return D2RL::InvalidPlayerHandle;
		std::lock_guard guard(lock);
		const auto* slot = Find(peer);
		return slot && slot->ticket == ticket ? player : D2RL::InvalidPlayerHandle;
	};
	copy.session.Receive(copy.session.peer, copy.pending, resolve, transfer);
	std::lock_guard guard(lock);
	if (auto* slot = Find(copy.session.peer); slot && slot->ticket == ticket) {
		slot->session = copy.session;
		slot->ticket = 0;
	}
}

// A new guest: free the slots of the guests that left.
void ForgetLeft(const D2RL::PluginContext* ctx, net::PeerHandle peer) noexcept {
	std::array<net::PeerHandle, std::size(slots)> listed {};
	{
		std::lock_guard guard(lock);
		if (Find(peer)) return;
		for (size_t i = 0; i < listed.size(); ++i) listed[i] = slots[i].session.peer;
	}
	pd2::peers::ForgetLeft(*network, ctx, channel, listed, [](net::PeerHandle left) noexcept {
		std::lock_guard guard(lock);
		if (auto* slot = Find(left)) *slot = {};
	});
}

void Host(const D2RL::PluginContext* ctx, net::ChannelHandle ch, net::PeerHandle peer, uint16_t id,
          const void* data, uint32_t size, void*) noexcept {
	if (ch != channel || !peer || !data) return;
	if (id == Hello && size == sizeof(SplitV1) && !std::memcmp(data, &SplitV1, size)) {
		uint64_t token;
		ForgetLeft(ctx, peer);
		{
			std::lock_guard guard(lock);
			auto* slot = Find(peer);
			if (!slot) {
				slot = Find(0);
				if (!slot) return;
				slot->session = {.peer = peer, .token = ++nextTicket};
			}
			token = slot->session.token;
		}
		network->sendToClient(ctx, ch, peer, Hello, &token, sizeof(token));
		return;
	}
	if (id != Place || size != sizeof(Intent)) return;
	Intent intent;
	std::memcpy(&intent, data, sizeof(intent));
	if (!intent.Valid()) return;
	uint64_t ticket;
	{
		std::lock_guard guard(lock);
		auto* slot = Find(peer);
		if (!slot || slot->ticket || slot->session.token != intent.session) return;
		slot->pending = intent;
		slot->ticket = ticket = ++nextTicket;
	}
	if (queue->runOnGameThread(ctx, ApplyPeer, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		std::lock_guard guard(lock);
		if (auto* slot = Find(peer); slot && slot->ticket == ticket) slot->ticket = 0;
	}
}

void Client(const D2RL::PluginContext*, net::ChannelHandle ch, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	if (active && ch == channel && id == Hello && data && size == sizeof(uint64_t)) {
		uint64_t token;
		std::memcpy(&token, data, size);
		clientToken = token;
	}
}

bool Connected(net::ChannelInfo& info) noexcept {
	return network->getChannelInfo(context, channel, &info) == net::Result::Success &&
	       info.state == net::ChannelState::Active && info.connectionState == net::ConnectionState::Connected &&
	       info.compatibilityToken == SplitV1;
}

void Connect(const D2RL::PluginContext* ctx, void*) noexcept {
	if (!active || clientToken || !connectTime.Left()) return;
	++attempts;
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (Connected(info)) {
		if (attempts.load() % 30 == 1) network->sendToHost(ctx, channel, Hello, &SplitV1, sizeof(SplitV1));
	} else if (info.connectionState != net::ConnectionState::Connecting) {
		if (info.connectionState == net::ConnectionState::Rejected && info.rejectionReason != net::RejectionReason::HostUnavailable) return;
		const auto status = network->connectToHost(ctx, channel);
		if (status != net::Result::Success && status != net::Result::Conflict &&
		    status != net::Result::Busy && status != net::Result::Unavailable) return;
	}
	queue->runOnUiThread(ctx, Connect, nullptr);
}

// The local player's session starts or ends: free the slots, but not those of guests who play in another game of this
// process. They asked once and keep their token. A click that waits is dropped, as its job may be.
void KeepOthers(const D2RL::PluginContext* ctx) noexcept {
	std::array<net::PeerHandle, std::size(slots)> listed {};
	{
		std::lock_guard guard(lock);
		for (size_t i = 0; i < listed.size(); ++i) listed[i] = slots[i].session.peer;
	}
	for (const auto peer : listed) {
		if (!peer) continue;
		const bool here = pd2::peers::Here(*network, ctx, channel, peer);
		std::lock_guard guard(lock);
		if (auto* slot = Find(peer); slot && here) slot->ticket = 0;
		else if (slot) *slot = {};
	}
}

void Connection(const D2RL::PluginContext* ctx, const net::ConnectionEvent* event, void*) noexcept {
	if (!event || event->channel != channel ||
	    (event->state != net::ConnectionState::Disconnected && event->state != net::ConnectionState::Rejected)) return;
	clientToken = 0;
	if (!event->peer) return KeepOthers(ctx);
	std::lock_guard guard(lock);
	for (auto& slot : slots) if (slot.session.peer == event->peer) slot = {};
}

void Ready(const D2RL::PluginContext* ctx, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	KeepOthers(ctx);
	clientToken = 0;
	attempts = 0;
	connectTime.Start();
	active = true;
	Connect(ctx, nullptr);
}
}  // namespace

bool SendSplit(Intent intent) noexcept {
	intent.session = clientToken.load();
	if (!intent.session) return false;
	intent.serial = ++serial;
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	return SendIfSupported(Connected(info), intent, [](const Intent& request) {
		network->sendToHost(context, channel, Place, &request, sizeof(request));
	});
}

void InstallChannel(const D2RL::PluginContext* ctx, const D2RL::ThreadService* threads, Transfer handler) noexcept {
	context = ctx;
	queue = threads;
	transfer = handler;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const net::ChannelRegistration reg {.structSize = net::ChannelRegistrationSize, .localChannelId = 2,
	                                    .compatibilityToken = SplitV1, .hostMessage = Host, .clientMessage = Client,
	                                    .connectionState = Connection};
	if (ctx->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    ctx->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceRequiredSize) ||
	    network->registerChannel(ctx, &reg, &channel) != net::Result::Success) return;
	const D2RL::Lifecycle::GameplayEventListener ready {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
		.kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, .callback = Ready};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (lifecycle->registerGameplayEventListener(ctx, &ready, &handle) != D2RL::Lifecycle::Result::Success)
		network->unregisterChannel(ctx, channel);
}
}  // namespace pd2::directsplit
