#include "transfer.h"
#include "connect_time.h"
#include "peer_left.h"
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>

#include <array>
#include <atomic>
#include <cstring>
#include <mutex>

namespace hotkeys::binds {
namespace {
namespace net = D2RL::Network;
namespace life = D2RL::Lifecycle;
constexpr uint16_t Welcome = 1, Transfer = 2;
constexpr uint64_t Version = 0x5044325242494e01ULL;
const D2RL::NetworkService* network;
const D2RL::ThreadService* threads;
const D2RL::PluginContext* context;
net::ChannelHandle channel {};
std::atomic<uint64_t> session {}, serial {};
std::atomic<uintptr_t> generation {};
std::atomic<unsigned> retries {};
pd2::ConnectTime connectTime;
std::atomic<bool> guest {};
std::atomic<bool> active {};
std::atomic<bool> localSeen {};  // a local player has been in a game of this process

// One outstanding job per peer. Neither a recycled peer handle nor a discarded
// game-thread callback can claim the next connection's request.
struct Peer {
	net::PeerHandle handle;
	D2RL::PlayerHandle player;
	uint64_t epoch, last;
	uintptr_t ticket;
	Request pending;
	uint64_t queued;
};
std::array<Peer, 64> peers {};  // eight full games
std::mutex guard;
uintptr_t nextTicket = 0;
uint64_t nextEpoch = 0;

void Dispatch(const D2RL::PluginContext* ctx, void* token) noexcept {
	const auto ticket = reinterpret_cast<uintptr_t>(token);
	Peer job {};
	{
		std::lock_guard lock(guard);
		for (auto& p : peers) {
			if (ticket && p.ticket == ticket) {
				job = p;
				p.ticket = 0;
				break;
			}
		}
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (!job.handle || network->getPeerPlayer(ctx, channel, job.handle, &player) != net::Result::Success ||
	    player == D2RL::InvalidPlayerHandle) return;
	if (!active) {
		// Without a local player there can be several games (#4174). A player handle that names two guests names neither.
		std::array<net::PeerHandle, peers.size()> others {};
		{
			std::lock_guard lock(guard);
			for (size_t i = 0; i < peers.size(); ++i) if (peers[i].handle != job.handle) others[i] = peers[i].handle;
		}
		for (const auto other : others) {
			D2RL::PlayerHandle same = D2RL::InvalidPlayerHandle;
			if (other && network->getPeerPlayer(ctx, channel, other, &same) == net::Result::Success && same == player) return;
		}
	}
	{
		std::lock_guard lock(guard);
		bool live = false;
		for (auto& p : peers) {
			if (p.handle != job.handle || p.epoch != job.epoch) continue;
			if (p.player && p.player != player) return;
			p.player = player;
			live = true;
		}
		if (!live) return;
	}
	Execute(player, job.pending);
}

// A new guest: free the slots of the guests that left.
void ForgetLeft(const D2RL::PluginContext* ctx, net::PeerHandle peer) noexcept {
	std::array<net::PeerHandle, peers.size()> listed {};
	{
		std::lock_guard lock(guard);
		for (size_t i = 0; i < peers.size(); ++i) {
			if (peers[i].handle == peer) return;
			listed[i] = peers[i].handle;
		}
	}
	pd2::peers::ForgetLeft(*network, ctx, channel, listed, [](net::PeerHandle left) noexcept {
		std::lock_guard lock(guard);
		for (auto& p : peers) if (p.handle == left) p = {};
	});
}

void Receive(const D2RL::PluginContext* ctx, net::ChannelHandle ch, net::PeerHandle peer, uint16_t id,
             const void* data, uint32_t size, void*) noexcept {
	// A server without a local player never becomes active. Elsewhere a guest asks again until the host's player is ready.
	if ((!active && localSeen) || !peer || ch != channel || !data || guest) return;
	// As in #363, acknowledge a guest hello after the transport is ready. A retry
	// gets the same epoch and cannot reset the replay counter.
	if (id == Welcome && size == sizeof(Version) && !std::memcmp(data, &Version, size)) {
		uint64_t epoch = 0;
		ForgetLeft(ctx, peer);
		{
			std::lock_guard lock(guard);
			Peer* freeSlot = nullptr;
			for (auto& p : peers) {
				if (!p.handle) freeSlot = &p;
				if (p.handle == peer) epoch = p.epoch;
			}
			if (!epoch && freeSlot) {
				freeSlot->handle = peer;
				freeSlot->epoch = epoch = ++nextEpoch;
			}
		}
		if (epoch) network->sendToClient(ctx, channel, peer, Welcome, &epoch, sizeof(epoch));
		return;
	}
	if (id != Transfer || size != sizeof(Request)) return;
	Request r;
	std::memcpy(&r, data, size);
	if (!Valid(r)) return;
	uintptr_t ticket = 0;
	{
		std::lock_guard lock(guard);
		const uint64_t now = pd2::ConnectTime::Now();
		for (auto& p : peers) {
			if (p.handle != peer || p.epoch != r.session || p.last >= r.serial) continue;
			p.last = r.serial;
			if (p.ticket && now - p.queued <= 10'000) return;  // older work was discarded by the loader
			p.queued = now;
			p.pending = r;
			p.ticket = ticket = ++nextTicket;
			break;
		}
	}
	if (ticket && threads->runOnGameThread(ctx, Dispatch, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		std::lock_guard lock(guard);
		for (auto& p : peers) if (p.ticket == ticket) p.ticket = 0;
	}
}

void Accept(const D2RL::PluginContext*, net::ChannelHandle ch, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	if (!guest || ch != channel || id != Welcome || !data || size != sizeof(uint64_t)) return;
	uint64_t epoch;
	std::memcpy(&epoch, data, size);
	session = epoch;
}

void Connect(const D2RL::PluginContext* ctx, void* token) noexcept {
	if (!guest || session || generation != reinterpret_cast<uintptr_t>(token) || !connectTime.Left()) return;
	++retries;
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (network->getChannelInfo(ctx, channel, &info) != net::Result::Success) return;
	if (info.connectionState == net::ConnectionState::Connected) {
		if (retries % 30 == 1) network->sendToHost(ctx, channel, Welcome, &Version, sizeof(Version));
	} else if (info.connectionState == net::ConnectionState::Disconnected ||
	           (info.connectionState == net::ConnectionState::Rejected && info.rejectionReason == net::RejectionReason::HostUnavailable)) {
		network->connectToHost(ctx, channel);
	}
	threads->runOnUiThread(ctx, Connect, token);
}

void Connection(const D2RL::PluginContext* ctx, const net::ConnectionEvent* event, void*) noexcept {
	if (!event || event->channel != channel || event->state != net::ConnectionState::Disconnected) return;
	if (guest && session.exchange(0)) {
		retries = 0;
		connectTime.Start();
		threads->runOnUiThread(ctx, Connect, reinterpret_cast<void*>(++generation));
	}
	std::lock_guard lock(guard);
	for (auto& p : peers) if (!event->peer || p.handle == event->peer) p = {};
}

void Reset(const D2RL::PluginContext* ctx, const life::GameplayEvent* event, void*) noexcept {
	active = false;
	const bool first = !localSeen.exchange(true) && event->kind == life::GameplayEventKind::LocalPlayerReady;
	const auto tag = ++generation;
	guest = false;
	session = 0;
	{
		// A guest of this process's first game can say hello before the host's own player is ready, and has its answer
		std::lock_guard lock(guard);
		for (auto& p : peers) p = first ? Peer {.handle = p.handle, .epoch = p.epoch, .last = p.last} : Peer {};
	}
	if (event->kind != life::GameplayEventKind::LocalPlayerReady) return;
	guest = threads->runOnGameThread(ctx, [](const D2RL::PluginContext*, void*) noexcept {}, nullptr) == D2RL::Threads::Result::Unavailable;
	active = true;
	if (guest) {
		retries = 0;
		connectTime.Start();
		Connect(ctx, reinterpret_cast<void*>(tag));
	}
}
}  // namespace

ConnectionId CurrentGuest() noexcept {
	return {generation.load(), active && guest ? session.load() : 0};
}

bool Send(const items::ItemInfo& item) noexcept {
	return Send(item, CurrentGuest());
}

bool Send(const items::ItemInfo& item, ConnectionId expected) noexcept {
	if (!expected.epoch || expected != CurrentGuest()) return false;
	const Request r {expected.epoch, ++serial, item.runtimeId, item.code, item.container, item.x, item.y, item.quantity};
	return Valid(r) && network->sendToHost(context, channel, Transfer, &r, sizeof(r)) == net::Result::Success;
}

bool Install(const D2RL::PluginContext* ctx, const D2RL::ThreadService* service) noexcept {
	context = ctx;
	threads = service;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const net::ChannelRegistration registration {.structSize = net::ChannelRegistrationSize, .localChannelId = 4,
	    .compatibilityToken = Version, .hostMessage = Receive, .clientMessage = Accept, .connectionState = Connection};
	if (ctx->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceRequiredSize) ||
	    ctx->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    network->registerChannel(ctx, &registration, &channel) != net::Result::Success) return false;
	for (auto kind : {life::GameplayEventKind::GameLeft, life::GameplayEventKind::LocalPlayerReady}) {
		const life::GameplayEventListener listener {.structSize = life::GameplayEventListenerSize, .kind = kind, .callback = Reset};
		life::ListenerHandle handle {};
		if (lifecycle->registerGameplayEventListener(ctx, &listener, &handle) != life::Result::Success) return false;
	}
	return true;
}
}  // namespace hotkeys::binds
