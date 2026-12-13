#include "blood_aura.hpp"
#include "host_game.h"
#include "blood_aura_policy.hpp"

#include "core/remote_buffs.hpp"
#include <D2RLPlugin/inventory.h>
#include "systems/buff_tracker/buff_tracker.hpp"


#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace BuffPanel::Systems::BloodAura {
namespace {

constexpr std::uint32_t TickMilliseconds = 500;
constexpr std::uint64_t ConnectRetryMilliseconds = 2000;
enum class HostLink : std::uint8_t { None, Connecting, Connected, Refused };

const D2RL::PluginContext* Context{};
const D2RL::ThreadService* Threads{};
const D2RL::LifecycleService* Lifecycle{};
const D2RL::NetworkService* Network{};
D2RL::Network::ChannelHandle Channel{D2RL::Network::InvalidChannelHandle};
std::array<D2RL::Lifecycle::ListenerHandle, 2> GameplayListeners{};
bool DedicatedServer{};

// This 3.4 port is read-only. The 3.3 relay, mutation and dedicated-server paths are omitted.
namespace inv = D2RL::Inventory;
namespace items = D2RL::Items;
const D2RL::InventoryService* Inventory{};
std::atomic<unsigned> Bound{};
namespace net = D2RL::Network;
std::atomic<bool> ReadReady{};
// ThreadService discards queued work on unload, but a callback may already be
// using the channel or tracker. Stop admission and drain those calls before
// releasing either. Never hold the admission or roster lock across SDK calls.
std::mutex CallbackMutex;
std::condition_variable Drained;
bool AcceptCallbacks{};
unsigned ActiveCallbacks{};

struct CallbackScope final {
    bool active;
    CallbackScope() noexcept {
        std::lock_guard lock(CallbackMutex);
        active = AcceptCallbacks;
        if (active) ++ActiveCallbacks;
    }
    CallbackScope(const CallbackScope&) = delete;
    ~CallbackScope() {
        if (!active) return;
        std::lock_guard lock(CallbackMutex);
        if (!--ActiveCallbacks) Drained.notify_all();
    }
};

struct HostEntry final {
    std::uint32_t unitId{}; // always read from the server roster
    bool bound{};
    std::uint64_t retryAt{};
    std::uint32_t clientId{};
    D2RL::PlayerHandle player{};
    Core::RemoteBuffList snapshot{}, delivered{};
    std::uint64_t sentAt{};
    bool pending{};
    D2RL::Network::PeerHandle peer{};
};
constexpr unsigned MaxPeers = 16;
std::mutex HostMutex;
std::uint64_t HostRevision{};
std::vector<HostEntry> HostEntries;
std::atomic<bool> HostAnyWantsBuffs{};
constexpr std::uint64_t BuffSendMilliseconds = 1000;

// Host -> client buff lists built on the game thread of a player's TCP/IP host,
// sent from the UI thread (network calls must run on the app thread).
struct OutgoingBuffs final {
    D2RL::Network::PeerHandle peer{};
    std::array<std::uint8_t, Core::RemoteBuffsMaximumBytes> payload{};
    std::size_t size{};
};
std::atomic<bool> OutboxQueued{};
std::atomic<std::uint64_t> BuffListsSent{};
std::atomic<std::uint64_t> BuffListsReceived{};

// Client: whether this process runs its own game (decided per game by the
// authority probe); a joined client asks the host for its buffs.
std::atomic<bool> RemoteClient{};
std::atomic<bool> InGame{};
std::atomic<bool> PreferenceSent{};
std::atomic<std::uint64_t> LastPreferenceSentAt{};
std::atomic<std::uint64_t> LastBuffReceivedAt{};
std::atomic<HostLink> Link{HostLink::None};
std::atomic<std::uint64_t> NextConnect{};
// Diagnostics: each connect result is logged once per game, and a game that
// still has no link after StallMilliseconds says so once.
constexpr std::uint64_t StallMilliseconds = 10000;
std::atomic<std::uint32_t> LastConnectResult{~0u};
std::atomic<bool> StallReported{};
std::atomic<std::uint64_t> InGameSince{};
// Worker: one tick every TickMilliseconds queues the host scan and the client
// tick. A global std::thread still joinable at exit is std::terminate, so it is a
// pointer that Shutdown joins.
std::thread* Worker{};
std::mutex WorkerMutex;
std::condition_variable WorkerWake;
bool WorkerStopping{true};
std::atomic<bool> ScanQueued{};
std::atomic<bool> ClientTickQueued{};

std::atomic<std::uint64_t> Scans{};
[[nodiscard]] std::uint64_t NowMs() noexcept {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

void LogLine(bool warn, const char* format, ...) noexcept {
    if (Context == nullptr) return;
    char line[512]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    warn ? Context->LogWarn(line) : Context->LogInfo(line);
}

void RefreshHostFlags() noexcept {
    ++HostRevision;
    HostAnyWantsBuffs.store(!HostEntries.empty());
    Bound.store(static_cast<unsigned>(std::count_if(HostEntries.begin(), HostEntries.end(),
        [](const HostEntry& e) { return e.bound; })));
}

// The SDK only resolves peer handles in scheduled game-thread work. A pass-through
// command supplies the authoritative client id for that same plugin-owned handle.
// Never retain the request, its borrowed handle, or a native pointer.
net::ClientCommandOutcome __cdecl BindClient(const D2RL::PluginContext*, const net::ClientCommandRequest* r, void*) noexcept {
    if (!r || r->structSize < net::ClientCommandRequestRequiredSize || !r->callNext)
        return net::ClientCommandOutcome::PassThrough;
    if (r->player != D2RL::InvalidPlayerHandle
        && r->clientId && r->clientId != net::InvalidClientCommandClientId && HostAnyWantsBuffs.load()) {
        std::unique_lock lock(HostMutex, std::try_to_lock);
        if (lock) {
            for (auto& e : HostEntries)
                if (!e.bound && e.player == r->player && e.clientId != r->clientId) {
                    e.clientId = r->clientId;
                    ++HostRevision;
                }
        }
    }
    // PassThrough forwards the result only. Without callNext the SDK treats
    // this as Done, swallowing movement. Release HostMutex before dispatch.
    (void)r->callNext(r);
    return net::ClientCommandOutcome::PassThrough;
}

constexpr net::ClientCommandWrapperRegistration Movement[] = {
    {net::ClientCommandWrapperRegistrationSize, 0x01, BindClient, nullptr}, // walk
    {net::ClientCommandWrapperRegistrationSize, 0x03, BindClient, nullptr}, // run
};
std::array<net::ClientCommandWrapperHandle, std::size(Movement)> Bindings{};

void __cdecl FlushLan(const D2RL::PluginContext*, void*) noexcept {
    CallbackScope callback;
    if (!callback.active) return;
    OutboxQueued.store(false);
    if (!InGame.load() || !ReadReady.load()) return;
    std::array<OutgoingBuffs, MaxPeers> sending{};
    std::size_t count{};
    {
        std::unique_lock lock(HostMutex);
        for (auto& e : HostEntries) {
            if (!e.pending || !e.bound || count == sending.size()) continue;
            auto& out = sending[count++];
            out.peer = e.peer;
            out.size = Core::EncodeRemoteBuffs(e.snapshot, out.payload);
            e.pending = false;
            e.delivered = e.snapshot;
            e.sentAt = NowMs();
            ++HostRevision;
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto& out = sending[i];
        if (Network->sendToClient(Context, Channel, out.peer, Core::RemoteBuffsMessage,
                out.payload.data(), static_cast<std::uint32_t>(out.size)) == net::Result::Success) {
            ++BuffListsSent;
        } else {
            std::unique_lock lock(HostMutex);
            ++HostRevision;
            for (auto& e : HostEntries) if (e.peer == out.peer) e.sentAt = 0;
        }
    }
}

// As in PD2R altar_panel.cpp Holding (#3323), correlate SDK-owned items with
// native inventory on the scheduled server thread. No native pointer survives the scan.
struct Witness {
    d2r::Game* game;
    void* inventory{};
    unsigned visited{};
};

inv::IterationAction CheckOwner(const D2RL::PluginContext*, const items::ItemInfo* info, void* data) noexcept {
    auto& w = *static_cast<Witness*>(data);
    if (++w.visited > 16) return inv::IterationAction::Stop;
    if (!info || info->structSize < items::ItemInfoRequiredSize ||
        (info->container != items::ItemContainer::Equipment && info->container != items::ItemContainer::Inventory))
        return inv::IterationAction::Continue;
    auto* item = d2r::Engine<d2r::Unit* (*)(d2r::Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(
        w.game, 4, info->runtimeId);
    if (!item || d2r::At<uint32_t>(item, 0) != 4 || d2r::At<uint32_t>(item, d2r::rva::UnitIdField) != info->runtimeId)
        return inv::IterationAction::Continue;
    const auto* record = d2r::At<const uint8_t*>(item, d2r::rva::UnitData);
    if (record) w.inventory = d2r::At<void*>(record, 0xa0);
    return w.inventory ? inv::IterationAction::Stop : inv::IterationAction::Continue;
}

struct Guest {
    uint32_t client, id;
    d2r::Unit* unit;
    void* inventory;
};

void ScanLan() noexcept {
    if (!ReadReady || !InGame.load() || RemoteClient.load()) return;
    auto* game = d2r::FindHostGame().game;
    if (!game) return;
    const auto unitOf = d2r::Engine<d2r::Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
    const auto inventoryOf = d2r::Engine<void* (*)(d2r::Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory);
    std::array<Guest, MaxPeers> roster{};
    unsigned count{};
    auto* client = d2r::At<void*>(game, d2r::rva::GameClients);
    for (unsigned i = 0; client && i < roster.size(); ++i, client = d2r::At<void*>(client, d2r::rva::ClientNext)) {
        const auto id = d2r::At<uint32_t>(client, 0);
        if (!id || id == net::InvalidClientCommandClientId) continue;
        auto* unit = unitOf(client, 0);
        if (!unit || d2r::At<uint32_t>(unit, 0) != 0) continue;
        roster[count++] = {id, d2r::At<uint32_t>(unit, d2r::rva::UnitIdField), unit,
            Inventory && inventoryOf ? inventoryOf(unit, __FILE__, __LINE__) : nullptr};
    }
    // Sample a bounded copy without holding the UI/command lock across SDK
    // calls. If a subscription, move, leave or flush raced us, retry next tick.
    std::array<HostEntry, MaxPeers> entries{};
    std::uint64_t revision;
    std::size_t size;
    {
        std::lock_guard lock(HostMutex);
        revision = HostRevision;
        size = HostEntries.size();
        std::copy_n(HostEntries.begin(), size, entries.begin());
    }
    bool flush = false;
    const auto disconnected = [&](HostEntry& e) {
        e.pending = false;
        D2RL::PlayerHandle player{};
        const auto result = Network->getPeerPlayer(Context, Channel, e.peer, &player);
        if (result != net::Result::Success || !player || e.player != player)
            e = HostEntry{.peer = e.peer};
        if (result != net::Result::Success || !player)
            return result == net::Result::NotConnected || result == net::Result::StaleHandle || result == net::Result::NotFound;
        e.player = player;
        Witness w{game};
        const auto now = NowMs();
        if (!e.clientId && Inventory && now >= e.retryAt) {
            e.retryAt = now + 1000;
            using C = items::ItemContainer;
            const inv::ItemFilter filter{.structSize = inv::ItemFilterSize,
                .containerMask = items::ContainerBit(C::Inventory) | items::ContainerBit(C::Equipment)};
            if (Inventory->forEachInventoryItem(Context, player, &filter, CheckOwner, &w) != inv::Result::Success)
                return false;
        }
        if (!e.clientId && !w.inventory) return false;
        const Guest* match = nullptr;
        for (unsigned i = 0; i < count; ++i) {
            const auto& guest = roster[i];
            if (e.clientId ? guest.client != e.clientId : guest.inventory != w.inventory) continue;
            if (match || (e.bound && e.unitId != guest.id)) {
                match = nullptr;
                break;
            }
            match = &guest;
        }
        if (!match) {
            e = HostEntry{.player = player, .peer = e.peer};
            return false;
        }
        e.clientId = match->client;
        e.unitId = match->id;
        e.bound = true;
        Core::RemoteBuffList next{};
        BuffTracker::CollectRemoteBuffs(match->unit, next);
        if (!next.sampledFrame) return false;
        e.pending = !e.sentAt || now - e.sentAt >= BuffSendMilliseconds || !Core::SameSnapshot(e.delivered, next);
        e.snapshot = next;
        flush |= e.pending;
        return false;
    };
    auto end = entries.begin();
    for (std::size_t i = 0; i < size; ++i)
        if (!disconnected(entries[i])) *end++ = entries[i];
    {
        std::lock_guard lock(HostMutex);
        if (revision != HostRevision || !InGame.load()) return;
        HostEntries.assign(entries.begin(), end);
        RefreshHostFlags();
    }
    ++Scans;
    if (flush && !OutboxQueued.exchange(true)
        && Threads->runOnUiThread(Context, &FlushLan, nullptr) != D2RL::Threads::Result::Success)
        OutboxQueued.store(false);
}

void __cdecl HostScanOnGameThread(const D2RL::PluginContext*, void*) noexcept {
    CallbackScope callback;
    if (!callback.active) return;
    ScanLan();
    ScanQueued.store(false, std::memory_order_release);
}

void QueueHostScan() noexcept {
    if (!ReadReady || !HostAnyWantsBuffs.load() || !InGame.load() || RemoteClient.load() || ScanQueued.exchange(true)) return;
    if (Threads->runOnGameThread(Context, &HostScanOnGameThread, nullptr) != D2RL::Threads::Result::Success)
        ScanQueued.store(false);
}

void __cdecl OnHostMessage(
    const D2RL::PluginContext*, D2RL::Network::ChannelHandle, D2RL::Network::PeerHandle peer,
    std::uint16_t messageId, const void* data, std::uint32_t size, void*) noexcept {
    CallbackScope callback;
    if (!callback.active) return;
    bool wants{};
    if (!InGame.load() || !ReadReady || RemoteClient.load()) return;
    if (messageId != Policy::PreferenceMessage || !peer || !Policy::DecodePreference(data, size, wants)) return;
    {
        std::unique_lock lock(HostMutex);
        auto it = std::find_if(HostEntries.begin(), HostEntries.end(), [peer](const HostEntry& e){ return e.peer == peer; });
        if (!wants) {
            if (it != HostEntries.end()) HostEntries.erase(it);
        } else if (it == HostEntries.end() && HostEntries.size() < MaxPeers) {
            HostEntries.push_back(HostEntry{.peer = peer});
        }
        RefreshHostFlags();
    }
    if (wants) QueueHostScan();
}

// UI thread (network calls must run on the app thread).
void SendPreference() noexcept {
    if (Network == nullptr || Channel == D2RL::Network::InvalidChannelHandle
        || Link.load(std::memory_order_acquire) != HostLink::Connected) {
        return;
    }
    const Policy::Preference preference{.subscribe = static_cast<std::uint8_t>(RemoteClient.load())};
    const auto sent = Network->sendToHost(Context, Channel, Policy::PreferenceMessage, &preference, sizeof(preference));
    if (sent == D2RL::Network::Result::Success) {
        PreferenceSent.store(true, std::memory_order_release);
        LastPreferenceSentAt.store(NowMs(), std::memory_order_relaxed);
        return;
    }
    if (sent == D2RL::Network::Result::NotConnected) {
        Link.store(HostLink::None, std::memory_order_release);
    }
}

// UI thread.
void ConnectToHost() noexcept {
    if (Network == nullptr || Channel == D2RL::Network::InvalidChannelHandle) return;
    const auto link = Link.load(std::memory_order_acquire);
    const auto now = NowMs();
    if (link == HostLink::Connected || link == HostLink::Refused || now < NextConnect.load(std::memory_order_relaxed)) return;
    NextConnect.store(now + ConnectRetryMilliseconds, std::memory_order_relaxed);
    const auto result = Network->connectToHost(Context, Channel);
    const auto code = static_cast<std::uint32_t>(result);
    if (LastConnectResult.exchange(code, std::memory_order_relaxed) != code) {
        LogLine(false, "Buff HUD: timer channel connectToHost result=%u (link=%u).", code, static_cast<unsigned>(Link.load()));
    }
    if (!StallReported.load(std::memory_order_relaxed) && now - InGameSince.load(std::memory_order_relaxed) > StallMilliseconds) {
        StallReported.store(true, std::memory_order_relaxed);
        LogLine(true, "Buff HUD: timer channel still not connected after %llu s (link=%u, last result=%u); LAN timers unavailable.",
            static_cast<unsigned long long>(StallMilliseconds / 1000), static_cast<unsigned>(Link.load()), code);
    }
    switch (result) {
    case D2RL::Network::Result::Success:
        // A local game connects in-process, possibly before this returns.
        if (Link.load(std::memory_order_acquire) != HostLink::Connected) {
            Link.store(HostLink::Connecting, std::memory_order_release);
        }
        break;
    case D2RL::Network::Result::Incompatible:
    case D2RL::Network::Result::Unsupported:
    case D2RL::Network::Result::WrongRole:
        Link.store(HostLink::Refused, std::memory_order_release);
        LogLine(true, "Buff HUD: this game's host cannot take Buff HUD settings; LAN timers unavailable.");
        break;
    default:
        break; // Busy, Unavailable, NotConnected: not ready yet.
    }
}

void __cdecl ClientTickOnUiThread(const D2RL::PluginContext*, void*) noexcept {
    CallbackScope callback;
    if (!callback.active) return;
    ClientTickQueued.store(false, std::memory_order_release);
    if (!InGame.load(std::memory_order_acquire)) return;
    ConnectToHost();
    if (Link.load(std::memory_order_acquire) == HostLink::Connected) {
        if (!PreferenceSent.load(std::memory_order_acquire)) {
            SendPreference();
        } else if (RemoteClient.load(std::memory_order_acquire)) {
            const auto now = NowMs();
            const auto lastRx = LastBuffReceivedAt.load(std::memory_order_relaxed);
            const auto lastTx = LastPreferenceSentAt.load(std::memory_order_relaxed);
            if (now - (lastRx != 0 ? lastRx : InGameSince.load(std::memory_order_relaxed)) > 3500
                && now - lastTx > 4000) {
                SendPreference();
            }
        }
    }
}

void QueueClientTick() noexcept {
    if (!InGame.load(std::memory_order_acquire) || Threads == nullptr) return;
    if (ClientTickQueued.exchange(true, std::memory_order_acq_rel)) return;
    if (Threads->runOnUiThread(Context, &ClientTickOnUiThread, nullptr) != D2RL::Threads::Result::Success) {
        ClientTickQueued.store(false, std::memory_order_release);
    }
}

void __cdecl OnConnectionState(const D2RL::PluginContext*, const D2RL::Network::ConnectionEvent* event, void*) noexcept {
    CallbackScope callback;
    if (!callback.active) return;
    if (!D2RL::Network::HasConnectionEventField(event, D2RL::Network::ConnectionEventRequiredSize)) return;
    switch (event->state) {
    case D2RL::Network::ConnectionState::Connected:
        if (Link.exchange(HostLink::Connected, std::memory_order_acq_rel) != HostLink::Connected) {
            LogLine(false, "Buff HUD: connected to the host buff channel.");
        }
        PreferenceSent.store(false, std::memory_order_release);
        QueueClientTick();
        break;
    case D2RL::Network::ConnectionState::Connecting:
        Link.store(HostLink::Connecting, std::memory_order_release);
        break;
    case D2RL::Network::ConnectionState::Rejected:
        if (event->reason == D2RL::Network::RejectionReason::HostUnavailable) {
            Link.store(HostLink::None, std::memory_order_release);
        } else {
            Link.store(HostLink::Refused, std::memory_order_release);
            LogLine(true, "Buff HUD: the host refused the timer channel (reason=%u); LAN timers unavailable.",
                static_cast<unsigned>(event->reason));
        }
        break;
    default:
        Link.store(HostLink::None, std::memory_order_release);
        break;
    }
}

void __cdecl OnClientMessage(
    const D2RL::PluginContext*, D2RL::Network::ChannelHandle, std::uint16_t messageId, const void* data,
    std::uint32_t size, void*) noexcept {
    CallbackScope callback;
    if (!callback.active) return;
    if (!InGame.load() || messageId != Core::RemoteBuffsMessage || !RemoteClient.load(std::memory_order_acquire)) return;
    Core::RemoteBuffList buffs{};
    if (!Core::DecodeRemoteBuffs(data, size, buffs)) return;
    BuffListsReceived.fetch_add(1, std::memory_order_relaxed);
    const auto now = NowMs();
    LastBuffReceivedAt.store(now, std::memory_order_relaxed);
    BuffTracker::ApplyRemoteBuffs(buffs);
}

// Reaching the game thread is the whole answer: only a local game or a TCP/IP
// host has one, and runOnGameThread says so without queueing for a joined client.
void __cdecl AuthorityProbe(const D2RL::PluginContext*, void*) noexcept {}

void ResetClientSession() noexcept {
    PreferenceSent.store(false, std::memory_order_release);
    LastPreferenceSentAt.store(0, std::memory_order_relaxed);
    LastBuffReceivedAt.store(0, std::memory_order_relaxed);
    // Each game may have a different host; a refusal is not carried over.
    Link.store(HostLink::None, std::memory_order_release);
    NextConnect.store(0, std::memory_order_relaxed);
    LastConnectResult.store(~0u, std::memory_order_relaxed);
    StallReported.store(false, std::memory_order_relaxed);
    InGameSince.store(NowMs(), std::memory_order_relaxed);
}

void __cdecl OnGameplayEvent(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
    CallbackScope callback;
    if (!callback.active) return;
    if (!D2RL::Lifecycle::HasGameplayEventField(event, D2RL::Lifecycle::GameplayEventRequiredSize)) return;
    switch (event->kind) {
    case D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady:
        ResetClientSession();
        RemoteClient.store(Threads->runOnGameThread(Context, &AuthorityProbe, nullptr) != D2RL::Threads::Result::Success,
            std::memory_order_release);
        LogLine(false, "Buff HUD: %s.", RemoteClient.load() ? "joined someone else's game; buffs come from the host"
                                                             : "this process runs the game; buffs are read locally");
        InGame.store(true, std::memory_order_release);
        ClientTickOnUiThread(Context, nullptr);
        break;
    case D2RL::Lifecycle::GameplayEventKind::GameLeft:
        InGame.store(false, std::memory_order_release);
        ResetClientSession();
        // A local game or TCP/IP host ends with its game; its peers are gone.
        if (!DedicatedServer) {
            std::unique_lock lock(HostMutex);
            HostEntries.clear();
            ScanQueued.store(false);
            OutboxQueued.store(false);
            RefreshHostFlags();
        }
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Worker

void Tick() noexcept {
    QueueHostScan();
    QueueClientTick();
}

void StartWorker() {
    {
        std::lock_guard lock(WorkerMutex);
        WorkerStopping = false;
    }
    Worker = new std::thread([] {
        std::unique_lock lock(WorkerMutex);
        while (!WorkerWake.wait_for(lock, std::chrono::milliseconds(HostAnyWantsBuffs.load() ? 125 : TickMilliseconds), [] { return WorkerStopping; })) {
            lock.unlock();
            Tick();
            lock.lock();
        }
    });
}

void StopWorker() noexcept {
    {
        std::lock_guard lock(WorkerMutex);
        WorkerStopping = true;
    }
    WorkerWake.notify_all();
    if (Worker != nullptr && Worker->joinable()) Worker->join();
    delete Worker;
    Worker = nullptr;
}

// ---------------------------------------------------------------------------
// Console

const char* LinkName(HostLink link) noexcept {
    switch (link) {
    case HostLink::Connecting: return "connecting";
    case HostLink::Connected: return "connected";
    case HostLink::Refused: return "refused";
    default: return "none";
    }
}

void PrintStatus(const D2RL::PluginContext* context) noexcept {
    char line[192]{};
    std::snprintf(line, sizeof(line), "PD2R Buff HUD | %s | link=%s bound=%u scans=%llu sent=%llu received=%llu | aura off",
        RemoteClient.load() ? "guest" : "host/local", LinkName(Link.load()), Bound.load(),
        static_cast<unsigned long long>(Scans.load()), static_cast<unsigned long long>(BuffListsSent.load()),
        static_cast<unsigned long long>(BuffListsReceived.load()));
    context->WriteConsoleMessage(line);
}

D2RL::ConsoleCommandResult __cdecl AuraCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept {
    if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
    std::string_view args = command->args != nullptr ? std::string_view(command->args, command->argsLength) : std::string_view{};
    while (!args.empty() && (args.front() == ' ' || args.front() == '\t')) args.remove_prefix(1);
    while (!args.empty() && (args.back() == ' ' || args.back() == '\t' || args.back() == '\r' || args.back() == '\n')) args.remove_suffix(1);
    if (args.empty() || args == "status") {
        PrintStatus(command->plugin);
        return D2RL::ConsoleCommandResult::Handled;
    }
    command->plugin->WriteConsoleMessage("Usage: buff-blood-aura status");
    return D2RL::ConsoleCommandResult::InvalidArguments;
}

[[nodiscard]] bool RegisterLifecycle() noexcept {
    const std::array kinds{
        D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
        D2RL::Lifecycle::GameplayEventKind::GameLeft,
    };
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const D2RL::Lifecycle::GameplayEventListener listener{
            .structSize = D2RL::Lifecycle::GameplayEventListenerSize,
            .flags = 0,
            .kind = kinds[i],
            .reserved = 0,
            .callback = &OnGameplayEvent,
            .userData = nullptr,
        };
        if (Lifecycle->registerGameplayEventListener(Context, &listener, &GameplayListeners[i])
            != D2RL::Lifecycle::Result::Success) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool RegisterChannel() noexcept {
    if (Context->QueryService(&Network) != D2RL::ServiceQueryResult::Success
        || !D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceRequiredSize)) {
        Network = nullptr;
        LogLine(true, "Buff HUD: the network service is unavailable; LAN timers unavailable.");
        return false;
    }
    const D2RL::Network::ChannelRegistration registration{
        .structSize = D2RL::Network::ChannelRegistrationSize,
        .localChannelId = Policy::ChannelId,
        .compatibilityToken = Policy::CompatibilityToken,
        .hostMessage = &OnHostMessage,
        .clientMessage = &OnClientMessage,
        .connectionState = &OnConnectionState,
    };
    const auto result = Network->registerChannel(Context, &registration, &Channel);
    if (result != D2RL::Network::Result::Success) {
        Channel = D2RL::Network::InvalidChannelHandle;
        LogLine(true, "Buff HUD: the timer channel was rejected (result=%u); LAN timers unavailable.",
            static_cast<unsigned>(result));
        return false;
    }
    return true;
}

} // namespace

bool LocalAuraOff() noexcept { return false; }
bool CanToggle() noexcept { return false; }
bool LocalPlayerInAura() noexcept { return false; }
bool Toggle() noexcept { return false; }

void Initialize(const D2RL::PluginContext* context) noexcept {
    Shutdown();
    if (context == nullptr) return;
    try {
        Context = context;
        int argc{};
        auto args = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!args) return;
        DedicatedServer = std::any_of(args, args + argc, [](auto arg) { return !_wcsicmp(arg, L"-d2rds"); });
        LocalFree(args);
        if (context->QueryService(&Threads) != D2RL::ServiceQueryResult::Success
            || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRequiredSize)
            || context->QueryService(&Lifecycle) != D2RL::ServiceQueryResult::Success
            || !D2RL::HasLifecycleServiceField(Lifecycle, D2RL::LifecycleServiceRequiredSize)) {
            LogLine(true, "Buff HUD: thread/lifecycle services unavailable; LAN timers unavailable.");
            Threads = nullptr;
            Lifecycle = nullptr;
            return;
        }
        if (DedicatedServer || !Policy::VerifiedBuild(context->buildVersion)) return;
        HostEntries.reserve(MaxPeers);
        if (!RegisterChannel()) return;
        {
            std::lock_guard lock(CallbackMutex);
            AcceptCallbacks = true;
        }
        if (!RegisterLifecycle()) {
            LogLine(true, "Buff HUD: could not listen for game start; LAN timers unavailable.");
            Shutdown();
            return;
        }
        if (!context->RegisterConsoleCommand("buff-blood-aura", &AuraCommand,
                "Show read-only LAN buff counters (status).")) {
            context->LogWarn("Buff HUD: console command 'buff-blood-aura' could not be registered.");
        }
        if (d2r::sig::GameKey.state == sigscan::State::Ok && d2r::sig::GameById.state == sigscan::State::Ok
            && d2r::sig::ClientUnit.state == sigscan::State::Ok && Network->getPeerPlayer) {
            if (d2r::sig::FindUnit.state == sigscan::State::Ok && d2r::sig::UnitInventory.state == sigscan::State::Ok
                && context->QueryService(&Inventory) == D2RL::ServiceQueryResult::Success
                && D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceRequiredSize)
                && Inventory->forEachInventoryItem) ReadReady = true;
            else Inventory = nullptr;
            if (D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceUnwrapClientCommandFieldEnd)
                && Network->wrapClientCommand && Network->unwrapClientCommand) {
                for (unsigned i = 0; i < Bindings.size(); ++i) {
                    if (Network->wrapClientCommand(context, &Movement[i], &Bindings[i]) == net::Result::Success) ReadReady = true;
                }
            }
        }
        StartWorker();
        LogLine(!ReadReady, "PD2R Buff HUD: read-only roster %s, inventory %s, aura relay off.",
            ReadReady ? "ready" : "off", Inventory ? "ready" : "off");
    } catch (...) {
        LogLine(true, "Buff HUD: LAN tracking failed to start.");
        Shutdown();
    }
}

void Shutdown() noexcept {
    {
        std::lock_guard lock(CallbackMutex);
        AcceptCallbacks = false;
    }
    InGame.store(false);
    ReadReady.store(false);
    StopWorker();
    {
        std::unique_lock lock(CallbackMutex);
        Drained.wait(lock, [] { return ActiveCallbacks == 0; });
    }
    if (Lifecycle && Lifecycle->unregisterGameplayEventListener) {
        for (auto handle : GameplayListeners)
            if (handle) Lifecycle->unregisterGameplayEventListener(Context, handle);
    }
    for (auto& handle : Bindings) {
        if (handle && Network) Network->unwrapClientCommand(Context, handle);
        handle = {};
    }
    if (Context != nullptr && Network != nullptr && Channel != D2RL::Network::InvalidChannelHandle) {
        (void)Network->unregisterChannel(Context, Channel);
    }
    Inventory = nullptr;
    {
        std::unique_lock lock(HostMutex);
        HostEntries.clear();
        RefreshHostFlags();
    }
    OutboxQueued.store(false);
    RemoteClient.store(false);
    ResetClientSession();
    InGame.store(false);
    ScanQueued.store(false);
    ClientTickQueued.store(false);
    Channel = D2RL::Network::InvalidChannelHandle;
    GameplayListeners = {};
    Network = nullptr;
    Threads = nullptr;
    Lifecycle = nullptr;
    Context = nullptr;
}

} // namespace BuffPanel::Systems::BloodAura
