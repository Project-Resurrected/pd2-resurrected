#include "chat_commands.h"
#include "part_registry.h"
#include "combat_stats.h"
#include "cosmetic_aura.h"
#include "cosmetics/choices.h"
#include "cosmetics/chat_rows.h"

#include "character_time.h"
#include "character_time_reply.h"
#include "guest_chat_reply.h"

#include "host_game.h"
#include "log.h"
#include "lan_identity.h"
#include "lan_progress.h"
#include "player_persistence.h"
#include "set_home.h"
#include "socket_rules.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <atomic>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace store = pd2::persistence;
namespace home = pd2::sethome;
namespace lan = pd2::lan;
namespace characterTime = pd2::playtime;
namespace guestchat = pd2::guestchat;

constexpr size_t MaxText = 256;
constexpr uint32_t InvalidUnit = 0xffffffffu;
constexpr char Played[] = "played";
constexpr char Age[] = "age";
constexpr char TimeUnavailable[] = "Character time is unavailable.";
constexpr char PlayedUsage[] = "Usage: /played";
constexpr char AgeUsage[] = "Usage: /age";

using characterTime::GuestTimeReply;
const D2RL::ChatCommandService* g_chat = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::PluginContext* g_context = nullptr;
bool g_writable = false;
std::atomic<bool> g_cosmeticCommands {false};  // /portal and /aura are registered
bool g_timeAvailable = false;

struct Pending {
	uint32_t size;
	uint32_t unitId;
	bool local;
	uint16_t gameId;  // 0: not known without the save hook
	uint32_t clientId;
	lan::Ticket ticket;
	store::HomeIdentity identity;
	char text[MaxText];
};

struct Completion {
	store::HomeWrite write;
	bool committed;
};

struct StatRequest {
	store::HomeWrite target;
	char command[MaxText];
	char name[home::NameBytes];
	store::ProgressMode mode;
};
struct StatReply {
	store::HomeWrite target;
	static constexpr size_t MaxLines = 3 + std::size(pd2::combat::KillTypes);
	size_t count;
	char lines[MaxLines][255];
};

std::mutex g_mail;
std::array<StatRequest, 8> g_statRequests;
std::array<StatReply, 8> g_statReplies;
size_t g_statRequestCount = 0;
size_t g_statReplyCount = 0;
std::array<Pending, 8> g_pending;
std::array<Completion, 32> g_completed;
size_t g_pendingCount = 0;
size_t g_completedCount = 0;
uint64_t g_generation = 0;
uint32_t g_localUnit = InvalidUnit;
Game* g_localGame = nullptr;
uint16_t g_localGameId = 0;
bool g_recreating = false;
Unit* g_localPlayer = nullptr;
store::HomeIdentity g_localIdentity {};

auto FindClient(Game* game, uint32_t unitId, uint32_t clientId, Unit*& player) noexcept -> void* {
	using namespace d2r::rva;
	const auto clientUnit = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	auto* client = At<void*>(game, GameClients);
	for (unsigned i = 0; client != nullptr && i < 16; ++i, client = At<void*>(client, ClientNext)) {
		if (At<uint32_t>(client, 0) != clientId) continue;
		player = clientUnit(client, 0);
		if (player != nullptr && At<uint32_t>(player, UnitIdField) == unitId) {
			return client;
		}
	}
	return nullptr;
}

void Say(void* client, const char* text) noexcept {
	uint8_t packet[0x147] {};
	packet[0] = 0x26;
	packet[1] = 4;
	std::snprintf(reinterpret_cast<char*>(packet + 0x47), 0xff, "%s", text);
	d2r::Engine<void (*)(void*, uint8_t*) noexcept>(d2r::sig::SendChat)(client, packet);
}

auto SendGuestTimeReply(const D2RL::PluginContext* context, GuestTimeReply kind, int64_t value = 0) noexcept -> bool {
	char command[64];
	const int size = std::snprintf(command, sizeof(command), "%s%u %lld", lan::TimeDisplayPrefix,
	                               static_cast<unsigned>(kind), static_cast<long long>(value));
	return size > 0 && static_cast<size_t>(size) < sizeof(command) &&
	       SendChatCommandToHost(context, command, static_cast<uint32_t>(size) + 1);
}

void SayGuestTime(void* client, std::string_view argument) noexcept {
	// These are guest-local values for its own reply only. No progress or preference writes use this path.
	const auto parsed = characterTime::ParseGuestTimeReply(argument);
	if (!parsed) return;
	const auto [kind, value] = *parsed;
	char reply[96];
	switch (kind) {
	case GuestTimeReply::Played:
		characterTime::FormatPlayed(value, reply, sizeof(reply));
		break;
	case GuestTimeReply::Age:
		characterTime::FormatAge(value > 0 ? std::optional(value) : std::nullopt, reply, sizeof(reply));
		break;
	case GuestTimeReply::PlayedUsage:
		Say(client, PlayedUsage);
		return;
	case GuestTimeReply::AgeUsage:
		Say(client, AgeUsage);
		return;
	case GuestTimeReply::Unavailable:
		Say(client, TimeUnavailable);
		return;
	default:
		return;
	}
	Say(client, reply);
}

constexpr char CombatUnavailable[] = "Character statistics are unavailable.";
constexpr char AccountUnavailable[] = "Account statistics are unavailable.";
constexpr std::string_view AccountStats = "accountstats";

auto IsCombatCommand(std::string_view verb) noexcept -> bool {
	return verb == "kills" || verb == "deaths" || verb == "allstats" || verb == AccountStats;
}

auto CombatSourceReady(pd2::combat::View view) noexcept -> bool {
	using pd2::combat::View;
	if (view == View::AllStats || view == View::AccountStats) return lan::MonsterKillsAvailable() && lan::PlayerDeathsAvailable();
	if (view == View::Deaths) return lan::PlayerDeathsAvailable();
	return static_cast<size_t>(view) >= std::size(pd2::combat::KillTypes) || lan::MonsterKillsAvailable();
}

auto QueryCombat(std::string_view command, const store::HomeIdentity& identity, store::ProgressMode mode, pd2::combat::Display& result) noexcept -> bool {
	using namespace pd2::combat;
	const auto space = command.find(' ');
	const auto verb = command.substr(0, space);
	const auto args = space == command.npos ? std::string_view{} : command.substr(space + 1);
	if (verb == AccountStats) {
		result.view = args.empty() ? View::AccountUnavailable : View::AccountUsage;
		if (!args.empty() || !identity.key[0] || mode == store::ProgressMode::Unknown ||
			(!characterTime::IsReplicaSession() && !CombatSourceReady(View::AccountStats))) return true;
		if (const auto totals = characterTime::ReadAccountStats(mode, identity.View())) {
			result.view = View::AccountStats;
			result.played = totals->playedSeconds;
			result.totals = totals->combat;
		}
		return true;
	}
	View view;
	if (verb == "kills") {
		const auto type = std::ranges::find(KillTypes, args);
		if (type == std::end(KillTypes)) { result.view = View::KillUsage; return true; }
		view = static_cast<View>(type - std::begin(KillTypes));
	} else if (verb == "deaths" || verb == "allstats") {
		if (!args.empty()) { result.view = verb == "deaths" ? View::DeathUsage : View::AllUsage; return true; }
		view = verb == "deaths" ? View::Deaths : View::AllStats;
	} else return false;
	if (!characterTime::IsReplicaSession() && !CombatSourceReady(view)) return true;
	const auto totals = identity.key[0] ? store::ReadCombatTotals(identity.View()) : std::nullopt;
	if (!totals) return true;
	if (view == View::AllStats) {
		const auto times = characterTime::ReadCharacterTimes(identity.View());
		if (!times) return true;
		result.played = times->playedSeconds;
	}
	result.view = view;
	result.totals = *totals;
	return true;
}

template<class Reply>
void RenderCombat(const pd2::combat::Display& data, const char* name, Reply reply) noexcept {
	using namespace pd2::combat;
	char line[255] {};
	switch (data.view) {
	case View::KillUsage: reply(KillUsage); return;
	case View::DeathUsage: reply("Usage: /deaths"); return;
	case View::AllUsage: reply("Usage: /allstats"); return;
	case View::AccountUsage: reply("Usage: /accountstats"); return;
	case View::AccountUnavailable: reply(AccountUnavailable); return;
	case View::Unavailable: reply(CombatUnavailable); return;
	case View::Deaths:
		std::snprintf(line, sizeof(line), "%s has died %lld times", name,
		              static_cast<long long>(data.totals[static_cast<size_t>(store::LanCounter::Deaths)]));
		break;
	case View::AllStats:
	case View::AccountStats:
		characterTime::FormatPlayed(data.played, line, sizeof(line));
		FormatAllStats(data.totals, name, line, reply, data.view == View::AccountStats);
		return;
	default:
		char result[220];
		FormatKills(KillTypes[static_cast<size_t>(data.view)], data.totals, result, sizeof(result));
		std::snprintf(line, sizeof(line), "%s: %s", name, result);
	}
	reply(line);
}

template<class Reply>
auto ShowCombat(std::string_view command, const store::HomeIdentity& identity, store::ProgressMode mode, const char* name, Reply reply) noexcept -> bool {
	pd2::combat::Display report;
	if (!QueryCombat(command, identity, mode, report)) return false;
	RenderCombat(report, name, reply);
	return true;
}

void RunPending(const D2RL::PluginContext*, void*) noexcept {
	decltype(g_pending) pending;
	decltype(g_completed) completed;
	decltype(g_statReplies) statReplies;
	size_t statCount;
	size_t pendingCount, completedCount;
	uint64_t generation;
	uint32_t localUnit;
	{
		std::lock_guard lock(g_mail);
		pendingCount = g_pendingCount;
		completedCount = g_completedCount;
		statCount = g_statReplyCount;
		std::copy_n(g_statReplies.begin(), statCount, statReplies.begin());
		g_statReplyCount = 0;
		std::copy_n(g_pending.begin(), pendingCount, pending.begin());
		std::copy_n(g_completed.begin(), completedCount, completed.begin());
		g_pendingCount = g_completedCount = 0;
		generation = g_generation;
		localUnit = g_localUnit;
	}
	if (localUnit == InvalidUnit) {
		return;
	}
	// The game an answer is for, null when it ended
	const auto gameOf = [generation](const store::HomeWrite& write) noexcept -> Game* {
		const auto host = d2r::HostGameById(write.gameId);
		return write.generation == generation && host.key == write.gameKey ? host.game : nullptr;
	};
	for (size_t i = 0; i < statCount; ++i) {
		const auto& [target, count, lines] = statReplies[i];
		Game* game = gameOf(target);
		if (!game) continue;
		Unit* player = nullptr;
		void* client = FindClient(game, target.unitId, target.clientId, player);
		if (client && (target.clientId == 0 || lan::StillBound(game, client, player, target.ticket))) {
			for (size_t row = 0; row < count; ++row) Say(client, lines[row]);
		}
	}
	for (size_t i = 0; i < completedCount; ++i) {
		const auto& [write, committed] = completed[i];
		Game* game = gameOf(write);
		if (!game) {
			continue;
		}
		Unit* player = nullptr;
		void* client = FindClient(game, write.unitId, write.clientId, player);
		if (client == nullptr || (write.clientId != 0 && !lan::StillBound(game, client, player, write.ticket))) {
			continue;
		}
		if (write.portal >= 0) {
			Say(client, committed ? "Town portal saved." : "Could not save town portal.");
		} else if (write.aura >= 0) {
			Say(client, committed ? "Cosmetic aura saved." : "Could not save cosmetic aura.");
		} else if (!committed) {
			Say(client, "Could not save the home town.");
		} else if (write.act == 0) {
			Say(client, home::Cleared);
		} else {
			char reply[64];
			std::snprintf(reply, sizeof(reply), "Set Act %d as home town.", write.act);
			Say(client, reply);
		}
	}
	for (size_t i = 0; i < pendingCount; ++i) {
		auto& command = pending[i];
		const auto [game, gameId, gameKey] = command.gameId ? d2r::HostGameById(command.gameId) : d2r::FindHostGame();
		if (!game) {
			continue;
		}
		const uint32_t unitId = command.local ? localUnit : command.unitId;
		if (!command.local && unitId == localUnit) {
			continue;  // Network claims cannot select the authoritative process's local save.
		}
		Unit* player = nullptr;
		void* client = FindClient(game, unitId, command.clientId, player);
		if (client == nullptr || (!command.local && !lan::StillBound(game, client, player, command.ticket))) {
			continue;
		}
		if (_stricmp(command.text, "noexp") == 0) {
			Say(client, ToggleNoExp(player));
			continue;
		}
		if (!command.local) {
			if (lan::IsCosmeticDisplay(command.text, command.size)) {
				const int choice = command.text[13] - '0';
				if (!store::AuraChoice{store::AuraChoice::None, 0x150}.Allows(choice)) continue;  // any known value
				// An account footsteps look is only a request: GuestAura shows it with a verified presentation (#3540).
				const int footsteps = characterTime::CosmeticChoices::DisplayedFootsteps(command.text, command.size);
				if (command.size != sizeof("aura-display 0")) {  // IsCosmeticDisplay checked the longer forms
					const int portal = command.text[15] - '0';
					if (command.text[14] != ' ' || command.text[16] != ' ' ||
					    !characterTime::AcceptGuestPortal(portal, store::ChallengeFactsOn()) ||
					    (command.text[17] != '0' && command.text[17] != '1')) continue;
					lan::SetGuestPortal(command.ticket, portal);  // text[17]: the retired Angelic notice (#3537)
				}
				lan::SetGuestAura(command.ticket, choice, footsteps,
				                  characterTime::CosmeticChoices::DisplayedBack(command.text, command.size));
				continue;
			}
			using namespace pd2::combat;
			if (command.size == EnvelopeSize && std::memcmp(command.text, DisplayPrefix, sizeof(DisplayPrefix)-1) == 0) {
				Display report;
				std::memcpy(&report, command.text + sizeof(DisplayPrefix)-1, sizeof(report));
				if (ValidDisplay(report)) {
					if (!CombatSourceReady(report.view)) report.view = View::Unavailable;
					char name[home::NameBytes] {};
					std::memcpy(name, static_cast<const char*>(client) + d2r::rva::ClientName, sizeof(name)-1);
					RenderCombat(report, name, [&](const char* line) { Say(client, line); });
				}
				continue;
			}
			const std::string_view text(command.text);
			if (text.starts_with(lan::TimeDisplayPrefix)) {
				SayGuestTime(client, text.substr(sizeof(lan::TimeDisplayPrefix) - 1));
				continue;
			}
			if (const auto message = guestchat::Parse(text)) {
				guestchat::Render(*message, [&](const char* line) { Say(client, line); });
				continue;
			}
		}
		const bool played = _stricmp(command.text, Played) == 0;
		const std::string_view text(command.text);
		const auto verb = text.substr(0, text.find(' '));
		const bool combat = IsCombatCommand(verb) || verb == "aura" || verb == "portal";
		const char* unavailable = verb == AccountStats ? AccountUnavailable : combat ? CombatUnavailable : TimeUnavailable;
		if (played || _stricmp(command.text, Age) == 0 || combat) {
			store::LanWrite clock {};
			if (!g_timeAvailable || !command.local || !characterTime::ResolveLocalProgress(game, unitId, clock)) {
				Say(client, unavailable);
				continue;
			}
			bool queued = false;
			{
				std::lock_guard lock(g_mail);
				if (g_statRequestCount < g_statRequests.size()) {
					auto& request = g_statRequests[g_statRequestCount++];
					request.target = {clock.identity, generation, gameKey, gameId, unitId, 0, command.clientId, command.ticket};
					request.mode = clock.mode;
					std::snprintf(request.command, sizeof(request.command), "%s", command.text);
					std::memcpy(request.name, static_cast<const char*>(client) + d2r::rva::ClientName, sizeof(request.name) - 1);
					request.name[sizeof(request.name) - 1] = 0;
					queued = true;
				}
			}
			if (!queued) Say(client, unavailable);
			continue;
		}
		constexpr char Prefix[] = "set-home ";
		if (_strnicmp(command.text, Prefix, sizeof(Prefix) - 1) != 0) continue;
		const int act = home::ParseAct(command.text + sizeof(Prefix) - 1);
		if (const char* error = ValidateHomeCommand(game, player, act)) {
			Say(client, error);
			continue;
		}
		if (command.local) {
			if (HomePlacementAvailable()) {
				std::lock_guard lock(g_mail);
				if (g_localGame == game && g_localPlayer == player) command.identity = g_localIdentity;
			} else {
				char name[home::NameBytes] {};
				std::memcpy(name, static_cast<const char*>(client) + d2r::rva::ClientName, sizeof(name) - 1);
				store::ResolveHomeIdentity(name, nullptr, command.identity);
			}
		}
		const store::HomeWrite write {command.identity, generation, gameKey, gameId, unitId, act,
		                              command.clientId, command.ticket};
		if (!write.identity.key[0] || !store::QueueHomeWrite(write)) {
			Say(client, "Could not save the home town.");
		}
	}
}

// /aura and /portal are informational only: Inventory > Cosmetics is the one place to equip (#3426)
auto QueryAura(const store::HomeIdentity& identity) noexcept -> guestchat::Message {
	const auto aura = store::ReadAura(identity.View());
	if (!aura) return {guestchat::Reply::AuraUnavailable};
	guestchat::Message message {guestchat::Reply::Aura};
	static_assert(std::tuple_size_v<decltype(message.backlights)> == std::size(pd2::aura::Bosses));
	for (size_t i = 0; i < message.backlights.size(); ++i) {
		const int choice = pd2::aura::Bosses[i].choice;
		message.backlights[i] = aura->selected == choice ? guestchat::Backlight::Equipped :
		                        aura->Allows(choice)     ? guestchat::Backlight::Unlocked :
		                                                   guestchat::Backlight::Locked;
	}
	return message;
}

auto QueryPortal(const store::HomeIdentity& identity) noexcept -> guestchat::Message {
	return {store::ReadPortal(identity.View()) ? guestchat::Reply::Portal : guestchat::Reply::PortalUnavailable};
}

// On the player's own client. A guest's host writes the lines, as the local reply never shows there (#3433).
void Answer(const D2RL::PluginContext* context, const guestchat::Message& message) noexcept {
	if (characterTime::IsReplicaSession()) {
		char text[guestchat::MaxText];
		const uint32_t size = guestchat::Format(message, text);
		if (SendChatCommandToHost(context, text, size)) return;
	}
	guestchat::Render(message, [&](const char* line) { g_chat->reply(context, line); });
}

void ReadStatRequests(const D2RL::PluginContext* context) noexcept {
	decltype(g_statRequests) requests;
	size_t count = 0;
	{
		std::lock_guard lock(g_mail);
		if (!g_context) return;
		count = (std::min)(g_statRequestCount, g_statReplies.size() - g_statReplyCount);
		std::copy_n(g_statRequests.begin(), count, requests.begin());
		std::move(g_statRequests.begin() + count, g_statRequests.begin() + g_statRequestCount, g_statRequests.begin());
		g_statRequestCount -= count;
	}
	for (size_t i = 0; i < count; ++i) {
		const auto& [target, command, name, mode] = requests[i];
		StatReply reply {target, 0, {}};
		const auto append = [&](const char* line) {
			if (reply.count < reply.MaxLines) std::snprintf(reply.lines[reply.count++], sizeof(reply.lines[0]), "%s", line);
		};
		if (std::string_view(command) == "aura" || std::string_view(command).starts_with("aura ")) {
			guestchat::Render(QueryAura(target.identity), append);
		} else if (std::string_view(command) == "portal" || std::string_view(command).starts_with("portal ")) {
			guestchat::Render(QueryPortal(target.identity), append);
		} else if (!ShowCombat(command, target.identity, mode, name, append)) {
			const auto times = characterTime::ReadCharacterTimes(target.identity.View());
			char line[96];
			if (!times) append(TimeUnavailable);
			else {
				if (_stricmp(command, Played) == 0) characterTime::FormatPlayed(times->playedSeconds, line, sizeof(line));
				else characterTime::FormatAge(times->createdUnixSeconds, line, sizeof(line));
				append(line);
			}
		}
		std::lock_guard lock(g_mail);
		if (g_context && target.generation == g_generation) g_statReplies[g_statReplyCount++] = reply;
	}
	std::lock_guard lock(g_mail);
	if (g_context && g_statReplyCount) g_threads->runOnGameThread(context, RunPending, nullptr);
}

void OnWritten(const store::HomeWrite& write, bool committed) noexcept {
	if (write.aura >= 0 || write.portal >= 0 || write.footsteps >= 0 || write.back >= 0) {
		if (committed) characterTime::RefreshCosmetics();
		else plog::Warn("Could not save cosmetic choice");
		if (!write.gameKey) return;  // replica, no local server
	}
	bool queued = false;
	for (;;) {
		{
			std::lock_guard lock(g_mail);
			if (g_context == nullptr || write.generation != g_generation) {
				return;
			}
			if (!queued && g_completedCount < g_completed.size()) {
				g_completed[g_completedCount++] = {write, committed};
				queued = true;
			}
			const auto result = g_threads->runOnGameThread(g_context, RunPending, nullptr);
			if (queued && result != D2RL::Threads::Result::Busy) {
				return;
			}
		}
		// Only the writer waits while a full scheduler drains. GameLeft or unload ends the retry.
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
}

void OnSession(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	const bool ready = event->kind == D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady;
	{
		std::lock_guard lock(g_mail);
		++g_generation;
		g_pendingCount = g_completedCount = g_statRequestCount = g_statReplyCount = 0;
		g_localUnit = ready ? event->playerId : InvalidUnit;
		pd2::chat::Reset(g_localUnit);
		// Recreate Game on 1.4.0-beta sends the old GameLeft *after* the replacement SaveRead.
		// Its old clock has already been settled and BeforeSave has reset the LAN admissions.
		const bool lateLeave = !ready && g_recreating;
		g_recreating = false;
		if (lateLeave) return;
		if (!ready) {
			g_localGame = nullptr;
			g_localGameId = 0;
			g_localPlayer = nullptr;
			g_localIdentity = {};
		}
	}
	if (ready) {
		characterTime::LocalReady(event->playerId);
		store::QueueSessionHint(true);
	} else {
		characterTime::GameLeft();
		lan::GameLeft();
		store::CheckpointPlayerPersistence();
		store::QueueSessionHint(false);  // after the checkpoint request; the late Recreate Game leave returned above
	}
}

auto Queue(const D2RL::PluginContext* context, uint32_t unitId, bool local, const char* text,
           uint32_t size, uint32_t clientId = 0, const lan::Ticket& ticket = {},
           const store::HomeIdentity& identity = {}) noexcept -> D2RL::Threads::Result {
	std::lock_guard lock(g_mail);
	if (g_context == nullptr || g_localUnit == InvalidUnit || (g_localGame == nullptr && HomePlacementAvailable())) {
		return D2RL::Threads::Result::Unavailable;
	}
	if (g_pendingCount == g_pending.size()) {
		return D2RL::Threads::Result::Busy;
	}
	const auto scheduled = g_threads->runOnGameThread(context, RunPending, nullptr);
	if (scheduled == D2RL::Threads::Result::Success) {
		Pending& pending = g_pending[g_pendingCount++];
		pending.size = size;
		pending.local = local;
		pending.gameId = g_localGameId;  // a guest's too: LAN identity admits guests to the local player's game only
		pending.unitId = unitId;
		pending.clientId = clientId;
		pending.ticket = ticket;
		pending.identity = identity;
		std::memcpy(pending.text, text, size);
	}
	return scheduled;
}

void OnCommand(const D2RL::PluginContext* context, const char* args, void* userData) noexcept {
	const bool noExp = userData != nullptr;
	if (noExp && args && *args) {
		Answer(context, {guestchat::Reply::NoExpUsage});
		return;
	}
	char text[MaxText];
	const int n = noExp ? std::snprintf(text, sizeof(text), "noexp") :
	                      std::snprintf(text, sizeof(text), "set-home %s", args ? args : "");
	if (n <= 0 || static_cast<size_t>(n) >= sizeof(text)) {
		g_chat->reply(context, "That command is too long.");
		return;
	}
	const auto size = static_cast<uint32_t>(n) + 1;
	const auto scheduled = Queue(context, InvalidUnit, true, text, size);
	if (scheduled == D2RL::Threads::Result::Busy) {
		g_chat->reply(context, noExp ? "Experience toggle is busy." : "Could not save the home town.");
	} else if (scheduled != D2RL::Threads::Result::Success) {
		if (SendChatCommandToHost(context, text, size)) {
			// A verified guest's host says this instead (lan_identity.cpp ResolvePeer).
			if (!characterTime::ReadReplicaCharacter().identity.key[0]) {
				guestchat::Render({guestchat::Reply::Waiting}, [&](const char* line) { g_chat->reply(context, line); });
			}
		} else {
			g_chat->reply(context, "The host did not answer: PD2 Resurrected's core rules are not connected.");
		}
	}
}

void OnCombatCommand(const D2RL::PluginContext* context, const char* args, void* tag) noexcept {
	const auto* verb = static_cast<const char*>(tag);
	char text[MaxText];
	const int size = std::snprintf(text, sizeof(text), "%s%s%s", verb, args && *args ? " " : "", args ? args : "");
	if (size < 0 || static_cast<size_t>(size) >= sizeof(text)) {
		g_chat->reply(context, "That command is too long.");
		return;
	}
	if (characterTime::IsReplicaSession()) {
		const auto replica = characterTime::ReadReplicaCharacter();
		if (std::string_view(verb) == "aura" || std::string_view(verb) == "portal") {
			if (!replica.identity.key[0]) {
				characterTime::RequestReplicaBinding(context);
				g_chat->reply(context, "Move to verify your character, then retry the cosmetic command.");
				return;
			}
			Answer(context, std::string_view(verb) == "portal" ? QueryPortal(replica.identity) : QueryAura(replica.identity));
			return;
		}
		pd2::combat::Display report;
		QueryCombat(text, replica.identity, replica.mode, report);
		if (verb == AccountStats) {
			if (report.view == pd2::combat::View::AccountUnavailable && !replica.identity.key[0] &&
			    characterTime::RequestReplicaBinding(context)) {
				g_chat->reply(context, "Move to verify your LAN character, then retry /accountstats.");
				return;
			}
			RenderCombat(report, replica.name, [&](const char* line) { g_chat->reply(context, line); });
		} else if (report.view != pd2::combat::View::Unavailable || replica.identity.key[0] ||
		           !characterTime::RequestReplicaBinding(context)) {
			SendCombatDisplay(context, report);
		}
		return;
	}
	if (Queue(context, InvalidUnit, true, text, static_cast<uint32_t>(size + 1)) != D2RL::Threads::Result::Success)
		g_chat->reply(context, verb == AccountStats ? AccountUnavailable : CombatUnavailable);
}

void OnTimeCommand(const D2RL::PluginContext* context, const char* args, void* command) noexcept {
	const bool played = command != nullptr;
	const bool usage = args && *args;
	if (characterTime::IsReplicaSession()) {
		if (usage) {
			SendGuestTimeReply(context, played ? GuestTimeReply::PlayedUsage : GuestTimeReply::AgeUsage);
		} else if (const auto times = characterTime::ReadReplicaTimes()) {
			SendGuestTimeReply(context, played ? GuestTimeReply::Played : GuestTimeReply::Age,
			                   played ? times->playedSeconds : times->createdUnixSeconds.value_or(0));
		} else if (!characterTime::RequestReplicaBinding(context)) {
			SendGuestTimeReply(context, GuestTimeReply::Unavailable);
		}
		return;
	}
	if (usage) {
		g_chat->reply(context, played ? PlayedUsage : AgeUsage);
		return;
	}
	const auto* text = played ? Played : Age;
	const auto size = static_cast<uint32_t>(std::strlen(text) + 1);
	if (Queue(context, InvalidUnit, true, text, size) != D2RL::Threads::Result::Success) {
		g_chat->reply(context, TimeUnavailable);
	}
}

auto InstallHostDispatch(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		return false;
	}
	for (const auto kind : {D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
	                        D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
		const D2RL::Lifecycle::GameplayEventListener listener {
		    .structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = kind, .callback = OnSession};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
			return false;
		}
	}
	g_context = context;
	return true;
}

}  // namespace

sigscan::Entry* const ChatCommandUses[4] = {
    &d2r::sig::ClientUnit, &d2r::sig::SendChat, &d2r::sig::GameKey, &d2r::sig::GameById};

void NotifyGuestTimeBinding(void* client, bool verified) noexcept {
	if (d2r::sig::SendChat.state == sigscan::State::Ok) {
		Say(client, verified ? "LAN character verified. Retry /played or /age."
		                     : "For /played or /age, enter the command, move, then retry.");
	}
}

void QueueBoundHostChat(const D2RL::PluginContext* context, uint32_t clientId, uint32_t unitId,
                        const lan::Ticket& ticket, const store::HomeIdentity& identity,
                        const char* text, uint32_t size) noexcept {
	Queue(context, unitId, false, text, size, clientId, ticket, identity);
}

void RememberLocalHome(Game* game, Unit* player, const store::HomeIdentity* identity) noexcept {
	std::lock_guard lock(g_mail);
	if (g_localGame && g_localUnit != InvalidUnit) {
		g_recreating = true;
		g_localUnit = InvalidUnit;
		pd2::chat::Reset(InvalidUnit);
		++g_generation;
		g_pendingCount = g_completedCount = g_statRequestCount = g_statReplyCount = 0;
		characterTime::GameLeft();
		store::CheckpointPlayerPersistence();
	}
	g_localGame = game;
	g_localGameId = At<uint16_t>(game, d2r::rva::GameIdField);
	g_localPlayer = player;
	g_localIdentity = identity ? *identity : store::HomeIdentity{};
}

auto InstallChatCommands(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const bool host = InstallHostDispatch(context);
	const bool writable = host && store::StartPlayerPersistence(context, OnWritten);
	g_writable = writable;
	const bool chatAvailable = context->QueryService(&g_chat) == D2RL::ServiceQueryResult::Success &&
	                           D2RL::HasChatCommandServiceField(g_chat, D2RL::ChatCommandServiceRequiredSize);
	const bool registered = chatAvailable && g_chat->registerCommand(context, "set-home", OnCommand, nullptr) ==
	                            D2RL::ChatCommands::Result::Success;
	static char noExpCommand;
	const bool noExp = host && chatAvailable && NoExpAwardAvailable() &&
	                   g_chat->registerCommand(context, "noexp", OnCommand, &noExpCommand) == D2RL::ChatCommands::Result::Success;
	SetNoExpCommandAvailable(noExp);
	static char playedTag;
	g_timeAvailable = writable && characterTime::Start(context, g_threads, ReadStatRequests);
	const bool played = g_timeAvailable && chatAvailable && g_chat->registerCommand(context, Played, OnTimeCommand, &playedTag) ==
	                         D2RL::ChatCommands::Result::Success;
	const bool age = g_timeAvailable && chatAvailable && g_chat->registerCommand(context, Age, OnTimeCommand, nullptr) ==
	                       D2RL::ChatCommands::Result::Success;
	static char portalVerb[] = "portal";
	const bool portal = g_timeAvailable && chatAvailable &&
	    g_chat->registerCommand(context, portalVerb, OnCombatCommand, portalVerb) == D2RL::ChatCommands::Result::Success;
	static char auraVerb[] = "aura";
	const bool aura = g_timeAvailable && chatAvailable &&
	    g_chat->registerCommand(context, auraVerb, OnCombatCommand, auraVerb) == D2RL::ChatCommands::Result::Success;
	g_cosmeticCommands = portal && aura;
	static char verbs[][13] = {"kills", "deaths", "allstats", "accountstats"};
	bool combat = g_timeAvailable && chatAvailable;
	if (combat) {
		for (auto& verb : verbs) {
			const auto result = g_chat->registerCommand(context, verb, OnCombatCommand, verb);
			combat &= result == D2RL::ChatCommands::Result::Success;
		}
	}
	std::snprintf(report, reportSize, "/noexp %s, /set-home %s, /played %s, /age %s, host dispatch %s, persistence %s, clock %s, combat stats %s, /aura %s, /portal %s",
	              noExp ? "on" : "OFF", registered ? "on" : "OFF", played ? "on" : "OFF", age ? "on" : "OFF",
	              host ? "on" : "OFF", writable ? "on" : "OFF", g_timeAvailable ? "on" : "OFF", combat ? "on" : "OFF", aura ? "on" : "OFF", portal ? "on" : "OFF");
	return registered && host && writable ? 1 : 0;
}

auto LanChatHostAvailable() noexcept -> bool { return g_writable; }

auto CosmeticCommandsAvailable() noexcept -> bool { return g_cosmeticCommands; }

// The Cosmetics tab and the Chronicle sync save a choice here, with no chat: the bound character's row (a host's own
// character, or a guest's replica on the guest's store), checked by the store, then the read that sends it to the host.
auto EquipCosmetic(Cosmetic category, int choice) noexcept -> bool {
	if (!g_cosmeticCommands) return false;
	store::HomeWrite write {};
	write.identity = characterTime::CosmeticIdentity();
	(category == Cosmetic::Portal ? write.portal : category == Cosmetic::Aura ? write.aura
	 : category == Cosmetic::Footsteps ? write.footsteps : write.back) = choice;
	return write.identity.key[0] && store::QueueHomeWrite(write);
}

void StopChatCommands() noexcept {
	pd2::chat::Reset(InvalidUnit);
	SetNoExpCommandAvailable(false);
	g_cosmeticCommands = false;
	{
		std::lock_guard lock(g_mail);
		g_context = nullptr;
		g_localUnit = InvalidUnit;
		g_pendingCount = g_completedCount = g_statRequestCount = g_statReplyCount = 0;
		++g_generation;
	}
	characterTime::Stop();
	lan::Stop();
	store::StopPlayerPersistence();
}

namespace {

parts::PartReg g_part(160, "chat", parts::Reported<InstallChatCommands>, ChatCommandUses);  // after "sockets": its channel carries guest commands (#1144)

}  // namespace
