// Monsters remaining (#1534, #1656). PD2 shows "Monsters Remaining: N" in its screen info: its server (ProjectDiablo.dll
// 0x103453f0, every 12 frames) sends packet 0xAD (flag, count) with the same ledger, spawned - killed, and BH.dll draws
// it (docs/research/monsters-remaining.md). Here the line is the last row of D2R's own zone info block.
//
// The count is the one D2R keeps: MonsterRegion.cpp holds, per level, the counted hostile monsters spawned and killed
// (*(game + 0x1d0)[level] -> +0x2cc and +0x2d0; monstats neverCount and non-hostile units are left out by D2R itself).
// remaining = spawned - killed. D2R makes a room's monsters when the player first comes near the room, so the count
// covers the rooms met so far; nothing is forced to populate (PD2 forces nothing either). PD2's rule: the count is
// final once rooms made x 100 / rooms >= 90 (mc::Explored); until then the line reads "50+" (PD2: "100+"), after it
// the number, "50+" over 50 (mc::Text). The rooms are the region's own, as PD2 reads them: +0x04 made, +0x0c counted
// (mc::ReadRooms; not the drlg room list, whose outdoor rooms never all make monsters, #1729). A native map level counts
// instead its drlg rooms that hold a walkable area in the DS1 file it loaded, and those of them made (NativeRooms,
// mc::WalkableRooms, #3504): its region counts every room of the DS1 grid, mostly lava or void. A town (mc::IsTown, PD2's
// own five ids) or a level whose ledger counted no monster shows no line.
//
// Native, once: no SDK service gives a plugin the counts (LifecycleService has the death event only), so one hook on
// the ledger "spawned" call (build 93847 0x509520 (regions, room, unit, skip), found by signature) asks for a refresh
// when a monster is made. The hook calls the original untouched. The ledger is server data: it is read from the
// player's own game on the game thread (ThreadService::runOnGameThread, about every 250 ms) and published in one atomic
// the text box hook reads. A TCP/IP guest polls the host for that word (#2132) and is answered from its own game (#4170).
// Drawing: no SDK service adds a zone info row, so two more hooks, by signature. D2R's zone info builder (93847
// 0x14751e0 (panel)) rebuilds the panel's newline-separated text (area / difficulty / game type ... at panel +0x198,
// the terror-zone lines at +0x1e8); its hook only learns the panel. The panel update (0x1476290) then hands that text,
// with the loader's mod name row added, to the panel's text box (+0x170) through TextBox::SetText (0x86dd50 (box,
// {text, length}*), which copies it). That hook adds "\nMonsters Remaining: N" for the panel's box only, so D2R draws
// it as the block's last row: same font, colour and right alignment, hidden with the automap (TAB), the terror-zone
// lines below it.
//
// Area level (#2194): the same refresh reads the level's effective area level, D2R's own area monster level function
// (AreaMonsterLevelFn, 93847 0x508f80 (game, level, difficulty, expansion)) on the same game, so a native map level's
// area level (core-events native_area.cpp hooks that function) and a terror zone's are in it. Its row, "Area Level: N",
// goes on in the same text box hook, before the monsters row; a level change drops it until the next refresh.
#include "monsters_remaining.h"
#include "monsters_remaining/sync.h"
#include "part_registry.h"

#include "log.h"
#include "monster_count.h"  // common/: the ledger read and its text
#include "pd2_engine.h"
#include "player_game.h"
#include "sig.h"
#include "sig_hook.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <windows.h>

namespace monsters_remaining {

namespace {

namespace mc = pd2::monstercount;

constexpr size_t RegionSpawned = 0x2cc, RegionKilled = 0x2d0;  // MonsterRegion: counted hostile monsters spawned, killed
constexpr size_t RegionRoomsMade = 0x04, RegionRooms = 0x0c;  // MonsterRegion: rooms that made their monsters, rooms counted
namespace net = D2RL::Network;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
std::atomic<int32_t> g_level {-1};
std::atomic<uint32_t> g_spawns {0}, g_builds {0}, g_appended {0};
std::atomic<uint64_t> g_text {0};  // published: see Pack
std::atomic<uint64_t> g_area {0};  // published: see PackArea
std::atomic<uint64_t> g_rooms {0};  // the local level's rooms as last read: made << 32 | total (counters only)
bool g_areaOn = false;  // its signatures resolved (set once in Install)
bool g_nativeOn = false;  // LevelGet resolved (set once in Install)
std::atomic<uint64_t> g_lastQueued {0};  // the builder (UI thread) and spawns (game thread)

// (regions, room, unit, skip): ++spawned unless skip. The first 15 bytes: push rbx / sub rsp,0x20 / mov rax,r8 /
// mov rbx,rcx / test r9d,r9d.
using SpawnedFn = void (*)(const uint8_t* const*, void*, void*, int) noexcept;
SpawnedFn g_spawned = nullptr;
constexpr uint8_t SpawnedEntry[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x49, 0x8b, 0xc0, 0x48, 0x8b, 0xd9, 0x45, 0x85, 0xc9};

template <class T>
auto Field(const void* base, size_t offset) noexcept -> T {
	T value;
	std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof value);
	return value;
}

void QueueRefresh() noexcept;

void OnSpawned(const uint8_t* const* regions, void* room, void* unit, int skip) noexcept {
	++g_spawns;
	g_spawned(regions, room, unit, skip);
	QueueRefresh();
}

auto LevelCount(const D2RL::PluginContext* context) noexcept -> int32_t {
	D2RL::DataTables::TableView view {.structSize = D2RL::DataTables::TableViewSize};
	// the bank only picks the compiled copy; every bank has the same levels
	if (g_tables->getTable(context, D2RL::DataTables::Bank::Rotw, D2RL::DataTables::TableId::Levels, &view) !=
	    D2RL::DataTables::Result::Success) {
		return 0;
	}
	return static_cast<int32_t>(view.rowCount);
}

// The level's area level in this game, 0 when there is none to read
auto AreaLevel(d2r::Game* game, int32_t level, int32_t levels) noexcept -> int32_t {
	if (!g_areaOn || level < 0 || level >= levels) {
		return 0;
	}
	__try {
		return game == nullptr ? 0
		                       : static_cast<int32_t>(d2r::Engine<uint64_t (*)(void*, int32_t, uint8_t, bool) noexcept>(
		                             d2r::sig::AreaMonsterLevelFn)(game, level, d2r::At<uint8_t>(game, d2r::rva::GameDifficulty),
		                                                           d2r::At<uint8_t>(game, d2r::rva::GameDataFlag) != 1));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

uint64_t Area(const D2RL::PluginContext* context, d2r::Game* game, int32_t level) noexcept {
	return sync::PackArea(level, mc::IsTown(level) ? 0 : AreaLevel(game, level, LevelCount(context)));
}

// A native map's drlg rooms (#3504), D2R 93847 (the same in 95032 / loader 1.4.0, which keeps these functions):
// DrlgLevel +0x18 -> {map, uint32 picked File index} (preset level build 0x3dd6a0 rolls it from lvlprest Files);
// DrlgRoom +0x60 tile rect (LevelRoomExAt 0x3275b0), +0x58 its built room (RoomExRoom 0x3289a0), +0xa0 bit 0 "made its
// monsters", kept when the room is freed (0x361260 copies the room's +0x54 bit 0, which RoomPopulate's callers set,
// 0x4042a0 / 0x2f04e0).
constexpr int LevelPreset = 0x18, PresetFile = 0x08, DrlgRoomRect = 0x60, DrlgRoomBuilt = 0x58, DrlgRoomMade = 0xa0,
              RoomFlags = 0x54;
constexpr int32_t MaxLevelRooms = 4096;

// False when the level is no native map, is not built yet or its pick is not in the table: the region's own count holds
auto NativeRooms(d2r::Game* game, int32_t level, mc::Rooms* out) noexcept -> bool {
	const auto* any = pd2::nativemaprooms::Any(level);
	if (any == nullptr || !g_nativeOn || d2r::At<uint64_t>(game, d2r::rva::GameActCount) <= static_cast<uint64_t>(any->act)) return false;
	void* act = d2r::At<void**>(game, d2r::rva::GameActs)[any->act];
	auto* drlg = act == nullptr ? nullptr
	                            : d2r::Engine<uint8_t* (*)(uint8_t, void*, int32_t) noexcept>(d2r::sig::LevelGet)(
	                                  d2r::At<uint8_t>(game, d2r::rva::GameDataFlag), d2r::At<void*>(act, d2r::rva::ActDrlg), level);
	const uint8_t* preset = drlg != nullptr ? d2r::At<const uint8_t*>(drlg, LevelPreset) : nullptr;
	const auto* v = preset != nullptr ? pd2::nativemaprooms::Find(level, d2r::At<int32_t>(preset, PresetFile)) : nullptr;
	if (v == nullptr) return false;
	static mc::LevelRoom rooms[MaxLevelRooms];  // game thread only
	int32_t n = 0;
	for (const uint8_t* r = d2r::At<const uint8_t*>(drlg, d2r::rva::LevelFirstRoomEx); r != nullptr && n < MaxLevelRooms;
	     r = d2r::At<const uint8_t*>(r, d2r::rva::DrlgRoomNext)) {
		const uint8_t* built = d2r::At<const uint8_t*>(r, DrlgRoomBuilt);
		rooms[n++] = {d2r::At<int32_t>(r, DrlgRoomRect), d2r::At<int32_t>(r, DrlgRoomRect + 4),
		              (d2r::At<uint32_t>(r, DrlgRoomMade) & 1) != 0 || (built != nullptr && (d2r::At<uint32_t>(built, RoomFlags) & 1) != 0)};
	}
	if (n == 0) return false;
	*out = mc::WalkableRooms(*v, d2r::At<int32_t>(drlg, d2r::rva::LevelTileX), d2r::At<int32_t>(drlg, d2r::rva::LevelTileY), rooms, n);
	return out->total > 0;
}

// Local refreshes and guest replies both read the ledger of their own game, on the host game thread.
uint64_t Count(const D2RL::PluginContext* context, d2r::Game* game, int32_t level) noexcept {
	if (level == g_level.load()) g_rooms.store(0);
	mc::Ledger ledger;
	mc::Rooms rooms;
	__try {
		const auto* regions = game != nullptr ? d2r::At<const uint8_t* const*>(game, d2r::rva::GameMonRegions) : nullptr;
		if (!sync::Eligible(level) || !mc::Read(regions, level, LevelCount(context), RegionSpawned, RegionKilled, &ledger) ||
		    !mc::Shown(ledger)) return 0;
		if (!NativeRooms(game, level, &rooms)) rooms = mc::ReadRooms(regions[level], RegionRoomsMade, RegionRooms);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
	if (level == g_level.load()) g_rooms.store(static_cast<uint64_t>(rooms.made) << 32 | static_cast<uint32_t>(rooms.total));
	return sync::Pack(level, mc::Remaining(ledger), mc::Explored(rooms));
}

// Polls name a player and level as lookup hints only. The SDK exposes an opaque PlayerHandle,
// with no level query. Check the live peer, then use the existing server FindUnit signature
// and the SDK level export to require a player in that area. No client supplies ledger values.
D2RL::Reimplementations::GetLevelIdFromUnitFn g_levelOf = nullptr;
const D2RL::NetworkService* g_network = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;  // tells a guest's game when several are live
net::ChannelHandle g_channel = net::InvalidChannelHandle;
std::mutex g_lock;
sync::Host g_host;
sync::Guest g_guest;
bool g_remote = false;
uint32_t g_player = D2RL::Lifecycle::InvalidUnitId;

// The game a player is in, by unit id and level (-1: any). With several live (on a server, or while the one just left is
// still there) a guest's handle must fit too, and null means that none fits or more than one.
d2r::Game* GameOf(const D2RL::PluginContext* context, D2RL::PlayerHandle handle, uint32_t player, int32_t level) noexcept {
	__try {
		return d2r::PlayerGame(context, g_inventory, handle, [player, level](d2r::Unit* unit) noexcept {
			return d2r::At<uint32_t>(unit, d2r::rva::UnitIdField) == player && (level < 0 || g_levelOf(unit) == level);
		});
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

void __cdecl Refresh(const D2RL::PluginContext* context, void*) noexcept {
	uint32_t player;
	{
		const std::lock_guard lock(g_lock);
		player = g_player;
	}
	const int32_t level = g_level.load();
	d2r::Game* game = GameOf(context, D2RL::InvalidPlayerHandle, player, -1);
	g_area.store(Area(context, game, level));
	g_text.store(Count(context, game, level));
}

bool InArea(d2r::Game* game, sync::Request request) noexcept {
	__try {
		if (!game) return false;
		auto* unit = d2r::Engine<void* (*)(void*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, request.player);
		return unit && g_levelOf(unit) == request.level;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

void Answer(const D2RL::PluginContext* context, void* token) noexcept {
	sync::Pending pending;
	{
		const std::lock_guard lock(g_lock);
		pending = g_host.Take(reinterpret_cast<uintptr_t>(token), GetTickCount64());
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (!pending.peer || g_network->getPeerPlayer(context, g_channel, pending.peer, &player) != net::Result::Success ||
	    player == D2RL::InvalidPlayerHandle) return;
	d2r::Game* game = GameOf(context, player, pending.request.player, pending.request.level);
	if (!InArea(game, pending.request)) return;
	const int32_t level = pending.request.level;
	const sync::Reply reply {pending.request.serial, Count(context, game, level), Area(context, game, level)};
	g_network->sendToClient(context, g_channel, pending.peer, sync::Snapshot, &reply, sizeof(reply));
}

void OnHostMessage(const D2RL::PluginContext* context, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
                   const void* data, uint32_t size, void*) noexcept {
	sync::Request request;
	if (!sync::Decode(id, sync::Poll, data, size, request)) return;
	uint64_t ticket;
	{
		const std::lock_guard lock(g_lock);
		ticket = g_host.Reserve(peer, request, GetTickCount64());
	}
	if (ticket && g_threads->runOnGameThread(context, Answer, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		const std::lock_guard lock(g_lock);
		g_host.Take(ticket, GetTickCount64());
	}
}

void OnClientMessage(const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	sync::Reply reply;
	if (!sync::Decode(id, sync::Snapshot, data, size, reply)) return;
	const std::lock_guard lock(g_lock);
	if (g_remote && g_guest.Accept(reply, g_level.load(), GetTickCount64())) {
		g_text.store(reply.word);
		g_area.store(reply.area);
	}
}

void OnConnection(const D2RL::PluginContext*, const net::ConnectionEvent* event, void*) noexcept {
	if (!event || (event->state != net::ConnectionState::Disconnected && event->state != net::ConnectionState::Rejected)) return;
	const std::lock_guard lock(g_lock);
	if (event->peer) g_host.Forget(event->peer);
	if (g_remote) {
		g_guest.Reset();
		g_text.store(0);
		g_area.store(0);
	}
}

// Called at the same cadence as local refreshes, only when the loader reports no game thread.
void PollHost(uint64_t now) noexcept {
	if (g_channel == net::InvalidChannelHandle) return;
	sync::Request request;
	{
		const std::lock_guard lock(g_lock);
		if (g_player == D2RL::Lifecycle::InvalidUnitId || !sync::Eligible(g_level.load())) return;
		g_remote = true;
		if (now >= g_guest.expires) {
			g_text.store(0);
			g_area.store(0);
		}
		request = {g_guest.Issue(now), g_player, g_level.load()};
	}
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (g_network->getChannelInfo(g_context, g_channel, &info) != net::Result::Success) return;
	if (info.connectionState == net::ConnectionState::Connected) {
		g_network->sendToHost(g_context, g_channel, sync::Poll, &request, sizeof(request));
	} else if (info.connectionState == net::ConnectionState::Disconnected ||
	           (info.connectionState == net::ConnectionState::Rejected && info.rejectionReason == net::RejectionReason::HostUnavailable)) {
		g_network->connectToHost(g_context, g_channel);
	}
}

bool RegisterChannel(const D2RL::PluginContext* context) noexcept {
	if (const HMODULE core = GetModuleHandleA(D2RL::CoreExports::CoreDllName)) {
		g_levelOf = reinterpret_cast<D2RL::Reimplementations::GetLevelIdFromUnitFn>(
		    GetProcAddress(core, D2RL::Reimplementations::GetLevelIdFromUnitInfo.name));
	}
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize,
	                                        .localChannelId = 3,
	                                        .compatibilityToken = 0x5044325232313342ULL,  // PD2R213B: with the area level
	                                        .hostMessage = OnHostMessage,
	                                        .clientMessage = OnClientMessage,
	                                        .connectionState = OnConnection};
	if (context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) g_inventory = nullptr;
	return g_levelOf && d2r::sig::FindUnit.state == sigscan::State::Ok && d2r::sig::GameKey.state == sigscan::State::Ok &&
	       d2r::sig::GameById.state == sigscan::State::Ok && context->QueryService(&g_network) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceRequiredSize) &&
	       g_network->registerChannel(context, &channel, &g_channel) == net::Result::Success;
}

void Ready(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	const std::lock_guard lock(g_lock);
	g_player = event->playerId;
}

void Forget(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	const std::lock_guard lock(g_lock);
	g_host.Forget();
	g_guest.Reset();
	g_remote = false;
	g_player = D2RL::Lifecycle::InvalidUnitId;
	g_level.store(-1);
	g_lastQueued.store(0);
	g_text.store(0);
	g_area.store(0);
}

void OnLevel(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (event != nullptr) {
		const std::lock_guard lock(g_lock);
		g_guest.Reset();
		g_level.store(event->currentValue);
		g_text.store(0);
		g_area.store(0);
		g_lastQueued.store(0);  // the next build refreshes at once, so the new level's rows come back without waiting
	}
}

// D2R's zone info builder (panel). Its entry: mov r11,rsp / push rbp / push rbx / push rdi / lea rbp,[r11 - frame]; the
// pattern then needs lea rdi,[rcx + 0x198] (the block's string) and lea r12,[rcx + 0x1e8] (the terror-zone lines).
using BuildFn = void (*)(uint8_t*) noexcept;
BuildFn g_build = nullptr;
constexpr uint32_t BuildEntrySize = 13;
std::atomic<uint8_t*> g_panel {nullptr};
constexpr size_t PanelTextBox = 0x170;  // the panel's text box for the block (93847: the panel update 0x1476290 sets it)

// TextBox::SetText (box, {text, length}*): copies the text. Entry: push rbx / sub rsp,0x20 / mov r8,[rdx+8] / mov rbx,rcx.
struct TextView {
	const char* text;
	size_t length;
};
using SetTextFn = void (*)(void*, const TextView*) noexcept;
SetTextFn g_setText = nullptr;
constexpr uint8_t SetTextEntry[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x4c, 0x8b, 0x42, 0x08, 0x48, 0x8b, 0xd9};
constexpr size_t MaxBlock = 2048;  // a longer block is passed on untouched

void QueueRefresh() noexcept {
	const uint64_t now = GetTickCount64();
	uint64_t last = g_lastQueued.load();
	if (now - last >= sync::RefreshMs && g_lastQueued.compare_exchange_strong(last, now)) {
		const auto queued = g_threads->runOnGameThread(g_context, Refresh, nullptr);
		if (queued == D2RL::Threads::Result::Unavailable) {
			PollHost(now);
		}
	}
}

// The builder only tells which panel is the zone info (and paces the refresh)
void OnBuild(uint8_t* panel) noexcept {
	g_build(panel);
	g_panel.store(panel, std::memory_order_relaxed);
	++g_builds;
	QueueRefresh();
}

// The block's text reaches its text box last, after anything else added rows (the loader adds the mod name after the
// builder returns), so the row goes on here: the panel's box gets text + "\n" + the row, in a copy (SetText copies).
void OnSetText(void* box, const TextView* view) noexcept {
	const uint64_t word = g_text.load();
	const uint64_t area = g_area.load();
	const int32_t level = g_level.load() & 0xffff;
	uint8_t* panel = g_panel.load(std::memory_order_relaxed);
	bool ours = false;
	__try {
		ours = panel != nullptr && box == Field<void*>(panel, PanelTextBox) && view != nullptr && view->length < MaxBlock;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	if (!ours) {  // every other text box in the UI goes through here too
		g_setText(box, view);
		return;
	}
	char rows[96];  // "Area Level: N", then "Monsters Remaining: N", each for the current level only
	size_t r = 0;
	if ((area >> 63) != 0 && static_cast<int32_t>(area >> 32 & 0xffff) == level) {
		r += std::snprintf(rows, sizeof rows, "Area Level: %u", static_cast<uint32_t>(area));
	}
	if ((word >> 63) != 0 && static_cast<int32_t>(word >> 32 & 0xffff) == level) {
		if (r != 0) {
			rows[r++] = '\n';
		}
		mc::Text(static_cast<int32_t>(static_cast<uint32_t>(word)), (word >> 62 & 1) != 0, rows + r, sizeof rows - r);
		r += std::strlen(rows + r);
	}
	if (r == 0) {
		g_setText(box, view);
		return;
	}
	static char block[MaxBlock + 64];  // UI thread only
	std::memcpy(block, view->text, view->length);
	size_t n = view->length;
	// the loader's mod name row ends with a newline (the gap before the terror-zone lines): the row goes before it
	const bool trailing = n != 0 && block[n - 1] == '\n';
	if (n != 0 && !trailing) {
		block[n++] = '\n';
	}
	std::memcpy(block + n, rows, r);
	n += r;
	if (trailing) {
		block[n++] = '\n';
	}
	const TextView longer {block, n};
	++g_appended;
	g_setText(box, &longer);
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (lifecycle, thread or data table service missing)");
		return;
	}
	g_context = context;
	uint64_t build = 0;
	if (sigscan::ScanUnique(context->exeBase,
	                        "4c 8b dc 55 53 57 49 8d ab ?? ?? ?? ?? 48 81 ec ?? ?? ?? ?? 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 85 ?? ?? ?? ?? "
	                        "49 89 73 10 48 8d b9 98 01 00 00 48 8b 07 33 f6 4d 89 63 18 4c 8d a1 e8 01 00 00",
	                        0, &build) != 1) {
		std::snprintf(report, size, "FAILED (D2R's zone info builder: signature not found)");
		return;
	}
	uint8_t buildEntry[BuildEntrySize];  // the frame size varies by build; the pattern fixed the rest
	std::memcpy(buildEntry, reinterpret_cast<const uint8_t*>(context->exeBase + build), sizeof buildEntry);
	plog::Info("monsters remaining: zone info builder at 0x%llx", static_cast<unsigned long long>(build));
	if (!context->InstallInlineHook(build, buildEntry, sizeof buildEntry, OnBuild, &g_build) ||
	    !sigscan::HookBySignature(context, "TextBoxSetText",
	                              "40 53 48 83 ec 20 4c 8b 42 08 48 8b d9 48 8b 12 48 81 c1 88 00 00 00 e8 ?? ?? ?? ?? 48 8b cb 48 83 c4 20 5b e9",
	                              0, SetTextEntry, sizeof SetTextEntry, OnSetText, &g_setText)) {
		std::snprintf(report, size, "FAILED (the zone info builder or text box hook was refused)");
		return;
	}
	if (!sigscan::HookBySignature(context, "MonsterRegionSpawned",
	                              "40 53 48 83 ec 20 49 8b c0 48 8b d9 45 85 c9 74 16 ba 02 00 00 00 48 8b c8 44 8d 42 ff "
	                              "48 83 c4 20 5b e9 ?? ?? ?? ?? 48 8b ca e8 ?? ?? ?? ?? 48 63 c8 48 8b 04 cb ff 80 cc 02 00 00",
	                              0, SpawnedEntry, sizeof SpawnedEntry, OnSpawned, &g_spawned)) {
		std::snprintf(report, size, "FAILED (the monster ledger spawn call: signature or bytes differ)");
		return;
	}
	g_nativeOn = d2r::sig::LevelGet.state == sigscan::State::Ok;
	g_areaOn = d2r::sig::AreaMonsterLevelFn.state == sigscan::State::Ok && d2r::sig::GameKey.state == sigscan::State::Ok &&
	           d2r::sig::GameById.state == sigscan::State::Ok;
	using Kind = D2RL::Lifecycle::GameplayEventKind;
	const D2RL::Lifecycle::GameplayEventListener listeners[] = {
		{.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = Kind::LocalPlayerReady, .callback = Ready},
		{.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = Kind::LevelChanged, .callback = OnLevel},
		{.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = Kind::GameLeft, .callback = Forget},
		{.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = Kind::GameJoined, .callback = Forget},
	};
	for (const auto& listener : listeners) {
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
			std::snprintf(report, size, "FAILED (a lifecycle listener was refused)");
			return;
		}
	}
	const bool guests = RegisterChannel(context);
	std::snprintf(report, size, "the zone info ends with %sMonsters Remaining: N (50+ over 50 or under 90%% of the rooms made)%s",
	              g_areaOn ? "Area Level: N and " : "(no area level: a signature is missing) ", guests ? "" : " (guest sync off)");
}

void Counters(char* out, size_t size) noexcept {
	const uint64_t word = g_text.load();
	const uint64_t area = g_area.load();
	const uint64_t rooms = g_rooms.load();
	std::snprintf(out, size, "monsters remaining: level %d, area level %u, rooms %u of %u, %u ledger spawns seen, %u zone info builds, %u rows added, showing %s%u%s",
	              g_level.load(), (area >> 63) != 0 ? static_cast<uint32_t>(area) : 0u, static_cast<uint32_t>(rooms >> 32), static_cast<uint32_t>(rooms),
	              g_spawns.load(), g_builds.load(), g_appended.load(), (word >> 63) != 0 ? "" : "nothing (", static_cast<uint32_t>(word), (word >> 63) != 0 ? "" : ")");
}

}  // namespace monsters_remaining

namespace {

parts::PartReg g_part(100, "monsters", false, monsters_remaining::Install);  // PD2 Monsters Remaining: hostile monsters left in the level, in the zone info (#1534)
parts::CountersReg g_counters(70, monsters_remaining::Counters);

}  // namespace
