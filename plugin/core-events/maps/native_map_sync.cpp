// #3307: a guest asks for the current map after entry, even if it joined after Open.
// The host answers from the game thread's immutable copy, independently of its HUD.
#include "native_map_sync.h"

#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>

#include <mutex>

#define NOMINMAX
#include <windows.h>

namespace native_map_panel {
namespace {
namespace net = D2RL::Network;
constexpr uint16_t Poll = 1, Response = 2;
static_assert(sizeof(sync::Reply) <= net::MaxPayloadSize);
const D2RL::PluginContext* g_context;
const D2RL::NetworkService* g_network;
const D2RL::ThreadService* g_threads;
net::ChannelHandle g_channel {};
std::mutex g_lock;
sync::Map g_host;
sync::Guest g_guest;
uint64_t g_revision = 1, g_nextPoll {};
struct Limit {
	net::PeerHandle peer;
	uint64_t until;
};
std::array<Limit, 8> g_limits {};

void Host(const D2RL::PluginContext* context, net::ChannelHandle channel, net::PeerHandle peer, uint16_t id,
          const void* data, uint32_t size, void*) noexcept {
	sync::Request request;
	if (!peer || id != Poll || !data || size != sizeof request) return;
	std::memcpy(&request, data, size);
	if (!request.serial || !native_map::IsNativeMapLevel(request.level)) return;
	sync::Reply reply;
	{
		const std::lock_guard lock(g_lock);
		if (!g_host.game) return;
		const auto now = GetTickCount64();
		Limit* available = nullptr;
		for (auto& limit : g_limits) {
			if (limit.until <= now) available = &limit;
			else if (limit.peer == peer) return;
		}
		if (!available) return;
		*available = {peer, now + 500};
		reply = sync::Snapshot(g_host, request);
	}
	g_network->sendToClient(context, channel, peer, Response, &reply, sizeof reply);
}

void Client(const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	sync::Reply reply;
	if (id != Response || !data || size != sizeof reply) return;
	std::memcpy(&reply, data, size);
	const std::lock_guard lock(g_lock);
	if (!g_host.game && g_guest.Accept(reply, GetTickCount64())) ++g_revision;
}

void Connection(const D2RL::PluginContext*, const net::ConnectionEvent* event, void*) noexcept {
	if (event->state != net::ConnectionState::Disconnected && event->state != net::ConnectionState::Rejected) return;
	const std::lock_guard lock(g_lock);
	g_guest.Clear();
	++g_revision;
}

void Probe(const D2RL::PluginContext*, void*) noexcept {}

void Refresh(int32_t level, uint64_t now) noexcept {
	// Only remote TCP clients lack an authoritative game thread.
	if (g_threads->runOnGameThread(g_context, Probe, nullptr) != D2RL::Threads::Result::Unavailable) return;
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (g_network->getChannelInfo(g_context, g_channel, &info) != net::Result::Success) return;
	if (info.connectionState == net::ConnectionState::Connected) {
		sync::Request request;
		{
			const std::lock_guard lock(g_lock);
			request = g_guest.Issue(level, now);
			g_nextPoll = now + 2000;
		}
		g_network->sendToHost(g_context, g_channel, Poll, &request, sizeof request);
	} else if (info.connectionState == net::ConnectionState::Disconnected ||
	           (info.connectionState == net::ConnectionState::Rejected && info.rejectionReason == net::RejectionReason::HostUnavailable)) {
		g_network->connectToHost(g_context, g_channel);
	}
}
}  // namespace

void sync::Install(const D2RL::PluginContext* context) noexcept {
	g_context = context;
	// core-events channel 1 belongs to event_players (including the altar).
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize, .localChannelId = 2,
	                                        .compatibilityToken = 0x5044325233333037ULL,  // PD2R3307
	                                        .hostMessage = Host, .clientMessage = Client, .connectionState = Connection};
	if (context->QueryService(&g_network) == D2RL::ServiceQueryResult::Success &&
	    D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceRequiredSize) &&
	    context->QueryService(&g_threads) == D2RL::ServiceQueryResult::Success &&
	    D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) &&
	    g_network->registerChannel(context, &channel, &g_channel) != net::Result::Success) g_channel = {};
}

void sync::Travel(bool newGame) noexcept {
	const std::lock_guard lock(g_lock);
	if (newGame) {
		g_host = {};
		g_limits = {};
	}
	g_guest.Clear();
	g_nextPoll = 0;
	++g_revision;
}

bool sync::Read(int32_t level, uint64_t& revision, Properties& properties) noexcept {
	const auto now = GetTickCount64();
	std::unique_lock lock(g_lock);
	if (!g_host.game && g_channel && now >= g_nextPoll) {
		g_nextPoll = now + 500;
		lock.unlock();
		Refresh(level, now);
		lock.lock();
	}
	if (g_guest.Expire(now)) ++g_revision;
	if (revision == g_revision) return false;
	revision = g_revision;
	properties = g_host.Contains(level) ? g_host.properties : g_guest.properties;
	return true;
}

void Open(d2r::Game* game, int32_t level, d2r::Unit* item, const Stat* stats, size_t count) noexcept {
	if (!g_context || !game || !native_map::IsNativeMapLevel(level)) return;
	sync::Map map {};
	map.game = game;
	map.properties.identified = d2r::Engine<int32_t (*)(d2r::Unit*, uint32_t, int32_t, const char*) noexcept>(d2r::sig::ItemTestFlag)(
		item, d2r::rva::ItemFlagIdentified, __LINE__, __FILE__) != 0;
	map.properties.count = static_cast<uint32_t>(std::min(count, MaxStats));
	std::copy_n(stats, map.properties.count, map.properties.stats.begin());
	map.Add(level);
	const std::lock_guard lock(g_lock);
	g_guest.Clear();
	g_host = map;
	++g_revision;
}

void AddLevel(d2r::Game* game, int32_t level) noexcept {
	const std::lock_guard lock(g_lock);
	if (game && g_host.game == game) {
		g_host.Add(level);
		++g_revision;
	}
}
}  // namespace native_map_panel
