#include "event_players.h"
#include "connect_time.h"
#include "entrance_look.h"
#include "peer_left.h"
#include "player_game.h"
#include "ubers/altar_session.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <mutex>

namespace event_players {
namespace {
namespace net = D2RL::Network;
namespace life = D2RL::Lifecycle;
const D2RL::PluginContext* g_context;
const D2RL::InventoryService* g_inventory;
const D2RL::ThreadService* g_threads;
const D2RL::NetworkService* g_network;
net::ChannelHandle g_channel {};
std::mutex g_lock;
Session g_session;
pd2::ConnectTime g_connectTime;
constexpr uint16_t Hello = 1;

void OnHello(const D2RL::PluginContext* context, net::ChannelHandle channel, net::PeerHandle peer, uint16_t message,
             const void* data, uint32_t size, void*) noexcept {
	if (message != Hello) return altar::Host(peer, message, data, size);
	if (!data || size != 1 || *static_cast<const uint8_t*>(data) != 1) return;
	if (const auto listed = Current().peers; std::find(listed.begin(), listed.end(), peer) == listed.end()) {
		pd2::peers::ForgetLeft(*g_network, context, channel, listed, [](net::PeerHandle left) noexcept {
			const std::lock_guard lock(g_lock);
			g_session.Leave(left);
		});
	}
	{
		const std::lock_guard lock(g_lock);
		if (!g_session.generation) {
			g_session.generation = HostedGeneration;
			g_session.localId = life::InvalidUnitId;
		}
		g_session.Join(peer);
	}
	entrance_look::Joined(peer);
}

void OnClientMessage(const D2RL::PluginContext*, net::ChannelHandle, uint16_t message, const void* data, uint32_t size, void*) noexcept {
	if (message == entrance_look::Message) return entrance_look::Received(data, size);
	altar::Client(message, data, size);
}

void OnConnection(const D2RL::PluginContext*, const net::ConnectionEvent* event, void*) noexcept {
	if (event->state != net::ConnectionState::Disconnected && event->state != net::ConnectionState::Rejected) return;
	const std::lock_guard lock(g_lock);
	g_session.Leave(event->peer);
}

// A TCP client can become ready before the loader's transport. Retry on UI
// frames only for this game, including a handshake timeout or a busy send.
void Connect(const D2RL::PluginContext* context, void* token) noexcept {
	if (Current().generation != reinterpret_cast<uintptr_t>(token) || !g_connectTime.Left()) return;
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (g_network->getChannelInfo(context, g_channel, &info) == net::Result::Success) {
		if (info.connectionState == net::ConnectionState::Connected) {
			const uint8_t hello = 1;
			if (g_network->sendToHost(context, g_channel, Hello, &hello, sizeof(hello)) == net::Result::Success) return;
		} else if (info.connectionState == net::ConnectionState::Disconnected ||
		           (info.connectionState == net::ConnectionState::Rejected && info.rejectionReason == net::RejectionReason::HostUnavailable)) {
			g_network->connectToHost(context, g_channel);
		}
	}
	g_threads->runOnUiThread(context, Connect, token);
}

void OnSession(const D2RL::PluginContext* context, const life::GameplayEvent* event, void*) noexcept {
	if (entrance_look::ClearsOn(event->kind == life::GameplayEventKind::LocalPlayerReady)) entrance_look::Reset();
	Session next {};
	if (event->kind == life::GameplayEventKind::LocalPlayerReady) {
		next.generation = event->sessionGeneration;
		next.localId = event->playerId;
		if (g_inventory->getLocalPlayer(context, &next.local) != D2RL::Inventory::Result::Success) next.local = {};
	}
	{
		const std::lock_guard lock(g_lock);
		g_session = next;
	}
	g_connectTime.Start();
	if (next.generation && g_network) Connect(context, reinterpret_cast<void*>(next.generation));
}
}  // namespace

auto Send(net::PeerHandle peer, uint16_t message, const void* data, uint32_t size) noexcept -> bool {
	if (!g_network) return false;
	return (peer ? g_network->sendToClient(g_context, g_channel, peer, message, data, size)
	             : g_network->sendToHost(g_context, g_channel, message, data, size)) == net::Result::Success;
}

auto Current() noexcept -> Session {
	const std::lock_guard lock(g_lock);
	return g_session;
}

auto Resolve(net::PeerHandle peer) noexcept -> D2RL::PlayerHandle {
	D2RL::PlayerHandle player {};
	return g_network && g_network->getPeerPlayer(g_context, g_channel, peer, &player) == net::Result::Success
	           ? player : D2RL::InvalidPlayerHandle;
}

auto GameOf(net::PeerHandle peer) noexcept -> d2r::Game* {
	const auto player = Resolve(peer);
	return d2r::PlayerGame(g_context, g_inventory, player,
	                       [known = player != D2RL::InvalidPlayerHandle](d2r::Unit*) noexcept { return known; });
}

auto LocalGame() noexcept -> d2r::Game* {
	const auto now = Current();
	const auto fits = [&now](d2r::Unit* unit) noexcept {
		return now.local != D2RL::InvalidPlayerHandle && d2r::At<uint32_t>(unit, d2r::rva::UnitIdField) == now.localId;
	};
	// the id is enough unless another game has a player with the same one
	auto* game = d2r::PlayerGame(g_context, g_inventory, D2RL::InvalidPlayerHandle, fits);
	return game != nullptr ? game : d2r::PlayerGame(g_context, g_inventory, now.local, fits);
}

auto Left(net::PeerHandle peer) noexcept -> bool { return !g_network || pd2::peers::Left(*g_network, g_context, g_channel, peer); }

auto OnGameThread(D2RL::Threads::Callback callback, void* user) noexcept -> void {
	g_threads->runOnGameThread(g_context, callback, user);
}

auto Install(const D2RL::PluginContext* context, const D2RL::InventoryService* inventory,
             const D2RL::ThreadService* threads) noexcept -> bool {
	g_context = context;
	g_inventory = inventory;
	g_threads = threads;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) return false;
	for (auto kind : {life::GameplayEventKind::GameLeft, life::GameplayEventKind::LocalPlayerReady}) {
		const life::GameplayEventListener listener {.structSize = life::GameplayEventListenerSize, .kind = kind, .callback = OnSession};
		life::ListenerHandle handle {};
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != life::Result::Success) return false;
	}
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize, .localChannelId = 1,
	                                        .compatibilityToken = 0x5044325232313336ULL,  // PD2R2136
	                                        .hostMessage = OnHello, .clientMessage = OnClientMessage, .connectionState = OnConnection};
	if (context->QueryService(&g_network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceRequiredSize) ||
	    g_network->registerChannel(context, &channel, &g_channel) != net::Result::Success) {
		g_network = nullptr;  // local use still works
	}
	return true;
}
}  // namespace event_players
