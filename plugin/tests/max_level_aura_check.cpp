// Drive the production callbacks with a host roster and a deferred SDK queue (#2137).
#include "../core-events/max_level_aura.cpp"

#include <array>
#include <cstdlib>
#include <deque>

namespace {
using namespace d2r::rva;
using namespace D2RL::Threads;
using Kind = D2RL::Lifecycle::GameplayEventKind;
void Check(bool ok) { if (!ok) std::abort(); }
template <typename Fn> void Bind(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}
template <typename T> void Put(uint8_t* p, int offset, T value) {
	std::memcpy(p + offset, &value, sizeof(value));
}
struct Player {
	int level = 99;
	bool dead = false, aura = false;
	int writes = 0;
};
std::array<uint8_t, GameClients + 8> game {};
std::array<uint8_t, TablesStateCount + 8> tables {};
std::array<uint8_t, ClientNext + 8> host {}, guest {};
Player local, remote;
auto Key(uint16_t id) noexcept -> uint64_t { return id == 1 ? 1 : 0; }
auto Find(uint64_t) noexcept -> Game* { return reinterpret_cast<Game*>(game.data()); }
auto Tables(uint32_t) noexcept -> const uint8_t* { return tables.data(); }
auto PlayerUnit(void* client, int32_t) noexcept -> Unit* {
	Check(At<int32_t>(client, ClientState) == ClientInGame);
	return reinterpret_cast<Unit*>(client == host.data() ? &local : &remote);
}
auto Get(Unit* unit) noexcept -> Player& { return *reinterpret_cast<Player*>(unit); }
auto Dead(Unit* unit) noexcept -> int32_t { return Get(unit).dead; }
auto Level(Unit* unit, int32_t stat, int32_t) noexcept -> int32_t {
	Check(stat == 12);
	return Get(unit).level;
}
auto Has(Unit* unit, int32_t state) noexcept -> int32_t {
	Check(state == 256);
	return Get(unit).aura;
}
void Set(Unit* unit, int32_t state, int32_t on) noexcept {
	Check(!Has(unit, state) && on == 1 && !Get(unit).dead && Get(unit).level == 99);
	Get(unit).aura = true;
}
void Gfx(Unit* unit, int32_t state, int32_t on) noexcept {
	Check(Has(unit, state) && on == 1);
	++Get(unit).writes;
}
std::deque<std::pair<Callback, void*>> pending;
auto Enqueue(const D2RL::PluginContext*, Callback callback, void* data) noexcept -> Result {
	pending.emplace_back(callback, data);
	return Result::Success;
}
Result queueResult = Result::Success;
auto Schedule(const D2RL::PluginContext* context, Callback callback, void* data) noexcept -> Result {
	return queueResult == Result::Success ? Enqueue(context, callback, data) : queueResult;
}
void Tick() {
	Check(!pending.empty());
	auto [callback, data] = pending.front();
	pending.pop_front();
	callback(nullptr, data);
}
void Event(Kind kind) {
	const D2RL::Lifecycle::GameplayEvent event {.kind = kind};
	OnEvent(nullptr, &event, nullptr);
}
}

int main() {
	const D2RL::ThreadService threads {.runOnUiThread = Enqueue, .runOnGameThread = Schedule};
	g_threads = &threads;
	Bind(d2r::sig::GameKey, Key); Bind(d2r::sig::GameById, Find); Bind(d2r::sig::DataTables, Tables);
	Bind(d2r::sig::ClientUnit, PlayerUnit); Bind(d2r::sig::UnitDead, Dead); Bind(d2r::sig::UnitStat, Level);
	Bind(d2r::sig::UnitHasState, Has); Bind(d2r::sig::SetStateBit, Set); Bind(d2r::sig::SetStateGfxFlag, Gfx);
	Put(game.data(), GameIdField, uint16_t {1});
	Put(game.data(), GameClients, host.data());
	Put(host.data(), ClientState, ClientInGame);
	Put(tables.data(), TablesStateCount, uint64_t {257});
	Event(Kind::LocalPlayerReady);
	Tick();
	Check(local.writes == 1);
	Put(host.data(), ClientNext, guest.data());
	Tick();
	Check(!remote.aura);
	Put(guest.data(), ClientState, ClientInGame);
	Tick();
	Tick();
	Check(remote.writes == 1 && local.writes == 1);
	remote.aura = false;
	remote.dead = true;
	Tick();
	Check(!remote.aura);
	remote.dead = false;
	Tick();
	Check(remote.writes == 2 && local.writes == 1);
	remote = {98};
	Tick();
	Check(!remote.aura);
	remote.level = 99;
	Event(Kind::GameLeft);
	Tick();
	Check(!remote.aura && pending.empty());
	queueResult = Result::Unavailable;
	Event(Kind::LocalPlayerReady);
	Check(pending.empty());
	queueResult = Result::Busy;
	Event(Kind::LocalPlayerReady);
	Event(Kind::GameLeft);
	queueResult = Result::Success;
	Tick();
	Check(pending.empty());
	Event(Kind::LocalPlayerReady);
	queueResult = Result::Busy;
	Event(Kind::LocalPlayerReady);
	queueResult = Result::Success;
	Tick();
	Tick();
	Tick();
	Check(remote.writes == 1 && pending.size() == 1);
}
