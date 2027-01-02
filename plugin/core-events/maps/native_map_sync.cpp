// #3307: a guest asks for the current map after entry, even if it joined after Open.
// The host answers from its copy of that game's map, independently of its HUD (#4172): the game thread finds the guest's
// game, and a game without a map or one that cannot be told is no answer. The local player's panel has a copy of its own.
#include "native_map_sync.h"

#include "ai_common.h"
#include "event_players.h"
#include "game_records.h"
#include "player_game.h"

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
const D2RL::InventoryService* g_inventory;
net::ChannelHandle g_channel {};
std::mutex g_lock;
sync::Map g_local;  // the local player's panel: its own game's map, until the local game changes
game_records::Records<sync::Map> g_hosts;  // for the guests
sync::Guest g_guest;
uint64_t g_revision = 1, g_nextPoll {};
struct Limit {
	net::PeerHandle peer;
	uint64_t until;
	sync::Request request;
};
std::array<Limit, 64> g_limits {};  // eight full games

// Game thread: the guest's own game, then its map. With one live game that is the one, as before.
void Answer(const D2RL::PluginContext* context, void* slot) noexcept {
	Limit asked;
	{
		const std::lock_guard lock(g_lock);
		asked = g_limits[reinterpret_cast<uintptr_t>(slot)];
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_network->getPeerPlayer(context, g_channel, asked.peer, &player) != net::Result::Success) player = D2RL::InvalidPlayerHandle;
	auto* game = d2r::PlayerGame(context, g_inventory, player, [player, level = asked.request.level](d2r::Unit* unit) noexcept {
		return player != D2RL::InvalidPlayerHandle && ai_common::LevelOf(unit) == level;
	});
	if (!game) return;
	sync::Reply reply;
	{
		const std::lock_guard lock(g_lock);
		const auto* map = g_hosts.Find(game);
		if (!map) return;
		reply = sync::Snapshot(*map, asked.request);
	}
	g_network->sendToClient(context, g_channel, asked.peer, Response, &reply, sizeof reply);
}

void Host(const D2RL::PluginContext* context, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
          const void* data, uint32_t size, void*) noexcept {
	sync::Request request;
	if (!peer || id != Poll || !data || size != sizeof request) return;
	std::memcpy(&request, data, size);
	if (!request.serial || !native_map::IsNativeMapLevel(request.level)) return;
	uintptr_t slot;
	{
		const std::lock_guard lock(g_lock);
		if (g_hosts.Empty()) return;
		const auto now = GetTickCount64();
		Limit* available = nullptr;
		for (auto& limit : g_limits) {
			if (limit.until <= now) available = &limit;
			else if (limit.peer == peer) return;
		}
		if (!available) return;
		*available = {peer, now + 500, request};
		slot = static_cast<uintptr_t>(available - g_limits.data());
	}
	g_threads->runOnGameThread(context, Answer, reinterpret_cast<void*>(slot));
}

void Client(const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	sync::Reply reply;
	if (id != Response || !data || size != sizeof reply) return;
	std::memcpy(&reply, data, size);
	const std::lock_guard lock(g_lock);
	if (!g_local.game && g_guest.Accept(reply, GetTickCount64())) ++g_revision;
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
	if (context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) g_inventory = nullptr;
}

void sync::Travel(bool newGame) noexcept {
	const std::lock_guard lock(g_lock);
	if (newGame) g_local = {};
	g_guest.Clear();
	g_nextPoll = 0;
	++g_revision;
}

bool sync::Read(int32_t level, uint64_t& revision, Properties& properties) noexcept {
	const auto now = GetTickCount64();
	std::unique_lock lock(g_lock);
	if (!g_local.game && g_channel && now >= g_nextPoll) {
		g_nextPoll = now + 500;
		lock.unlock();
		Refresh(level, now);
		lock.lock();
	}
	if (g_guest.Expire(now)) ++g_revision;
	if (revision == g_revision) return false;
	revision = g_revision;
	properties = g_local.Contains(level) ? g_local.On(level) : g_guest.properties;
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
	const bool local = event_players::LocalGame() == game;
	const std::lock_guard lock(g_lock);
	g_hosts.Of(game) = map;
	if (!local) return;
	g_guest.Clear();
	g_local = map;
	++g_revision;
}

void AddLevel(d2r::Game* game, int32_t level) noexcept {
	if (!game) return;
	const std::lock_guard lock(g_lock);
	if (auto* map = g_hosts.Find(game)) map->Add(level);
	if (g_local.game == game) {
		g_local.Add(level);
		++g_revision;
	}
}
}  // namespace native_map_panel
