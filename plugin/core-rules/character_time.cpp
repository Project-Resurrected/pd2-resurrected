#include "character_time.h"

#include "host_game.h"
#include "chat_line.h"
#include "account_appearance.h"
#include "cosmetic_aura.h"
#include "cosmetics/chat_rows.h"
#include "cosmetics/choices.h"
#include "cosmetics/chronicle.h"
#include "cosmetics/tab.h"
#include "cosmetics/portal.h"
#include "lan_progress.h"
#include "log.h"
#include "socket_rules.h"
#include "chat_commands.h"

#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/plugin_communication.h>

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>

namespace pd2::playtime {
namespace {

using namespace std::chrono;
using namespace std::chrono_literals;
// The time the PC is awake: steady_clock also counts sleep and hibernation, so a game left open overnight on a sleeping PC
// added the whole night to the played time (#3826)
struct Clock {
	using duration = std::chrono::duration<int64_t, std::ratio<1, 10'000'000>>;
	using rep = duration::rep;
	using period = duration::period;
	using time_point = std::chrono::time_point<Clock>;
	static constexpr bool is_steady = true;
	static auto now() noexcept -> time_point {
		ULONGLONG ticks = 0;
		QueryUnbiasedInterruptTime(&ticks);
		return time_point(duration(static_cast<int64_t>(ticks)));
	}
};
namespace store = persistence;
constexpr auto Counter = store::LanCounter::PlaytimeSeconds;

struct Actor {
	store::LanWrite write;
	store::ProgressSession admittedSession;
	Clock::time_point settled;
	Clock::time_point started;
	Clock::time_point lastSeen;
	uint32_t nextEvent;
};
struct Local {
	d2r::Game* game;
	uint32_t unit;
	store::HomeIdentity identity;
	store::ProgressSession session;
	int64_t created;
	store::ProgressMode mode;
};

std::mutex g_lock;
Local g_local {};
CosmeticChoices g_choices;
uint64_t g_cosmeticRevision = 0;
Clock::time_point g_nextCosmeticRead {};
unsigned g_displayRetries = 0;
int g_sentPortal = -1;  // the last effective request, independent of the stored preference
uint64_t g_rightsSeen = 0;  // appearance::Revision at the last cosmetic read: a new account snapshot reads again
std::array<Actor, 16> g_actors {};
std::array<Actor, 64> g_finalTime {};
bool g_finalOverflow = false;
std::jthread g_clock;
bool g_enabled = false;
bool g_ready = false;
bool g_sampleQueued = false;
store::HomeIdentity g_replica {};
store::ProgressMode g_replicaMode {};
int64_t g_replicaCreated = 0;
uint32_t g_readyUnit = 0xffffffffu;
char g_replicaName[sethome::NameBytes] {};
char g_replicaNonce[17] {};
lan::TimeBinding g_replicaBinding {};

auto SameActor(const Actor& actor, const store::LanWrite& live) noexcept -> bool {
	return actor.admittedSession == live.session && actor.write.identity.View().account == live.identity.View().account &&
	       actor.write.identity.View().character == live.identity.View().character;
}

auto Save(Actor& actor, Clock::time_point now, bool settle = false) noexcept -> bool {
	const auto elapsed = duration_cast<seconds>(now - actor.settled);
	if (elapsed < (settle ? 1s : 15s) && !actor.write.createdUnixSeconds) return true;
	auto write = actor.write;
	write.counter = Counter;
	write.eventId = actor.nextEvent;
	write.amount = static_cast<uint32_t>(elapsed.count());
	if (!store::QueueLanWrite(write, settle)) return false;
	++actor.nextEvent;
	actor.settled += elapsed;
	actor.write.createdUnixSeconds.reset();
	return true;
}

void Finish(Actor& actor) noexcept {
	if (Save(actor, actor.lastSeen, true)) return;
	const auto slot = std::find_if(g_finalTime.begin(), g_finalTime.end(), [](const auto& item) {
		return item.write.session == store::ProgressSession{};
	});
	if (slot != g_finalTime.end()) {
		*slot = actor;
	} else {
		g_finalOverflow = true;
	}
}

auto DrainFinalTime() noexcept -> bool {
	std::lock_guard lock(g_lock);
	bool pending = false;
	for (auto& actor : g_finalTime) {
		if (actor.write.session == store::ProgressSession{}) continue;
		if (Save(actor, actor.lastSeen, true)) actor = {};
		else pending = true;
	}
	return pending;
}

auto WakeOpener(d2r::Game* game, d2r::Unit* unit) noexcept -> bool {
	if (!game || !unit || d2r::sig::ClientUnit.state != sigscan::State::Ok) return false;
	const auto getUnit = d2r::Engine<d2r::Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	auto* client = d2r::At<void*>(game, d2r::rva::GameClients);
	for (int i = 0; client && i < 16; ++i, client = d2r::At<void*>(client, d2r::rva::ClientNext)) {
		if (getUnit(client, 0) != unit) continue;
		const auto id = d2r::At<uint32_t>(client, 0);
		if (id) return lan::GuestPortal(game, unit, id) == store::PortalChoice::Wake;
		std::lock_guard lock(g_lock);
		return g_enabled && g_ready && g_local.game == game && g_local.unit == d2r::At<uint32_t>(unit, d2r::rva::UnitIdField) &&
		       g_choices.LocalPortal(std::time(nullptr)) == store::PortalChoice::Wake;
	}
	return false;
}

void Sample(const D2RL::PluginContext*, void*) noexcept {
	{
		std::lock_guard lock(g_lock);
		g_sampleQueued = false;
	}
	if (d2r::sig::ClientUnit.state != sigscan::State::Ok || d2r::sig::GameKey.state != sigscan::State::Ok ||
	    d2r::sig::GameById.state != sigscan::State::Ok) return;
	const auto getUnit = d2r::Engine<d2r::Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	const auto now = Clock::now();
	d2r::Game* localGame;
	{
		std::lock_guard lock(g_lock);
		localGame = g_local.game;
	}
	bool localLive = false;
	std::array<store::LanWrite, 16> live {};
	std::array<d2r::Game*, 16> games {};
	std::array<void*, 16> nativeClients {};
	std::array<d2r::Unit*, 16> portalOwners {};
	std::array<int, 16> portalChoices {};
	size_t count = 0;
	d2r::ForEachHostGame([&](const d2r::HostGame& host) noexcept {
		auto* const game = host.game;
		localLive |= game == localGame;
		// shortcut: a visit shorter than this 250 ms sample can go unseen; a server level-change hook would close it.
		lan::SeeUberArenas(game);
		auto* client = d2r::At<void*>(game, d2r::rva::GameClients);
		for (unsigned i = 0; client && i < 16 && count < live.size(); ++i, client = d2r::At<void*>(client, d2r::rva::ClientNext)) {
			auto* unit = getUnit(client, 0);
			if (!unit || d2r::At<uint32_t>(unit, 0) != 0) continue;
			const auto unitId = d2r::At<uint32_t>(unit, d2r::rva::UnitIdField);
			auto& write = live[count];
			if (d2r::At<uint32_t>(client, 0) == 0) {
				if (!ResolveLocalProgress(game, unitId, write)) continue;
			} else if (!lan::ResolveProgressActor(game, unitId, write)) {
				continue;
			}
			int selected = -1;
			bool genesis = false, angelic = false, wings = false;
			int portalChoice = -1;
			if (write.guest) {
				const auto clientId = d2r::At<uint32_t>(client, 0);
				selected = lan::GuestAura(game, unit, clientId, genesis, angelic, wings);
				portalChoice = lan::GuestPortal(game, unit, clientId);
			} else {
				std::lock_guard lock(g_lock);
				if (g_local.session == write.session) {
					// The cached choice stays; whether an account look shows follows the account's rights now (#3540).
					const auto sampleTime = std::time(nullptr);
					selected = g_choices.aura;
					genesis = g_choices.footsteps == store::FootstepsChoice::Genesis &&
					          pd2::appearance::Owns(pd2::appearance::GenesisFootsteps, sampleTime);
					angelic = g_choices.footsteps == store::FootstepsChoice::Angelic &&
					          pd2::appearance::Owns(pd2::appearance::AngelicFootprints, sampleTime);
					wings = g_choices.Wings(sampleTime);
					portalChoice = g_choices.LocalPortal(sampleTime);
				}
			}
			if (d2r::At<int>(client, d2r::rva::ClientState) == d2r::rva::ClientInGame) {
				if (selected >= 0) aura::Apply(game, unit, selected, genesis, angelic, wings);
				portalOwners[count] = unit;
				portalChoices[count] = portalChoice;
			}
			games[count] = game;
			nativeClients[count++] = client;
		}
	});
	std::lock_guard lock(g_lock);
	if (!g_enabled || !g_ready || !localLive || g_local.game != localGame) return;
	for (auto& actor : g_actors) {
		if (actor.write.session == store::ProgressSession{}) continue;
		const auto end = live.begin() + count;
		const auto current = std::find_if(live.begin(), end, [&](const auto& write) { return SameActor(actor, write); });
		if (current == end) {
			if (Save(actor, actor.lastSeen, true)) actor = {};
		} else {
			const auto index = static_cast<size_t>(current - live.begin());
			if (portalOwners[index]) portal::Apply(games[index], portalOwners[index], portalChoices[index]);
			actor.lastSeen = now;
			Save(actor, now);
			*current = {};
		}
	}
	auto actor = g_actors.begin();
	for (size_t i = 0; i < count; ++i) {
		auto& write = live[i];
		if (write.session == store::ProgressSession{}) continue;
		actor = std::find_if(actor, g_actors.end(), [](const auto& item) {
			return item.write.session == store::ProgressSession{};
		});
		if (actor == g_actors.end()) break;
		const auto admission = write.session;
		// A returning unit opens another stream, so its earlier queued checkpoints keep their IDs.
		if (BCryptGenRandom(nullptr, write.session.data(), static_cast<ULONG>(write.session.size()),
		                    BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) continue;
		if (!write.guest) write.createdUnixSeconds = g_local.created;
		*actor = {write, admission, now, now, now, 0};
		if (write.guest) NotifyGuestTimeBinding(nativeClients[i], false);
		Save(*actor, now);
		++actor;
	}
}

// Read the cosmetic choices off the game thread until a read succeeds, then replay a guest's display.
void LoadCosmetics(const D2RL::PluginContext* context) noexcept {
	uint64_t revision;
	const uint64_t rights = pd2::appearance::Revision.load();
	{
		std::lock_guard lock(g_lock);
		if (!g_ready) return;
		// Expiry need not publish a new snapshot. Withdraw or restore the request
		// on the next sample even while an ordinary database retry is throttled.
		const bool portalChanged = !g_local.game && g_choices.LocalPortal(std::time(nullptr)) != g_sentPortal;
		if (!portalChanged && Clock::now() < g_nextCosmeticRead) return;
		if (!portalChanged && !g_choices.refresh && rights == g_rightsSeen && (g_local.game || !g_displayRetries)) return;
		if (!g_local.identity.key[0] && !g_replica.key[0]) return;
		g_nextCosmeticRead = Clock::now() + 5s;
		revision = g_cosmeticRevision;
	}
	const auto identity = CosmeticIdentity();
	if (!identity.key[0]) return;
	pd2::cosmetics::RefreshGrants();  // a challenge reward choice reads back only while its milestone grants it
	const auto portal = store::ReadPortal(identity.View());
	const auto choice = store::ReadAura(identity.View());
	const auto footsteps = store::ReadFootsteps(identity.View());
	const auto back = store::ReadBack(identity.View());
	std::lock_guard lock(g_lock);
	if (!g_ready || revision != g_cosmeticRevision) return;
	auto next = g_choices;
	next.Update(choice, portal, footsteps, back);
	if (!g_local.game) {
		auto shown = next;
		shown.portal = next.LocalPortal(std::time(nullptr));
		// RequestChat has one pending slot per peer. Send all selections atomically.
		char display[sizeof(CosmeticChoices::Message)];
		const auto size = shown.Display(display);
		if (!size) return;
		const bool changed = next.aura != g_choices.aura || shown.portal != g_sentPortal ||
		                     next.footsteps != g_choices.footsteps || next.back != g_choices.back;
		if ((changed || g_displayRetries) && !QueueChatCommandToHost(context, display, size)) return;
		g_sentPortal = shown.portal;
		// A host can miss the first display while binding the peer. Replay only these cosmetic choices.
		if (changed) g_displayRetries = 2;
		else if (g_displayRetries) --g_displayRetries;
	}
	g_choices = next;
	g_rightsSeen = rights;
}

void VerifyReplicaBinding() noexcept {
	lan::TimeBinding binding {};
	char name[sethome::NameBytes] {};
	{
		std::lock_guard lock(g_lock);
		if (!g_ready || g_local.game || g_replica.key[0] || !g_replicaBinding.nonce[0]) return;
		binding = g_replicaBinding;
		std::memcpy(name, g_replicaName, sizeof(name));
	}
	store::HomeIdentity replica {};
	int64_t created = 0;
	store::ProgressMode mode {};
	if (!store::ResolveHomeIdentity(name, &binding.digest, replica, &created, &mode) ||
	    !replica.account[0] || replica.View().account != binding.identity.View().account ||
	    replica.View().character != binding.identity.View().character) return;
	std::lock_guard lock(g_lock);
	if (std::memcmp(g_replicaNonce, binding.nonce, sizeof(binding.nonce)) != 0) return;
	if (created > 0) {
		store::LanWrite birth {};
		if (BCryptGenRandom(nullptr, birth.session.data(), static_cast<ULONG>(birth.session.size()),
		                    BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return;
		birth.identity = replica;
		birth.counter = Counter;
		birth.createdUnixSeconds = created;
		birth.mode = mode;
		if (!store::QueueLanWrite(birth)) return;
	}
	g_replica = replica;
	g_replicaMode = mode;
	g_replicaCreated = created;
}

void FormatDuration(const char* label, int64_t seconds, bool age, char* text, size_t capacity) noexcept {
	char fields[80] {};
	size_t size = 0;
	const auto add = [&](int64_t unit, char suffix) {
		if (unit > 1 && seconds < unit) return;
		const int n = std::snprintf(fields + size, sizeof(fields) - size, "%s%lld%c",
		                            size ? " " : "", static_cast<long long>(seconds / unit), suffix);
		size += static_cast<size_t>(n);
		seconds %= unit;
	};
	if (age) {
		add(31536000, 'y');
		add(86400, 'd');
	}
	add(3600, 'h');
	add(60, 'm');
	add(1, 's');
	std::snprintf(text, capacity, "%s%s", label, fields);
}

// The host keeps a binding request for eight seconds and answers it when this guest moves: repeat the one sent on joining,
// so a guest that first looks around is still verified by its first move.
void RepeatReplicaBinding(const D2RL::PluginContext* context) noexcept {
	static Clock::time_point next {};
	{
		std::lock_guard lock(g_lock);
		if (!g_ready || g_local.game || g_replicaBinding.nonce[0] || Clock::now() < next) return;
		next = Clock::now() + 5s;
	}
	RequestReplicaBinding(context);
}

// chat_line.h. A guest reads its own save's header: the host's binding can come later or never.
auto CharacterMode() noexcept -> store::ProgressMode {
	char name[sethome::NameBytes] {};
	{
		std::lock_guard lock(g_lock);
		if (!g_ready) return store::ProgressMode::Unknown;
		if (g_local.game) return g_local.mode;
		std::memcpy(name, g_replicaName, sizeof(name));
	}
	return store::ReadSaveMode(name);
}

}  // namespace

auto Start(const D2RL::PluginContext* context, const D2RL::ThreadService* threads, RunReads read) noexcept -> bool {
	try {
		g_clock = std::jthread([context, threads, read](std::stop_token stop) {
			while (!stop.stop_requested()) {
				std::this_thread::sleep_for(250ms);
				if (stop.stop_requested()) break;
				DrainFinalTime();
				RepeatReplicaBinding(context);
				VerifyReplicaBinding();
				LoadCosmetics(context);
				pd2::cosmetics::PollTab();
				read(context);
				std::lock_guard lock(g_lock);
				if (!g_enabled || !g_ready || !g_local.game || g_sampleQueued) continue;
				g_sampleQueued = threads->runOnGameThread(context, Sample, nullptr) == D2RL::Threads::Result::Success;
			}
		});
		static constexpr portal::WakeService wake {WakeOpener, chronicle::WakeShown};
		const D2RL::PluginCommunicationService* comms = nullptr;
		const D2RL::PluginCommunication::PublishServiceRequest request {
		    .structSize = D2RL::PluginCommunication::PublishServiceRequestSize,
		    .name = portal::WakeServiceName, .serviceVersion = portal::WakeServiceVersion, .tableSize = sizeof(wake), .table = &wake};
		static constexpr chat::LineService line {CharacterMode, chat::Badged};
		const D2RL::PluginCommunication::PublishServiceRequest lineRequest {
		    .structSize = D2RL::PluginCommunication::PublishServiceRequestSize,
		    .name = chat::LineServiceName, .serviceVersion = 1, .tableSize = sizeof(line), .table = &line};
		if (context->QueryService(&comms) == D2RL::ServiceQueryResult::Success &&
		    D2RL::HasPluginCommunicationServiceField(comms, D2RL::PluginCommunicationServiceRequiredSize)) {
			comms->publishService(context, &request);
			comms->publishService(context, &lineRequest);
		}
		std::lock_guard lock(g_lock);
		g_enabled = true;
		return true;
	} catch (...) {
		return false;
	}
}

void GameLeft() noexcept {
	std::lock_guard lock(g_lock);
	const auto now = Clock::now();
	for (auto& actor : g_actors) {
		if (actor.write.session != store::ProgressSession{}) {
			if (!actor.write.guest) actor.lastSeen = now;
			Finish(actor);
		}
		actor = {};
	}
	g_ready = false;
	g_choices = {};
	g_displayRetries = 0;
	g_sentPortal = -1;
	g_nextCosmeticRead = {};
	++g_cosmeticRevision;
	g_sampleQueued = false;
	g_replica = {};
	g_replicaMode = {};
	g_replicaCreated = 0;
	g_readyUnit = 0xffffffffu;
	g_replicaName[0] = '\0';
	g_replicaNonce[0] = '\0';
	g_replicaBinding = {};
	g_local = {};
}

auto IsLocalGame(d2r::Game* game) noexcept -> bool {
	std::lock_guard lock(g_lock);
	return game && g_local.game == game;
}

void Stop() noexcept {
	if (g_clock.joinable()) {
		g_clock.request_stop();
		g_clock.join();
	}
	GameLeft();
	const auto deadline = Clock::now() + 250ms;
	while (DrainFinalTime() && Clock::now() < deadline) std::this_thread::sleep_for(25ms);
	bool lost = false;
	{
		std::lock_guard lock(g_lock);
		g_enabled = false;
		lost = g_finalOverflow || std::any_of(g_finalTime.begin(), g_finalTime.end(), [](const auto& actor) {
			return actor.write.session != store::ProgressSession{};
		});
		g_finalTime = {};
		g_finalOverflow = false;
	}
	if (lost) plog::Warn("character time: pending departures could not reach the persistence writer");
}

void LocalReady(uint32_t unitId) noexcept {
	{
		std::lock_guard lock(g_lock);
		g_ready = true;
		g_readyUnit = unitId;
		if (g_local.game) {
			if (g_local.unit == unitId && g_local.identity.key[0] && g_actors.front().write.session == store::ProgressSession{}) {
				auto& actor = g_actors.front();
				actor.write.identity = g_local.identity;
				actor.write.mode = g_local.mode;
				actor.write.session = actor.admittedSession = g_local.session;
				actor.write.createdUnixSeconds = g_local.created;
				actor.started = actor.lastSeen = actor.settled = Clock::now();
				Save(actor, actor.settled);
			}
			return;
		}
	}
	using namespace d2r::rva;
	if (d2r::sig::UnitPlayerData.state != sigscan::State::Ok || !d2r::BoundCoreStamp()) return;
	// PlayerData starts with the character name (D2R 93847, Wrong count log at 0x4b3ee0).
	auto* unit = d2r::Engine<d2r::Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	if (!unit || d2r::At<uint32_t>(unit, 0) != 0 || d2r::At<uint32_t>(unit, UnitIdField) != unitId) return;
	const auto* data = d2r::Engine<const char* (*)(d2r::Unit*) noexcept>(d2r::sig::UnitPlayerData)(unit);
	if (!data) return;
	char name[sethome::NameBytes] {};
	std::memcpy(name, data, sizeof(name) - 1);
	uint64_t nonce = 0;
	if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&nonce), sizeof(nonce), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return;
	std::lock_guard lock(g_lock);
	if (!g_ready || g_readyUnit != unitId || g_local.game) return;
	std::memcpy(g_replicaName, name, sizeof(name));
	std::snprintf(g_replicaNonce, sizeof(g_replicaNonce), "%016llx", static_cast<unsigned long long>(nonce));
}

auto CosmeticIdentity() noexcept -> store::HomeIdentity {
	std::lock_guard lock(g_lock);
	if (!g_ready || (g_local.game && g_local.unit != g_readyUnit)) return {};
	return g_local.game ? g_local.identity : g_replica;
}

auto LoadedCosmetics() noexcept -> std::optional<std::pair<store::HomeIdentity, CosmeticChoices>> {
	std::lock_guard lock(g_lock);
	if (!g_ready || (g_local.game && g_local.unit != g_readyUnit) || g_choices.refresh || g_choices.aura < 0 ||
	    g_choices.portal < 0 || g_choices.footsteps < 0) return std::nullopt;
	auto identity = g_local.game ? g_local.identity : g_replica;
	if (!identity.key[0]) return std::nullopt;
	auto shown = g_choices;
	shown.portal = g_choices.LocalPortal(std::time(nullptr));
	return std::pair {identity, shown};
}

void RefreshCosmetics() noexcept {
	std::lock_guard lock(g_lock);
	g_choices.refresh = true;
	g_nextCosmeticRead = {};
	++g_cosmeticRevision;
}

auto IsReplicaSession() noexcept -> bool {
	std::lock_guard lock(g_lock);
	return g_ready && !g_local.game;
}

auto RequestReplicaBinding(const D2RL::PluginContext* context) noexcept -> bool {
	char request[sizeof(lan::TimeBindPrefix) + sizeof(g_replicaNonce) - 1];
	{
		std::lock_guard lock(g_lock);
		if (!g_ready || g_local.game || !g_replicaNonce[0] || g_replica.key[0]) return false;
		std::snprintf(request, sizeof(request), "%s%s", lan::TimeBindPrefix, g_replicaNonce);
	}
	return QueueChatCommandToHost(context, request, sizeof(request));
}

void ReceiveReplicaBinding(const lan::TimeBinding& binding) noexcept {
	if (binding.identity.account[36] || binding.identity.key[79] || binding.nonce[16]) return;
	std::lock_guard lock(g_lock);
	if (!g_ready || g_local.game || binding.unitId != g_readyUnit || !g_replicaNonce[0] ||
	    std::memcmp(g_replicaNonce, binding.nonce, sizeof(binding.nonce)) != 0) return;
	g_replicaBinding = binding;
}

auto ReadReplicaCharacter() noexcept -> ReplicaCharacter {
	std::lock_guard lock(g_lock);
	ReplicaCharacter out {g_replica, {}, g_replicaMode};
	std::memcpy(out.name, g_replicaName, sizeof(out.name));
	return out;
}

auto ReadReplicaTimes() noexcept -> std::optional<CharacterTimes> {
	store::HomeIdentity identity {};
	int64_t created = 0;
	{
		std::lock_guard lock(g_lock);
		identity = g_replica;
		created = g_replicaCreated;
	}
	auto times = ReadCharacterTimes(identity.View());
	if (times && !times->createdUnixSeconds && created) times->createdUnixSeconds = created;
	return times;
}

void RememberLocal(d2r::Game* game, d2r::Unit* unit, const store::HomeIdentity& identity,
                   int64_t fileCreatedUnixSeconds, store::ProgressMode mode) noexcept {
	store::ProgressSession session {};
	if (BCryptGenRandom(nullptr, session.data(), static_cast<ULONG>(session.size()),
	                    BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return;
	std::lock_guard lock(g_lock);
	g_choices = {};
	g_displayRetries = 0;
	g_sentPortal = -1;
	g_nextCosmeticRead = {};
	++g_cosmeticRevision;
	g_local = {game, d2r::At<uint32_t>(unit, d2r::rva::UnitIdField), identity, session, fileCreatedUnixSeconds, mode};
}

auto ResolveLocalProgress(d2r::Game* game, uint32_t unitId, store::LanWrite& write) noexcept -> bool {
	std::lock_guard lock(g_lock);
	if (!g_enabled || !g_ready || g_local.game != game || g_local.unit != unitId || !g_local.identity.key[0]) return false;
	write.identity = g_local.identity;
	write.session = g_local.session;
	write.guest = false;
	write.mode = g_local.mode;
	return true;
}

auto LocalMode(d2r::Game* game, uint32_t* unitId) noexcept -> store::ProgressMode {
	std::lock_guard lock(g_lock);
	if (!g_enabled || !g_ready || !g_local.game || (game && g_local.game != game)) return store::ProgressMode::Unknown;
	if (unitId) *unitId = g_local.unit;
	return g_local.mode;
}

auto ReadAccountStats(store::ProgressMode mode, store::CharacterKey key) noexcept -> std::optional<store::AccountTotals> {
	store::ProgressSession session {};
	int64_t observed = 0;
	{
		std::lock_guard lock(g_lock);
		for (const auto& actor : g_actors) {
			const auto live = actor.write.identity.View();
			if (actor.write.guest || actor.write.mode != mode || actor.write.session == store::ProgressSession{} ||
				live.account != key.account || live.character != key.character) continue;
			session = actor.write.session;
			observed = duration_cast<seconds>(actor.lastSeen - actor.started).count();
			break;
		}
	}
	auto totals = store::ReadAccountTotals(mode, session);
	if (totals && observed > totals->sessionSeconds) totals->playedSeconds += observed - totals->sessionSeconds;
	return totals;
}

auto ReadCharacterTimes(store::CharacterKey key) noexcept -> std::optional<CharacterTimes> {
	if (key.character.empty()) return std::nullopt;
	store::ProgressSession session {};
	int64_t observed = 0;
	int64_t observedCreation = 0;
	{
		std::lock_guard lock(g_lock);
		for (const auto& actor : g_actors) {
			if (actor.write.session == store::ProgressSession{} || actor.write.identity.View().account != key.account ||
			    actor.write.identity.View().character != key.character) continue;
			session = actor.write.session;
			observed = duration_cast<seconds>(actor.lastSeen - actor.started).count();
			if (!actor.write.guest) observedCreation = g_local.created;
			break;
		}
	}
	const auto stored = store::ReadTimes(key, session);
	if (!stored) return std::nullopt;
	int64_t played = stored->playedSeconds;
	if (observed > stored->sessionSeconds) played += observed - stored->sessionSeconds;
	const auto created = stored->createdUnixSeconds ? stored->createdUnixSeconds : observedCreation;
	return CharacterTimes {played, created > 0 ? std::optional(created) : std::nullopt};
}

void FormatPlayed(int64_t seconds, char* text, size_t capacity) noexcept {
	FormatDuration("Time Played: ", seconds > 0 ? seconds : 0, false, text, capacity);
}

void FormatAge(std::optional<int64_t> created, char* text, size_t capacity) noexcept {
	const auto now = duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
	if (created && *created > 0 && *created <= now) {
		FormatDuration("Character's Age: ", now - *created, true, text, capacity);
	} else {
		std::snprintf(text, capacity, "Character's Age: ancient");
	}
}

}  // namespace pd2::playtime
