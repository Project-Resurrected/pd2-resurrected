// Socketed gems and runes apply their gems.txt mods once (#450).
//
// Our merged misc.txt gives every gem and rune compactsave=0 (PD2's stacks need it). D2R then keeps the filler's own
// stat list as well as applying gems.txt, so the mods count twice on insertion and a third time after a reload.
// A socketed filler is always one item and never comes out, so after its mods are applied it gets the item flag
// compact (0x200000): the save and the item packet then write it without stats, as vanilla's compactsave=1 does.
// The SDK has no service for item flags or this function, hence the native hook (pd2_engine.h).
//
// Throwing weapons and quivers roll sockets (#1828). D2R's socket roll (93847: 0x441fc0) returns when the stackable
// test 0x374660 says yes (call at 0x441ffc). PD2 (ProjectDiablo.dll 0x10374be0, over 1.13c D2Game 0xec90) runs the roll
// when the item is not stackable or its own items.txt type (D2Common #11088, an exact compare) is one of six: 1.13c
// 42, 43, 44, 87, 5, 6. That one call is redirected (RedirectCall) to StackableNoSockets: no SDK service reaches the
// socket roll.
//
// A stacked gem or rune goes into a socket one at a time (#2119). D2R's insert (93847: 0x46eb00, ItemMode.cpp; (game,
// player, filler id, parent id, flag)) puts the whole filler unit in the socket: D2R's gems and runes never stack, PD2's
// do. The insert cannot refuse: D2R's socket click handler (0x4f9f40) asserts BC_ASSERT(added) (PlrMsg.cpp:5589) on a 0
// from it, and D2RLoader 1.4.x ends the game on that assert (#3239). So the handler's own request classifier (0x4f2a80,
// called at 0x4f9f80, before the cursor source is detached) is redirected: a held stack is classified as refused, and a
// later game update splits it to one on the cursor, the rest in the inventory (socket_stack.h SplitOff). The
// next click inserts that one through D2R's unchanged path. No SDK service sees socketing.
#include "socket_rules.h"
#include "skill/lucion_fx.h"
#include "part_registry.h"
#include "combat_stats.h"

#include "lan_identity.h"
#include "character_time.h"
#include "player_persistence.h"
#include "alpha/challenge_credit.h"
#include "cosmetics/presentation_glue.h"

#include "item_rules.h"
#include "pd2_engine.h"
#include "connect_time.h"
#include "game_number.h"
#include "host_game.h"
#include "log.h"
#include "peer_left.h"
#include "player_proof.h"
#include "socket_stack.h"

#include <ctime>

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/threads.h>

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <new>
#include <utility>
#include <vector>

namespace {

using d2r::At;
using d2r::Unit;

std::atomic<uint32_t> g_marked {0};

using SocketModsFn = void (*)(uint8_t dataFlag, Unit* filler, Unit* parent, int32_t arg) noexcept;
SocketModsFn g_original = nullptr;

auto IsItem(Unit* unit) noexcept -> bool {
	return unit != nullptr && At<int32_t>(unit, d2r::rva::UnitType) == 4;
}

void SocketMods(uint8_t dataFlag, Unit* filler, Unit* parent, int32_t arg) noexcept {
	g_original(dataFlag, filler, parent, arg);
	// Only an item parent: a jewel (its own rolled stats) never matches the type test.
	if (IsItem(parent)) {
		MarkSocketedCompact(filler);
	}
}

// mov rcx,rdi / call socketable 0x373610 / test / jz / mov rcx,rdi / call stackable 0x374660 (+28) / test / jnz /
// mov rcx,rdi / call max sockets 0x36ead0 / test al,al / jz, after the item quality >= 2 test
constexpr const char* StackableCallPattern =
    "83 f8 02 0f 8c ?? ?? ?? ?? 48 8b cf e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 48 8b cf e8 ?? ?? ?? ?? 85 c0 0f 85 ?? ?? ?? ?? "
    "48 8b cf e8 ?? ?? ?? ?? 84 c0 0f 84";
constexpr uint32_t StackableCallAt = 28;
// itemtypes codes of PD2's six 1.13c types: tkni 42, taxe 43, jave 44, ajav 87, bowq 5, xboq 6
constexpr uint32_t SocketTypes[] = {D2RL::DataTables::MakeFourCC('t', 'k', 'n', 'i'), D2RL::DataTables::MakeFourCC('t', 'a', 'x', 'e'),
                                    D2RL::DataTables::MakeFourCC('j', 'a', 'v', 'e'), D2RL::DataTables::MakeFourCC('a', 'j', 'a', 'v'),
                                    D2RL::DataTables::MakeFourCC('b', 'o', 'w', 'q'), D2RL::DataTables::MakeFourCC('x', 'b', 'o', 'q')};
constexpr int Banks = 4;  // DataTables::Bank 1-3, indexed by the item's data flag

using StackableFn = int32_t (*)(Unit* item) noexcept;
using ItemRecordFn = const uint8_t* (*)(uint32_t dataFlag, int32_t classId) noexcept;
StackableFn g_stackable = nullptr;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
int32_t g_typeRows[Banks][std::size(SocketTypes)] = {};  // row + 1, 0 = not looked up yet, -1 = not in the bank (game thread only)
std::atomic<uint32_t> g_stackRolls {0};

// The itemtypes row of SocketTypes[i] in the bank (-1: not there), looked up on first use; only Busy (off the game
// thread) is asked again
auto TypeRow(uint8_t bank, size_t i) noexcept -> int32_t {
	int32_t& row = g_typeRows[bank][i];
	if (row == 0) {
		D2RL::DataTables::RowView view {.structSize = D2RL::DataTables::RowViewSize};
		const auto result = g_tables->findRowByCode(g_context, static_cast<D2RL::DataTables::Bank>(bank),
		                                            D2RL::DataTables::TableId::ItemTypes, SocketTypes[i], &view);
		if (result == D2RL::DataTables::Result::Busy) {
			return -1;
		}
		row = result == D2RL::DataTables::Result::Success ? static_cast<int32_t>(view.rowIndex) + 1 : -1;
	}
	return row < 0 ? -1 : row - 1;
}

// D2R's stackable answer, but 0 (not stackable: the socket roll goes on) for an item whose own type is one of the six
auto StackableNoSockets(Unit* item) noexcept -> int32_t {
	const int32_t stackable = g_stackable(item);
	if (stackable == 0) {
		return 0;
	}
	const uint8_t bank = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const uint8_t* record = bank < Banks ? d2r::Engine<ItemRecordFn>(d2r::sig::ItemRecord)(bank, At<int32_t>(item, d2r::rva::UnitClassId))
	                                     : nullptr;
	if (record == nullptr) {
		return stackable;
	}
	const int16_t type = At<int16_t>(record, d2r::rva::ItType);
	for (size_t i = 0; i < std::size(SocketTypes); ++i) {
		if (TypeRow(bank, i) == type) {
			++g_stackRolls;
			return 0;
		}
	}
	return stackable;
}

auto InstallStackableSockets(const D2RL::PluginContext* context) noexcept -> bool {
	if (d2r::sig::UnitDataFlag.state != sigscan::State::Ok || d2r::sig::ItemRecord.state != sigscan::State::Ok ||
	    context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize)) {
		return false;
	}
	g_context = context;
	return RedirectCall(context, StackableCallPattern, StackableCallAt, reinterpret_cast<uint64_t>(&StackableNoSockets),
	                    reinterpret_cast<uint64_t*>(&g_stackable));
}

// D2R's socket click handler (0x4f9f40; void (game, player, request, ...)) first classifies the request (0x4f2a80;
// (game, player, source id, target id) -> 0..4) and goes on only for 3. Any other result logs (0x4dacb0) and returns
// before the keep/remove transaction detaches the cursor source, so nothing moves and nothing asserts.
// mov r9d,[r8+5] (target id) / mov r8d,[r8+1] (source id) / call classify (+8) / mov [rbp-0x69],eax / cmp eax,3 / jz
constexpr const char* ClassifyCallPattern = "45 8b 48 05 45 8b 40 01 e8 ?? ?? ?? ?? 89 45 97 83 f8 03 74";
constexpr uint32_t ClassifyCallAt = 8;
using ClassifyFn = int32_t (*)(void* game, Unit* player, uint32_t sourceId, uint32_t targetId) noexcept;
ClassifyFn g_classify = nullptr;
constexpr int32_t ItemModeCursor = 4;
std::atomic<uint32_t> g_split {0}, g_held {0}, g_unqueued {0};

// A stash deposit and a socket click of a held stack both refuse and queue a split (QueueStackSplit, socket_stack.h
// SplitOff). The local player's handle comes from LocalPlayerReady; a remote player's from its peer (getPeerPlayer): each
// client's core-rules tells the host its player unit id over a private channel once its player is ready. Nothing is
// consumed before a split, so discarded split work leaves the stack whole.
struct Pending {
	uint16_t gameId;
	int32_t game;  // its number, 0 without the game's counters
	uint32_t owner, item;
	int32_t keep;  // what stays on the source: one for a socket, what fits for a stash tab
	bool local;
};
constexpr int MaxPending = 16;
Pending g_pending[MaxPending];
int g_pendingCount = 0;
std::mutex g_pendingLock;
const D2RL::ItemService* g_items = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
void Reconnect(const D2RL::PluginContext* context) noexcept;
std::atomic<D2RL::PlayerHandle> g_localPlayer {D2RL::InvalidPlayerHandle};

// One queued UI task per cast. Keep only values across threads and clear them on a new game.
std::atomic<uint32_t> g_localId {0xffffffffu};
std::mutex g_castLock;
struct PendingCast {
	uintptr_t ticket;
	pd2::lucion::Cast cast;
};
PendingCast g_casts[8] {};
uintptr_t g_nextTicket = 0;
std::atomic<uint32_t> g_castDrops {0};

// The SDK may retain UI callbacks over a session change. A stale task (or a
// failed submission) must never take a new cast that reused the same slot.
auto TakeCast(uintptr_t ticket) noexcept -> pd2::lucion::Cast {
	std::lock_guard<std::mutex> lock(g_castLock);
	for (auto& slot : g_casts) {
		if (slot.ticket == ticket) {
			const auto cast = slot.cast;
			slot = {};
			return cast;
		}
	}
	return {};
}

void DrawCast(const D2RL::PluginContext*, void* data) noexcept {
	const auto cast = TakeCast(reinterpret_cast<uintptr_t>(data));
	if (cast.valid()) pd2::lucion::draw(cast);
}

void QueueCast(const pd2::lucion::Cast& cast) noexcept {
	if (!g_threads || !cast.valid()) return;
	uintptr_t ticket = 0;
	{
		std::lock_guard<std::mutex> lock(g_castLock);
		for (auto& slot : g_casts) {
			if (slot.ticket) continue;
			ticket = ++g_nextTicket;
			slot = {ticket, cast};
			break;
		}
	}
	if (!ticket) {
		++g_castDrops;
	} else if (g_threads->runOnUiThread(g_context, DrawCast, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		TakeCast(ticket);
		++g_castDrops;
	}
}

void KeepLocalPlayer(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	g_localId = event->playerId;
	{
		std::lock_guard<std::mutex> lock(g_castLock);
		for (auto& slot : g_casts) slot = {};
	}
	{
		std::lock_guard<std::mutex> lock(g_pendingLock);
		// a new game: its own work queued in the old one was discarded
		g_pendingCount = static_cast<int>(std::remove_if(g_pending, g_pending + g_pendingCount, [](const Pending& p) { return p.local; }) - g_pending);
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	g_localPlayer = g_inventory->getLocalPlayer(context, &player) == D2RL::Inventory::Result::Success ? player
	                                                                                                   : D2RL::InvalidPlayerHandle;
	Reconnect(context);
}

// server and client unit ids match, in a local or a hosted game
auto LocalPlayerId() noexcept -> uint32_t {
	using namespace d2r::rva;
	Unit* local = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	return local != nullptr ? At<uint32_t>(local, UnitIdField) : 0xffffffffu;
}

// Remote players (hosted TCP/IP game): unit id and game -> the peer that named it
namespace net = D2RL::Network;
constexpr uint16_t ChannelId = 1;
constexpr uint64_t ChannelToken = 0x5044325232313139ull;  // "PD2R2119"; client and host must match
constexpr uint16_t MessagePlayerId = 1;
constexpr uint16_t MessageChatCommand = 2;  // a chat command for the host (#1144, chat_commands.cpp)
// Verified presentation (#3540): host -> guest game token, guest -> host signed presentation, host -> peers accepted record
constexpr uint16_t MessageGameToken = 9, MessagePresentation = 10, MessagePresentationRelay = 11;
const D2RL::NetworkService* g_network = nullptr;
net::ChannelHandle g_channel = net::InvalidChannelHandle;
struct PeerEntry {
	uint32_t unitId;
	net::PeerHandle peer;
	int32_t game;  // d2r::GameNumber, 0 until PlacePeers knows it
};
constexpr int MaxPeers = 16;
PeerEntry g_peers[MaxPeers] {};
std::mutex g_peerLock;
pd2::ConnectTime g_connectTime;
bool g_tracksLocalPlayer = false;

// Unit ids start again in each game, and the SDK names a peer's player but not its game (#4166). With one live game, as on
// every TCP/IP host, a unit id is enough. With several, PlacePeers finds each guest's game.
auto SeveralGames() noexcept -> bool {
	int live = 0;
	for (uint16_t id = 1; id <= 0x400 && live < 2; ++id) {
		live += d2r::HostGameById(id).game != nullptr;
	}
	return live > 1;
}

// Game thread
auto NumberOf(d2r::Game* game) noexcept -> int32_t {
	return game != nullptr && d2r::sig::GameCounter.state == sigscan::State::Ok ? d2r::GameNumber(game) : 0;
}

// Whether the guest is in the game with this number. `several`: SeveralGames()
auto InGame(const PeerEntry& e, int32_t game, bool several) noexcept -> bool {
	return e.game != 0 ? e.game == game : !several;
}

auto PeerOf(int32_t game, uint32_t unitId) noexcept -> net::PeerHandle {
	const bool several = SeveralGames();
	std::lock_guard<std::mutex> lock(g_peerLock);
	for (const PeerEntry& e : g_peers) {
		if (e.peer != net::InvalidPeerHandle && e.unitId == unitId && InGame(e, game, several)) {
			return e.peer;
		}
	}
	return net::InvalidPeerHandle;
}

auto PlayerUnit(d2r::Game* game, uint32_t unitId) noexcept -> Unit* {
	return d2r::Engine<Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, unitId);
}

// Whether the local player plays in this game: its connection is client 0
auto HasLocal(d2r::Game* game) noexcept -> bool {
	for (auto* client = At<uint8_t*>(game, d2r::rva::GameClients); client != nullptr; client = At<uint8_t*>(client, d2r::rva::ClientNext)) {
		if (At<uint32_t>(client, 0) == 0) {
			return true;
		}
	}
	return false;
}

// This game's guests, without the local player's own connection
auto GuestsOf(d2r::Game* game, PeerEntry (&out)[MaxPeers]) noexcept -> int {
	const uint32_t own = HasLocal(game) ? g_localId.load() : 0xffffffffu;
	const int32_t number = NumberOf(game);
	const bool several = SeveralGames();
	int count = 0;
	std::lock_guard<std::mutex> lock(g_peerLock);
	for (const PeerEntry& e : g_peers) {
		if (e.peer != net::InvalidPeerHandle && e.unitId != own && InGame(e, number, several)) out[count++] = e;
	}
	return count;
}

// Game thread: find the game of each guest that has none yet. With several live games the player comes from the
// connection, and the game is the one where it is the named unit. A guest whose player still loads is tried again (CreditFrame).
void PlacePeers(const D2RL::PluginContext* context, void*) noexcept {
	PeerEntry peers[MaxPeers];
	{
		std::lock_guard<std::mutex> lock(g_peerLock);
		std::memcpy(peers, g_peers, sizeof(peers));
	}
	const bool several = SeveralGames();
	for (const PeerEntry& e : peers) {
		if (e.peer == net::InvalidPeerHandle || e.game != 0) {
			continue;
		}
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (several && g_network->getPeerPlayer(context, g_channel, e.peer, &player) != net::Result::Success) {
			continue;
		}
		int32_t game = several ? 0 : NumberOf(d2r::FindHostGame().game);
		for (uint16_t id = 1; several && game == 0 && id <= 0x400; ++id) {
			d2r::Game* live = d2r::HostGameById(id).game;
			if (live != nullptr && d2r::IsPlayer(context, g_inventory, g_items, player, live, PlayerUnit(live, e.unitId))) {
				game = NumberOf(live);
			}
		}
		std::lock_guard<std::mutex> lock(g_peerLock);
		bool taken = game == 0;
		for (const PeerEntry& other : g_peers) {
			taken |= other.peer != net::InvalidPeerHandle && other.peer != e.peer && other.unitId == e.unitId && other.game == game;
		}
		for (PeerEntry& own : g_peers) {
			if (!taken && own.peer == e.peer && own.unitId == e.unitId) {
				own.game = game;
			}
		}
	}
}

// Season Challenges guest credit (#3508, alpha/challenge_credit.h). The host queues each guest's credit and a frame sends
// what is due until the guest acknowledges; the guest records each credit once and acknowledges on its next frame (a
// client's host connection sends only on the UI thread, #3431).
namespace credit = pd2::alpha::credit;
std::mutex g_creditLock;
credit::Host g_creditHost;
credit::Guest g_creditGuest;
std::vector<credit::Ack> g_acks;

auto Random64() noexcept -> uint64_t {
	uint64_t value = 0;
	BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&value), sizeof(value), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
	return value;
}

// This process's guest token: one per process, so a rejoin of the same game is the same guest.
auto CreditToken() noexcept -> const credit::Token* {
	static credit::Token token {};
	static const bool made = BCryptGenRandom(nullptr, token.data(), static_cast<ULONG>(token.size()),
	                                         BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
	return made ? &token : nullptr;
}

auto OnCreditMessage(net::PeerHandle peer, uint16_t id, const void* data, uint32_t size) noexcept -> bool {
	if (id == credit::HelloMessage && data && size == sizeof(credit::Hello) && peer != net::InvalidPeerHandle) {
		credit::Hello hello;
		std::memcpy(&hello, data, sizeof(hello));
		std::lock_guard<std::mutex> lock(g_creditLock);
		try {
			g_creditHost.Bind(peer, hello.token);
		} catch (...) {
		}
		return true;
	}
	if (id == credit::AckMessage && data && size == sizeof(credit::Ack) && peer != net::InvalidPeerHandle) {
		credit::Ack ack;
		std::memcpy(&ack, data, sizeof(ack));
		std::lock_guard<std::mutex> lock(g_creditLock);
		g_creditHost.Acked(peer, ack);
		return true;
	}
	return id == credit::HelloMessage || id == credit::AckMessage;
}

// Guest: a guest without the Alpha opt-in (Standard) ignores the credit and sends no acknowledgement.
void OnCredit(const void* data, uint32_t size) noexcept {
	credit::Credit received;
	if (!data || size != sizeof(received)) return;
	std::memcpy(&received, data, sizeof(received));
	if (!credit::Valid(received) || !pd2::persistence::ChallengeFactsOn()) return;
	bool fresh = false;
	{
		std::lock_guard<std::mutex> lock(g_creditLock);
		try {
			fresh = g_creditGuest.Take(received);
			if (g_acks.size() < 64) g_acks.push_back({received.game, received.seq, 0});  // a dropped ack: the host resends
		} catch (...) {
			return;
		}
	}
	if (fresh) pd2::persistence::RecordChallengeFact(static_cast<pd2::persistence::ProgressMode>(received.mode), received.key, 1);
}

// Host peers to send to, outside g_peerLock (no SDK call under it).
auto Peers(net::PeerHandle (&out)[MaxPeers]) noexcept -> int {
	int count = 0;
	std::lock_guard<std::mutex> lock(g_peerLock);
	for (const auto& e : g_peers) {
		if (e.peer != net::InvalidPeerHandle && e.unitId != g_localId) out[count++] = e.peer;
	}
	return count;
}

// Every second while a guest's game is not known yet
void RetryPlaces(const D2RL::PluginContext* context) noexcept {
	static uint64_t next = 0;
	const uint64_t now = GetTickCount64();
	if (now < next || d2r::sig::GameCounter.state != sigscan::State::Ok) return;
	next = now + 1000;
	bool waiting = false;
	{
		std::lock_guard<std::mutex> lock(g_peerLock);
		for (const auto& e : g_peers) waiting |= e.peer != net::InvalidPeerHandle && e.game == 0;
	}
	if (waiting) g_threads->runOnGameThread(context, PlacePeers, nullptr);
}

namespace link = pd2::presentation::link;
using pd2::presentation::Relay;

// The held records for a joining peer, after its token: serials let it drop anything older it gets twice.
void SendPresentationState(const D2RL::PluginContext* context, net::PeerHandle peer) noexcept {
	char game[pd2::presentation::MaxToken + 1];
	uint64_t generation = 0;
	if (!link::Session().Game(game, generation, std::time(nullptr))) return;
	g_network->sendToClient(context, g_channel, peer, MessageGameToken, game, static_cast<uint32_t>(std::strlen(game)));
	Relay records[pd2::presentation::MaxSlots];
	const size_t n = link::Session().Records(records, std::size(records), std::time(nullptr));
	for (size_t r = 0; r < n; ++r) g_network->sendToClient(context, g_channel, peer, MessagePresentationRelay, &records[r], sizeof(Relay));
}

// Frame: the host broadcasts a new game token and relays accepted presentations, its own player's included; a guest
// sends its presentation.
void PresentationFrame(const D2RL::PluginContext* context) noexcept {
	static uint64_t sentGeneration = 0;
	char game[pd2::presentation::MaxToken + 1];
	uint64_t generation = 0;
	net::PeerHandle peers[MaxPeers];
	const bool open = link::Session().Game(game, generation, std::time(nullptr));
	if (generation != sentGeneration) {
		sentGeneration = generation;
		if (open) link::HostGame(game);
		const int count = open ? Peers(peers) : 0;  // read after the token: a peer added since got it on joining
		for (int i = 0; i < count; ++i)
			g_network->sendToClient(context, g_channel, peers[i], MessageGameToken, game, static_cast<uint32_t>(std::strlen(game)));
	}
	Relay relays[8];
	if (const size_t n = link::Session().TakeRelays(relays, std::size(relays))) {
		const int count = Peers(peers);
		for (size_t r = 0; r < n; ++r) {
			link::Relayed(relays[r]);  // the host's own client keeps the same records
			for (int i = 0; i < count; ++i)
				g_network->sendToClient(context, g_channel, peers[i], MessagePresentationRelay, &relays[r], sizeof(Relay));
		}
	}
	char text[pd2::presentation::MaxText];
	if (const size_t size = link::TakePresentation(text, sizeof(text))) {
		if (link::Hosting()) pd2::lan::PresentHost({text, size});  // relayed to every peer like a guest's
		else g_network->sendToHost(context, g_channel, MessagePresentation, text, static_cast<uint32_t>(size));
	}
}

void CreditFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	if (g_network == nullptr || g_channel == net::InvalidChannelHandle) return;
	std::vector<std::pair<net::PeerHandle, credit::Credit>> due;
	std::vector<credit::Ack> acks;
	try {
		std::lock_guard<std::mutex> lock(g_creditLock);
		g_creditHost.Due(GetTickCount64(), [&](uint64_t peer, const credit::Credit& c) { due.push_back({peer, c}); });
		acks.swap(g_acks);
	} catch (...) {
		return;
	}
	for (const auto& [peer, c] : due) g_network->sendToClient(context, g_channel, peer, credit::CreditMessage, &c, sizeof(c));
	for (const auto& ack : acks) g_network->sendToHost(context, g_channel, credit::AckMessage, &ack, sizeof(ack));
	PresentationFrame(context);
	RetryPlaces(context);
}

void ForgetPeer(net::PeerHandle peer) noexcept {
	{
		std::lock_guard<std::mutex> lock(g_creditLock);
		g_creditHost.Forget(peer);
	}
	std::lock_guard<std::mutex> lock(g_peerLock);
	for (PeerEntry& e : g_peers) {
		if (e.peer == peer) {
			e.peer = net::InvalidPeerHandle;
		}
	}
}

// A new guest: free the entries of the guests that left.
void ForgetLeft(const D2RL::PluginContext* context, net::PeerHandle peer) noexcept {
	net::PeerHandle listed[MaxPeers] {};
	{
		std::lock_guard<std::mutex> lock(g_peerLock);
		for (int i = 0; i < MaxPeers; ++i) {
			listed[i] = g_peers[i].peer;
			if (listed[i] == peer) {
				return;
			}
		}
	}
	pd2::peers::ForgetLeft(*g_network, context, g_channel, listed, ForgetPeer);
}

// Host: a client names its player unit id (a later name for the same peer replaces the old one)
void OnHostMessage(const D2RL::PluginContext* context, net::ChannelHandle channel, net::PeerHandle peer, uint16_t id, const void* data,
                   uint32_t size, void*) noexcept {
	if (id == pd2::combat::DisplayMessage && peer != net::InvalidPeerHandle) {
		using namespace pd2::combat;
		if (!data || size != sizeof(Display)) return;
		Display report;
		std::memcpy(&report, data, sizeof(report));
		if (!ValidDisplay(report)) return;
		// Only the host creates this tagged envelope. RequestChat copies its exact size through
		// ResolvePeer and the same ticket-validated native client dispatch as the time display.
		char command[EnvelopeSize] {};
		std::memcpy(command, DisplayPrefix, sizeof(DisplayPrefix) - 1);
		std::memcpy(command + sizeof(DisplayPrefix) - 1, &report, sizeof(report));
		pd2::lan::RequestChat(context, channel, peer, command, sizeof(command));
		return;
	}
	if (id == MessageChatCommand && peer != net::InvalidPeerHandle) {
		if (data && size >= sizeof(pd2::combat::DisplayPrefix) - 1 &&
		    std::memcmp(data, pd2::combat::DisplayPrefix, sizeof(pd2::combat::DisplayPrefix) - 1) == 0) return;
		pd2::lan::RequestChat(context, channel, peer, static_cast<const char*>(data), size);
		return;
	}
	if (id == MessagePresentation && peer != net::InvalidPeerHandle) {
		pd2::lan::OfferPresentation(context, channel, peer, static_cast<const char*>(data), size);
		return;
	}
	if (OnCreditMessage(peer, id, data, size)) return;
	if (id != MessagePlayerId || size != sizeof(uint32_t) || peer == net::InvalidPeerHandle) {
		return;
	}
	uint32_t unitId = 0;
	std::memcpy(&unitId, data, sizeof(unitId));
	ForgetLeft(context, peer);
	const bool several = SeveralGames();  // then the same unit id can be another game's player, and PlacePeers decides
	{
		std::lock_guard<std::mutex> lock(g_peerLock);
		for (const PeerEntry& e : g_peers) {
			if (!several && e.peer != net::InvalidPeerHandle && e.peer != peer && e.unitId == unitId) {
				return;  // first claim wins: another client cannot take a player's rests (the SDK cannot check a claim)
			}
		}
		PeerEntry* slot = nullptr;
		for (PeerEntry& e : g_peers) {
			if (e.peer == peer) {
				e.peer = net::InvalidPeerHandle;  // one entry per peer
			}
			if (slot == nullptr && e.peer == net::InvalidPeerHandle) {
				slot = &e;
			}
		}
		if (slot != nullptr) {
			*slot = {unitId, peer, 0};
		}
	}
	g_threads->runOnGameThread(context, PlacePeers, nullptr);
	// After the peer is listed, so a token opened meanwhile reaches it here or from PresentationFrame.
	SendPresentationState(context, peer);
}

void OnClientMessage(const D2RL::PluginContext*, net::ChannelHandle, uint16_t type, const void* data,
                     uint32_t size, void*) noexcept {
	if (type == credit::CreditMessage) return OnCredit(data, size);
	if (type == MessageGameToken && data && size <= pd2::presentation::MaxToken) {
		link::GuestGame({static_cast<const char*>(data), size});
		return;
	}
	if (type == MessagePresentationRelay && data && size == sizeof(Relay)) {
		Relay relay;
		std::memcpy(&relay, data, sizeof(relay));
		link::Relayed(relay);
		return;
	}
	if (type == pd2::lucion::Message && size == sizeof(pd2::lucion::Cast) && data) {
		pd2::lucion::Cast cast;
		std::memcpy(&cast, data, sizeof(cast));
		QueueCast(cast);
		return;
	}
	if (type != pd2::lan::TimeBindingMessage || size != sizeof(pd2::lan::TimeBinding) || !data) return;
	pd2::lan::TimeBinding binding {};
	std::memcpy(&binding, data, sizeof(binding));
	pd2::playtime::ReceiveReplicaBinding(binding);
}

void Connect(const D2RL::PluginContext* context, void*) noexcept;
std::atomic<bool> g_connected {false};

// The side is not told by the peer: the loader's Connected event carries a peer (1) and the game's end a Disconnected
// with none. g_connected stays set until the next game, or that end retried on the title screen and warned (#2719).
void OnConnection(const D2RL::PluginContext* context, const net::ConnectionEvent* event, void*) noexcept {
	if (event->state == net::ConnectionState::Disconnected || event->state == net::ConnectionState::Rejected) {
		pd2::lan::PeerLeft(event->peer);
		if (event->peer == net::InvalidPeerHandle) link::GuestLeft();  // this client's game ended
	}
	if (event->state == net::ConnectionState::Connected) {
		g_connected = true;
	} else if (!g_connected && (event->state == net::ConnectionState::Disconnected ||
	                            (event->state == net::ConnectionState::Rejected &&
	                             event->reason == net::RejectionReason::HostUnavailable))) {
		// a time-out or HostUnavailable before connecting: connect again (README), within the same time
		if (g_connectTime.Left()) {
			g_threads->runOnUiThread(context, Connect, nullptr);
		}
		return;
	}
	if (event->state == net::ConnectionState::Connected) {
		// client side (and the host's own in-process connection): name this player to the host
		const uint32_t unitId = LocalPlayerId();
		if (unitId != 0xffffffffu) {
			g_network->sendToHost(context, g_channel, MessagePlayerId, &unitId, sizeof(unitId));
			pd2::playtime::RequestReplicaBinding(context);
			// Only an opted-in Alpha guest asks for challenge credit; the host skips its own player.
			if (const auto* token = CreditToken(); token && pd2::persistence::ChallengeFactsOn()) {
				const credit::Hello hello {*token};
				g_network->sendToHost(context, g_channel, credit::HelloMessage, &hello, sizeof(hello));
			}
		}
	} else if (event->state == net::ConnectionState::Disconnected && event->peer != net::InvalidPeerHandle) {
		ForgetPeer(event->peer);
	}
}

// UI thread: connect to the host once the player is ready; a TCP client may get Busy until the host's transport packet
// arrives, so it retries on the next UI frames (connect_time.h)
void Connect(const D2RL::PluginContext* context, void*) noexcept {
	if (g_network == nullptr || g_channel == net::InvalidChannelHandle) {
		return;
	}
	const net::Result result = g_network->connectToHost(context, g_channel);
	if ((result == net::Result::Busy || result == net::Result::Unavailable) && g_connectTime.Left()) {
		g_threads->runOnUiThread(context, Connect, nullptr);
	} else if (result != net::Result::Success && result != net::Result::Conflict) {
		plog::Warn("sockets: no host channel (result %u); a remote player's stacked sockets are refused", static_cast<uint32_t>(result));
	}
}

void Reconnect(const D2RL::PluginContext* context) noexcept {
	// A new game of the local player: the guests of its last one are gone. Those still connected play in another game of
	// this process and are kept (#4166).
	net::PeerHandle here[MaxPeers] {};
	{
		std::lock_guard<std::mutex> lock(g_peerLock);
		for (int i = 0; i < MaxPeers; ++i) here[i] = g_peers[i].peer;
	}
	for (net::PeerHandle& peer : here) {
		if (g_network == nullptr || !pd2::peers::Here(*g_network, context, g_channel, peer)) peer = net::InvalidPeerHandle;
	}
	const auto stays = [&here](net::PeerHandle peer) {
		return peer != net::InvalidPeerHandle && std::find(std::begin(here), std::end(here), peer) != std::end(here);
	};
	{
		std::lock_guard<std::mutex> lock(g_peerLock);
		for (PeerEntry& e : g_peers) {
			if (!stays(e.peer)) e.peer = net::InvalidPeerHandle;
		}
	}
	{
		std::lock_guard<std::mutex> lock(g_creditLock);
		g_creditHost.Reset(Random64(), stays);
		g_acks.clear();
	}
	g_connected = false;
	g_connectTime.Start();
	Connect(context, nullptr);
}

auto FindStored(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* want = static_cast<D2RL::Items::ItemInfo*>(user);
	if (item->runtimeId != want->runtimeId) {
		return D2RL::Inventory::IterationAction::Continue;
	}
	*want = *item;
	return D2RL::Inventory::IterationAction::Stop;
}

// Game thread: split each refused stash deposit still on its player's cursor or in the inventory: the rest into the inventory
void SplitStacks(const D2RL::PluginContext* context, void*) noexcept {
	namespace items = D2RL::Items;
	Pending pending[MaxPending];
	int count = 0;
	{
		std::lock_guard<std::mutex> lock(g_pendingLock);
		std::memcpy(pending, g_pending, sizeof(Pending) * g_pendingCount);
		count = g_pendingCount;
		g_pendingCount = 0;
	}
	for (int i = 0; i < count; ++i) {
		const Pending& p = pending[i];
		D2RL::PlayerHandle player = p.local ? g_localPlayer.load() : D2RL::InvalidPlayerHandle;
		const net::PeerHandle peer = p.local ? net::InvalidPeerHandle : PeerOf(p.game, p.owner);
		if (peer != net::InvalidPeerHandle && g_network->getPeerPlayer(context, g_channel, peer, &player) != net::Result::Success) {
			player = D2RL::InvalidPlayerHandle;
		}
		// still the same stack with the same player (it may have moved, or the player left)
		D2RL::ItemHandle source = D2RL::InvalidItemHandle;
		items::ItemInfo info {.structSize = items::ItemInfoSize};
		bool held = player != D2RL::InvalidPlayerHandle &&
		            g_inventory->getCursorItem(context, player, &source) == D2RL::Inventory::Result::Success &&
		            g_items->getItemInfo(context, source, &info) == items::Result::Success && info.runtimeId == p.item;
		if (!held && player != D2RL::InvalidPlayerHandle) {
			info = {.structSize = items::ItemInfoSize, .handle = D2RL::InvalidItemHandle, .runtimeId = p.item};
			const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize,
			                                          .containerMask = items::ContainerBit(items::ItemContainer::Inventory)};
			held = g_inventory->forEachInventoryItem(context, player, &filter, FindStored, &info) == D2RL::Inventory::Result::Success &&
			       info.handle != D2RL::InvalidItemHandle;
		}
		if (!held) {
			continue;
		}
		// a guest's must be the very item of its game: another game's player can hold one with the same id
		d2r::Game* game = p.local ? nullptr : d2r::HostGameById(p.gameId).game;
		if (!p.local && (game == nullptr || NumberOf(game) != p.game ||
		                 !d2r::IsItem(context, g_items, info.handle,
		                              d2r::Engine<Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 4, p.item)))) {
			continue;
		}
		const auto status = pd2::socketstack::SplitOff(player, info, p.keep, [&](const items::Transaction& transaction) {
			items::TransactionResult result {.structSize = items::TransactionResultSize};
			return g_items->executeTransaction(context, &transaction, &result);
		});
		if (status == items::Result::Success) {
			g_split.fetch_add(1);
			if (info.container == items::ItemContainer::Cursor) {
				const auto sent = pd2::socketstack::RefreshCursor(context, *g_items, player, info, p.keep);
				if (sent != items::Result::Success) {
					plog::Warn("sockets: player %u's stack split but cursor refresh failed (result %u)", p.owner, static_cast<uint32_t>(sent));
				}
			}
		} else {
			plog::Warn("sockets: player %u's stack of %d stays whole (keep %d, result %u)", p.owner, info.quantity, p.keep,
			           static_cast<uint32_t>(status));
		}
	}
}

// Game thread (the stash deposit hook): queue a split, or false when none can be made (the stack then simply stays whole)
auto Defer(const Pending& p) noexcept -> bool {
	if ((p.local && g_localPlayer == D2RL::InvalidPlayerHandle) || (!p.local && PeerOf(p.game, p.owner) == net::InvalidPeerHandle)) {
		return false;
	}
	{
		std::lock_guard<std::mutex> lock(g_pendingLock);
		if (g_pendingCount >= MaxPending) {
			return false;
		}
		g_pending[g_pendingCount++] = p;
	}
	if (g_threads->runOnGameThread(g_context, SplitStacks, nullptr) == D2RL::Threads::Result::Success) {
		return true;
	}
	std::lock_guard<std::mutex> lock(g_pendingLock);
	if (g_pendingCount > 0) {
		--g_pendingCount;  // only the game thread appends, so the last entry is this one
	}
	return false;
}

// The split of this player's stack
auto SplitOf(d2r::Game* game, Unit* player, uint32_t item, int32_t keep) noexcept -> Pending {
	const uint32_t owner = At<uint32_t>(player, d2r::rva::UnitIdField);
	return {At<uint16_t>(game, d2r::rva::GameIdField), NumberOf(game), owner, item, keep, owner == LocalPlayerId() && HasLocal(game)};
}

auto Quantity(Unit* item) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, d2r::rva::StatQuantity, 0);
}

// The socket click handler's classifier, with a held stack refused (socket_stack.h RefusesHeldStack). The handler then
// returns before anything moves, so the whole stack stays on the cursor; a later game update splits it to one there, the
// rest in the inventory (SplitStacks), and the next click inserts that one. The source is on the requesting
// player's cursor (mode 4) here: the handler detaches it only after a 3.
auto ClassifySocket(void* game, Unit* player, uint32_t sourceId, uint32_t targetId) noexcept -> int32_t {
	using namespace d2r::rva;
	const int32_t classified = g_classify(game, player, sourceId, targetId);
	if (classified != pd2::socketstack::SocketAccepted || player == nullptr) {
		return classified;
	}
	Unit* filler = d2r::Engine<Unit* (*)(void*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 4, sourceId);
	const bool onCursor = IsItem(filler) && At<int32_t>(filler, UnitMode) == ItemModeCursor;
	const int32_t quantity = onCursor ? Quantity(filler) : 0;
	if (!pd2::socketstack::RefusesHeldStack(classified, onCursor, quantity)) {
		return classified;
	}
	// Refused either way: a stack that cannot be queued stays whole on the cursor (a manual split still works)
	const uint32_t owner = At<uint32_t>(player, UnitIdField);
	if (Defer(SplitOf(static_cast<d2r::Game*>(game), player, sourceId, 1))) {
		g_held.fetch_add(1);
	} else if (plog::Sample(g_unqueued)) {
		plog::Warn("sockets: player %u's held stack of %d stays whole on the cursor (no split job: no player handle or a full queue)", owner,
		           quantity);
	}
	return pd2::socketstack::SocketRefused;
}

// Without the classifier call (signature or relay) a held stack sockets whole, as before #2119
auto InstallHeldStackSplit(const D2RL::PluginContext* context) noexcept -> bool {
	if (context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceRequiredSize) ||
	    context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize)) {
		return false;
	}
	g_context = context;
	// it names the local player and clears an old game's queue: without it the local player's stacks stay whole
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::Lifecycle::GameplayEventListener ready {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
	                                                    .kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
	                                                    .callback = KeepLocalPlayer};
	D2RL::Lifecycle::ListenerHandle readyHandle = D2RL::Lifecycle::InvalidHandle;
	const bool tracked = context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	                     D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) &&
	                     lifecycle->registerGameplayEventListener(context, &ready, &readyHandle) == D2RL::Lifecycle::Result::Success;
	g_tracksLocalPlayer = tracked;
	if (!tracked) {
		plog::Warn("sockets: no LocalPlayerReady listener; the local player's stacks are not split");
	}
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize,
	                                        .localChannelId = ChannelId,
	                                        .compatibilityToken = ChannelToken,
	                                        .hostMessage = OnHostMessage,
	                                        .clientMessage = OnClientMessage,
	                                        .connectionState = OnConnection};
	if (context->QueryService(&g_network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceRequiredSize) ||
	    g_network->registerChannel(context, &channel, &g_channel) != net::Result::Success) {
		g_network = nullptr;
		plog::Warn("sockets: no network channel; a remote player's stacked sockets are refused");
	}
	g_creditHost.Reset(Random64());  // the id of the credits until the local player starts a game, which may never happen
	const D2RL::OverlayService* overlay = nullptr;
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = CreditFrame};
	D2RL::Overlay::CallbackHandle frameHandle = D2RL::Overlay::InvalidCallbackHandle;
	if (g_network && (context->QueryService(&overlay) != D2RL::ServiceQueryResult::Success ||
	                  !D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceRequiredSize) ||
	                  overlay->registerFrameCallback(context, &frame, &frameHandle) != D2RL::Overlay::Result::Success)) {
		plog::Warn("sockets: no frame callback; guests get no Season Challenges credit");
	}
	return RedirectCall(context, ClassifyCallPattern, ClassifyCallAt, reinterpret_cast<uint64_t>(&ClassifySocket),
	                    reinterpret_cast<uint64_t*>(&g_classify));
}

}  // namespace

// The host also has an in-process channel connection. Draw there directly once,
// and send only to this game's guests, without holding the peer lock during SDK calls.
void pd2::lucion::deliver(d2r::Game* game, const Cast& cast) noexcept {
	if (!cast.valid()) return;
	const bool local = HasLocal(game);
	if (local) QueueCast(cast);
	if (!SocketChatAvailable() || (local && g_localId == 0xffffffffu)) return;
	PeerEntry guests[MaxPeers];
	const int count = GuestsOf(game, guests);
	for (int i = 0; i < count; ++i) {
		g_network->sendToClient(g_context, g_channel, guests[i].peer, Message, &cast, sizeof(cast));
	}
}

auto QueueStackSplit(Unit* player, uint32_t item, int32_t keep) noexcept -> bool {
	return Defer(SplitOf(At<d2r::Game*>(player, d2r::rva::UnitGame), player, item, keep));
}

auto SocketChatAvailable() noexcept -> bool {
	return g_tracksLocalPlayer && g_network != nullptr && g_channel != net::InvalidChannelHandle;
}

auto SendCombatDisplay(const D2RL::PluginContext* context, const pd2::combat::Display& report) noexcept -> bool {
	const auto display = pd2::combat::ReportForGuest(report);
	return SocketChatAvailable() && g_network->sendToHost(context, g_channel, pd2::combat::DisplayMessage,
	                                                     &display, sizeof(display)) == net::Result::Success;
}

auto SendChatCommandToHost(const D2RL::PluginContext* context, const char* text, uint32_t size) noexcept -> bool {
	return SocketChatAvailable() && size > 0 &&
	       g_network->sendToHost(context, g_channel, MessageChatCommand, text, size) == net::Result::Success;
}

namespace {
struct QueuedChat {
	uint32_t size;
	char text[256];
};

void SendQueuedChat(const D2RL::PluginContext* context, void* data) noexcept {
	auto* chat = static_cast<QueuedChat*>(data);
	SendChatCommandToHost(context, chat->text, chat->size);
	delete chat;
}
}  // namespace

auto QueueChatCommandToHost(const D2RL::PluginContext* context, const char* text, uint32_t size) noexcept -> bool {
	if (!SocketChatAvailable() || !g_threads || size == 0 || size > sizeof(QueuedChat::text)) return false;
	auto* chat = new (std::nothrow) QueuedChat {size, {}};
	if (!chat) return false;
	std::memcpy(chat->text, text, size);
	// shortcut: an unload discards queued work, so a send queued then leaks its 260 bytes once
	if (g_threads->runOnUiThread(context, SendQueuedChat, chat) == D2RL::Threads::Result::Success) return true;
	delete chat;
	return false;
}

auto RemotePlayerNamed(uint32_t unitId) noexcept -> bool {
	std::lock_guard<std::mutex> lock(g_peerLock);
	return std::any_of(std::begin(g_peers), std::end(g_peers), [unitId](const PeerEntry& e) {
		return e.peer != net::InvalidPeerHandle && e.unitId == unitId;
	});
}

auto RemotePlayerIds(d2r::Game* game, uint32_t (&out)[16]) noexcept -> int {
	static_assert(sizeof(out) / sizeof(out[0]) == MaxPeers);
	PeerEntry guests[MaxPeers];
	const int count = GuestsOf(game, guests);
	for (int i = 0; i < count; ++i) out[i] = guests[i].unitId;
	return count;
}

auto CreditRemotePlayer(d2r::Game* game, uint32_t unitId, const char* key, uint8_t mode) noexcept -> bool {
	const net::PeerHandle peer = PeerOf(NumberOf(game), unitId);
	std::lock_guard<std::mutex> lock(g_creditLock);
	try {
		return peer != net::InvalidPeerHandle && g_creditHost.Earn(peer, key, mode);
	} catch (...) {
		return false;
	}
}

auto RemotePlayerHandle(const D2RL::PluginContext* context, d2r::Game* game, uint32_t unitId, D2RL::PlayerHandle* player) noexcept -> bool {
	if (g_network == nullptr || game == nullptr) {
		return false;
	}
	net::PeerHandle named[MaxPeers] {};
	{
		std::lock_guard<std::mutex> lock(g_peerLock);
		for (int i = 0; i < MaxPeers; ++i) {
			if (g_peers[i].unitId == unitId) named[i] = g_peers[i].peer;
		}
	}
	Unit* unit = d2r::Engine<Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, unitId);
	for (const net::PeerHandle peer : named) {
		D2RL::PlayerHandle handle = D2RL::InvalidPlayerHandle;
		if (peer != net::InvalidPeerHandle && g_network->getPeerPlayer(context, g_channel, peer, &handle) == net::Result::Success &&
		    d2r::IsPlayer(context, g_inventory, g_items, handle, game, unit)) {
			*player = handle;
			return true;
		}
	}
	return false;
}

auto MarkSocketedCompact(Unit* filler) noexcept -> bool {
	using namespace d2r::rva;
	if (!IsItem(filler)) {
		return false;
	}
	const auto isType = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType);
	if (isType(filler, ItemTypeGem) == 0 && isType(filler, ItemTypeRune) == 0) {
		return false;
	}
	auto* data = d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitItemData)(filler);
	if (data == nullptr) {
		return false;
	}
	auto& flags = *reinterpret_cast<uint32_t*>(data + ItemDataFlags);
	if ((flags & ItemFlagCompactSave) != 0) {
		return false;
	}
	flags |= ItemFlagCompactSave;
	plog::Sample(g_marked);
	return true;
}

auto InstallSocketRules(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	using namespace d2r::rva;
	const bool hook = context->InstallInlineHook(d2r::sig::SocketFillerMods.rva, SocketFillerModsEntry, sizeof(SocketFillerModsEntry),
	                                             SocketMods, &g_original);
	const bool stackable = InstallStackableSockets(context);
	const bool held = InstallHeldStackSplit(context);
	std::snprintf(report, reportSize, "socket mods once%s; stackable sockets%s; held stacks split before socketing%s",
	              hook ? "" : " FAILED (bytes differ)", stackable ? "" : " FAILED (signature, service or relay)",
	              held ? "" : " FAILED (signature, service or relay)");
	return (hook ? 1 : 0) + (stackable ? 1 : 0) + (held ? 1 : 0);
}

auto SocketRuleCount() noexcept -> int {
	return 3;
}

auto SocketRuleCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size,
	              "socketed fillers marked compact %u, stackables let roll sockets %u, stacks split %u, held stacks refused for a split %u "
	              "(not queued %u), Lucion casts not queued %u",
	              g_marked.load(), g_stackRolls.load(), g_split.load(), g_held.load(), g_unqueued.load(), g_castDrops.load());
}

namespace {

parts::PartReg g_part(120, "sockets", parts::Counted<InstallSocketRules, SocketRuleCount>);
parts::CountersReg g_counters(120, SocketRuleCounters);

}  // namespace
