#include "systems/blood_aura/blood_aura.cpp"
#include "systems/buff_tracker/loose_buff_hud.hpp"
#include "systems/buff_tracker/timer_metadata.hpp"
#include <cassert>
#include "off_switch.h"
#include <iostream>
#include <future>
#ifdef NDEBUG
#error Assertions required
#endif
using namespace BuffPanel;
using namespace BuffPanel::Systems;
using namespace BuffPanel::Systems::BloodAura;
alignas(8) unsigned char game[0x200], clients[3][0x640], units[3][0x100];
char names[3][16] = {"Local", "Alpha", "Beta"};
uint32_t frame = 100, deadline = 125;
unsigned queued, sent[4], rosterSteps;
bool online = true, fail = false, hasItems = true;
unsigned checks = 0;
alignas(8) unsigned char item[3][0x100], record[3][0x100];
Core::RemoteBuffList received[4];
void BuffPanel::Systems::BuffTracker::CollectRemoteBuffs(void *u, Core::RemoteBuffList &list) noexcept {
    list.sampledFrame = frame;
    if (u == units[1] && deadline > frame)
        list.buffs[list.count++] = {233, 54, int(deadline - frame), 0};
    if (u == units[2])
        list.buffs[list.count++] = {14, 68, 10, 12};
}
template <class T> T &Field(void *p, int off) { return *reinterpret_cast<T *>(static_cast<char *>(p) + off); }

// Exercise the registrations passed to the SDK. Its PassThrough outcome only
// preserves a lower layer's result if that layer actually ran.
void CheckMovement(uint32_t client, D2RL::PlayerHandle player, bool busy = false) {
    static_assert(std::size(Movement) == 2 && Movement[0].opcode == 1 && Movement[1].opcode == 3);
    struct Dispatch {
        const net::ClientCommandRequest *request;
        bool busy;
        unsigned calls{};
        int64_t result{};
    };
    static thread_local Dispatch *current;
    for (const auto &registration : Movement) {
        const uint8_t bytes[] = {static_cast<uint8_t>(registration.opcode), 1, 0, 2, 0};
        net::ClientCommandRequest req{};
        req.structSize = net::ClientCommandRequestRequiredSize;
        req.opcode = registration.opcode;
        req.bytes = bytes;
        req.size = sizeof(bytes);
        req.clientId = client;
        req.player = player;
        req.callNextToken = 42;
        req.callNext = [](const net::ClientCommandRequest *r) noexcept -> int64_t {
            assert(current && current->request == r && r->callNextToken == 42);
            assert(++current->calls == 1);
            if (!current->busy) {
                // Probe from another thread so a regression never recursively locks a mutex.
                const auto unlocked = std::async(std::launch::async, [] {
                    std::unique_lock lock(HostMutex, std::try_to_lock);
                    return lock.owns_lock();
                }).get();
                assert(unlocked);
            }
            return current->result = 4; // SDK native movement retry
        };
        Dispatch dispatch{&req, busy};
        current = &dispatch;
        const auto outcome = registration.callback(nullptr, &req, registration.userData);
        current = nullptr;
        assert(dispatch.calls == 1 && outcome == net::ClientCommandOutcome::PassThrough && dispatch.result == 4);
    }
}

int main() {
    assert(Policy::VerifiedBuild("3.4.0") && !Policy::VerifiedBuild(nullptr));
    for (auto x : {"", "3.4", "3.4.foo", "3.3.0", "3.4.1", "3.40", "3.4.0-beta"})
        assert(!Policy::VerifiedBuild(x));
    assert(!CanToggle() && !Toggle() && !LocalAuraOff());
    off_switch::Read(L"buffhud\\tests\\fixture.toml");
    assert(off_switch::Off("image"));
    std::cout << "PASS exact version, unsupported builds, off switch, no aura toggle\n";
    namespace B = BuffTracker::LooseBuffHud;
    std::vector<B::CatalogEntry> cat;
    std::string err;
    if (!B::LoadCatalogFromExcelDirectory("../files/data/global/excel", cat, err)) {
        std::cerr << err;
        return 1;
    }
    assert(std::any_of(cat.begin(), cat.end(),
                       [](auto &e) { return e.stateId == 233 && e.sourceSkillId == 54 && !e.isResource; }));
    assert(std::any_of(cat.begin(), cat.end(),
                       [](auto &e) { return e.stateId == 16 && e.sourceSkillId == 52 && !e.isResource; }));  // Enchant (#3752)
    std::cout << "PD2R catalog: " << cat.size() << " entries, Teleport 233/54 OK\n";
    uint32_t skill{}, expiry{};
    assert(BuffTracker::Internal::ResolveTimer({2, 233, 125.f, 54}, 233, 54, 100, skill, expiry) && expiry == 125);
    // The shrines and potions no skill makes (#3780): each has a skill for its icon and a name of its own, and its timer counts
    for (const std::uint32_t state : {128u, 129u, 130u, 131u, 132u, 133u, 134u, 135u, 136u, 137u, 178u, 179u, 180u}) {
        const auto entry = std::find_if(cat.begin(), cat.end(), [&](auto &e) { return e.stateId == state; });
        assert(entry != cat.end() && !entry->isResource && entry->sourceSkillId > 0 && B::StateNameKey(state) != nullptr);
        uint32_t icon{}, end{};
        assert(BuffTracker::Internal::ResolveTimer({2, state, 125.f, 0}, state, static_cast<uint32_t>(entry->sourceSkillId), 100, icon, end) && end == 125);
    }
    assert(B::StateNameKey(233) == nullptr);
    using namespace d2r;
    auto bind = [](auto &entry, auto fn) {
        entry.state = sigscan::State::Ok;
        entry.address = reinterpret_cast<uint64_t>(fn);
    };
    bind(
        sig::GameKey, +[](uint16_t i) noexcept -> uint64_t { return i == 1; });
    bind(
        sig::GameById, +[](uint64_t) noexcept -> Game * { return reinterpret_cast<Game *>(game); });
    bind(
        sig::ClientUnit, +[](void *c, int32_t) noexcept -> Unit * {
            ++rosterSteps;
            return reinterpret_cast<Unit *>(Field<void *>(c, 16));
        });
    Field<uint16_t>(game, rva::GameIdField) = 1;
    Field<void *>(game, rva::GameClients) = clients[0];
    for (unsigned i = 0; i < 3; ++i) {
        Field<uint32_t>(clients[i], 0) = i;
        Field<void *>(clients[i], 16) = units[i];
        Field<void *>(clients[i], rva::ClientNext) = i == 2 ? nullptr : clients[i + 1];
        Field<uint32_t>(units[i], 8) = 10 + i;
        Field<char *>(units[i], 16) = names[i];
    }
    bind(
        sig::UnitInventory, +[](Unit *u, const char *, int32_t) noexcept -> void * { return u; });
    bind(
        sig::FindUnit, +[](Game *, int32_t type, uint32_t id) noexcept -> Unit * {
            return type == 4 && id >= 40 && id < 43 ? reinterpret_cast<Unit *>(item[id - 40]) : nullptr;
        });
    for (unsigned i = 0; i < 3; ++i) {
        Field<uint32_t>(item[i], 0) = 4;
        Field<uint32_t>(item[i], rva::UnitIdField) = 40 + i;
        Field<void *>(item[i], rva::UnitData) = record[i];
        Field<void *>(record[i], 0xa0) = units[i];
    }
    D2RL::InventoryService inventory{};
    inventory.forEachInventoryItem = [](auto *ctx, D2RL::PlayerHandle h, const inv::ItemFilter *f, inv::ItemCallback cb,
                                        void *data) noexcept {
        using C = items::ItemContainer;
        assert(f->containerMask == (items::ContainerBit(C::Inventory) | items::ContainerBit(C::Equipment)));
        assert(HostMutex.try_lock());
        HostMutex.unlock();
        ++checks;
        if (hasItems) {
            items::ItemInfo info{};
            info.structSize = sizeof(info);
            info.runtimeId = h == 103 ? 40 : static_cast<uint32_t>(h - 60);
            info.container = h == 101 ? C::Inventory : C::Equipment;
            cb(ctx, &info, data);
        }
        return inv::Result::Success;
    };
    Inventory = &inventory;
    D2RL::NetworkService n{};
    D2RL::ThreadService t{};
    n.getPeerPlayer = [](auto *, auto, auto peer, auto *out) noexcept {
        *out = 100 + peer;
        return online ? net::Result::Success : net::Result::NotConnected;
    };
    n.sendToClient = [](auto *, auto ch, auto peer, auto msg, const void *bytes, uint32_t size) noexcept {
        assert(ch == 9 && msg == 2 && peer > 0 && peer <= 2);
        if (fail)
            return net::Result::RateLimited;
        assert(Core::DecodeRemoteBuffs(bytes, size, received[peer]));
        ++sent[peer];
        return net::Result::Success;
    };
    t.runOnUiThread = [](auto *, D2RL::Threads::Callback, void *) noexcept {
        ++queued;
        return D2RL::Threads::Result::Success;
    };
    t.runOnGameThread = [](auto *, D2RL::Threads::Callback cb, void *) noexcept {
        cb(nullptr, nullptr);
        return D2RL::Threads::Result::Success;
    };
    Threads = &t;
    AcceptCallbacks = true;
    Network = &n;
    Channel = 9;
    ReadReady = true;
    InGame = true;
    n.sendToHost = [](auto *, auto ch, auto msg, const void *bytes, uint32_t size) noexcept {
        bool wants{};
        assert(ch == 9 && msg == 1 && size == 2 && Policy::DecodePreference(bytes, size, wants) && wants);
        return net::Result::Success;
    };
    RemoteClient = true;
    Link = HostLink::Connected;
    SendPreference();
    assert(PreferenceSent);
    RemoteClient = false;
    auto subscribe = [](unsigned i) {
        Policy::Preference pref{.subscribe = 1};
        OnHostMessage(nullptr, 9, i, 1, &pref, sizeof(pref), nullptr);
    };
    CheckMovement(1, 101); // no subscribers
    unsigned char legacy[24]{1, 1, 1};
    OnHostMessage(nullptr, 9, 1, 1, legacy, sizeof(legacy), nullptr);
    assert(HostEntries.empty());
    // Third peer has a host item, which is excluded.
    subscribe(1);
    subscribe(2);
    subscribe(3);
    assert(Bound == 2 && checks >= 3);
    CheckMovement(1, 101); // already bound
    CheckMovement(2, 999); // no matching peer
    CheckMovement(0, 103);
    CheckMovement(net::InvalidClientCommandClientId, 103);
    CheckMovement(3, D2RL::InvalidPlayerHandle);
    assert(!HostEntries[2].clientId);
    std::cout << "PASS both idle, inventory/equipment, host excluded, legacy claims rejected\n";
    ScanLan();
    assert(queued == 1);
    frame = 103;
    ScanLan();
    assert(queued == 1);
    FlushLan(nullptr, nullptr);
    assert(sent[1] == 1 && sent[2] == 1 && !sent[3]);
    assert(received[1].buffs[0].value == 22 && received[2].buffs[0].maximum == 12);
    frame = 106;
    ScanLan();
    assert(queued == 1);
    deadline = 131;
    ScanLan();
    assert(queued == 2);
    FlushLan(nullptr, nullptr);
    assert(sent[1] == 2 && sent[2] == 1 && received[1].buffs[0].value == 25);
    assert(Core::SameDeadline(125, 127) && !Core::SameDeadline(125, 131));
    deadline = 0;
    ScanLan();
    fail = true;
    FlushLan(nullptr, nullptr);
    fail = false;
    ScanLan();
    FlushLan(nullptr, nullptr);
    assert(sent[1] == 3 && !received[1].count);
    HostEntries[1].sentAt -= 1001;
    ScanLan();
    FlushLan(nullptr, nullptr);
    assert(sent[2] == 2);
    // Changed native unit under the same client id must unbind before sending.
    Field<uint32_t>(units[2], 8) = 22;
    hasItems = false;
    ScanLan();
    assert(Bound == 1);
    Field<uint32_t>(units[2], 8) = 12;
    ScanLan();
    assert(Bound == 1);
    {
        std::unique_lock lock(HostMutex);
        std::thread attempt([] { CheckMovement(2, 102, true); });
        attempt.join();
        assert(!HostEntries[1].clientId);
    }
    CheckMovement(2, 102); // empty guest, including the native retry
    CheckMovement(2, 102);
    assert(HostEntries[1].clientId == 2);
    ScanLan();
    assert(Bound == 2);
    FlushLan(nullptr, nullptr);
    assert(sent[2] == 3 && received[2].buffs[0].maximum == 12);
    std::cout << "PASS stale unit invalidation, nonblocking contention, no-item movement fallback\n";
    Field<void *>(clients[2], rva::ClientNext) = clients[1];
    rosterSteps = 0;
    ScanLan();
    assert(rosterSteps == 15 /* first node is the host */);
    assert(!Bound);
    online = false;
    ScanLan();
    assert(HostEntries.empty() && !HostAnyWantsBuffs.load());
    online = true;
    for (unsigned i = 1; i <= 20; ++i)
        subscribe(i);
    assert(HostEntries.size() == MaxPeers);
    // Hold a real flush in the SDK while unload shuts admission. The loader
    // drops queued callbacks, but a send in progress must retain its channel.
    static std::promise<void> sending, resume;
    n.sendToClient = [](auto *, auto, auto, auto, const void *, uint32_t) noexcept {
        sending.set_value();
        resume.get_future().wait();
        assert(Network && Channel == 9);
        return net::Result::Success;
    };
    HostEntries[0].bound = HostEntries[0].pending = true;
    std::thread flush([] { FlushLan(nullptr, nullptr); });
    using namespace std::chrono_literals;
    assert(sending.get_future().wait_for(5s) == std::future_status::ready);
    auto unload = std::async(std::launch::async, Shutdown);
    const auto timeout = std::chrono::steady_clock::now() + 5s;
    while (ReadReady && std::chrono::steady_clock::now() < timeout) std::this_thread::yield();
    assert(!ReadReady && unload.wait_for(10ms) == std::future_status::timeout);
    resume.set_value();
    flush.join();
    assert(unload.wait_for(5s) == std::future_status::ready);
    unload.get();
    assert(!Network && !Threads);
    FlushLan(nullptr, nullptr);
    ClientTickOnUiThread(nullptr, nullptr);
    HostScanOnGameThread(nullptr, nullptr);
    assert(!ReadReady && HostEntries.empty());
    std::cout << "PASS isolation, spoof, queue coalescing, refresh, drift, removal, retry, heartbeat, cyclic roster, "
                 "disconnect\n";
}
void BuffPanel::Systems::BuffTracker::ApplyRemoteBuffs(const Core::RemoteBuffList &) noexcept { std::abort(); }
