// Level effects PD2 sends to players: the act's darkness (0x1037dc70) and a sound in a level (0x1037f240). Moved out of
// lucion_ai.cpp (#606) for the Spire of Darkness map event (map_events.cpp). No PluginSDK service sends a packet or
// switches an act's light, so these are engine calls.
#include "level_fx.h"

#include "log.h"
#include "map_events.h"
#include "sig.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/server_commands.h>
#include <D2RLPlugin/threads.h>

#include <cstdio>
#include <cstring>
#include <iterator>

using d2r::At;
using d2r::Game;
using d2r::Unit;

namespace {

auto LevelOf(Unit* unit) noexcept -> int32_t {
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit);
	return room != nullptr ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : -1;
}

// The game's clients in game (PD2 walks its player slots, game +0x1120)
template <class F>
auto ForEachClient(Game* game, F&& f) noexcept -> void {
	using namespace d2r::rva;
	for (auto* c = At<uint8_t*>(game, GameClients); c != nullptr; c = At<uint8_t*>(c, ClientNext)) {
		if (At<int32_t>(c, ClientState) == ClientInGame) {
			if (Unit* player = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(c, 0); player != nullptr) {
				f(c, player);
			}
		}
	}
}

}  // namespace

// The packets are documented in the d2rAI-toolkit's knowledge/d2r-93847-addresses.md, "Level packets: act darkness (0x53) and level sound (0x2c)".
// PD2 0x1037dc70 (game, act, on): the act's eclipse (1.13c D2Common #10337 on, #10895 off), switched once, and packet
// 0x53 {act, 5, on} to every client in game, as PD2 sends it (D2R's client reads the act as the light period)

auto SetDarkness(Game* game, Unit* unit, bool on) noexcept -> void {
	using namespace d2r::rva;
	uint8_t* act = At<uint8_t*>(unit, UnitAct);
	auto* const* acts = At<uint8_t**>(game, GameActs);
	int32_t index = -1;
	for (uint64_t i = 0; act != nullptr && i < At<uint64_t>(game, GameActCount); ++i) {
		index = acts[i] == act ? static_cast<int32_t>(i) : index;
	}
	uint8_t* env = act != nullptr ? At<uint8_t*>(act, ActEnv) : nullptr;
	if (index < 0 || env == nullptr) {
		return;
	}
	alignas(8) uint8_t packet[10] {0x53};
	std::memcpy(packet + 1, &index, 4);
	const int32_t time = 5;
	std::memcpy(packet + 5, &time, 4);
	packet[9] = on ? 1 : 0;
	const uint32_t flag = d2r::DataFlag(game);
	int sent = 0;
	ForEachClient(game, [&](void* client, Unit*) {
		const bool eclipse = At<int32_t>(env, EnvEclipse) != 0;
		if (on && !eclipse) {
			d2r::Engine<void (*)(uint8_t, void*) noexcept>(d2r::sig::ActEclipseOn)(static_cast<uint8_t>(flag), act);
		} else if (!on && eclipse) {
			*reinterpret_cast<int32_t*>(env + EnvPause) = 0;
			*reinterpret_cast<int32_t*>(env + EnvSpeed) = *d2r::Engine<const int32_t*>(d2r::sig::EnvSpeedNormal);
			d2r::Engine<void (*)(uint8_t, void*, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::ActLightSet)(
				static_cast<uint8_t>(flag), act, nullptr, 2, 0, 0);
		}
		d2r::Engine<void (*)(void*, uint8_t*) noexcept>(d2r::sig::SendPacket10)(client, packet);
		++sent;
	});
	plog::Info("level fx: act %d darkness %s, eclipse %d, %d clients", index + 1, on ? "on" : "off",
	           At<int32_t>(env, EnvEclipse), sent);
}

// PD2 0x1037f240 (game, sound, 0, level): the sound played on each player in the level (packet 0x2c)
auto PlayLevelSound(Game* game, int32_t level, int32_t sound) noexcept -> void {
	ForEachClient(game, [&](void* client, Unit* player) {
		if (level <= 0 || LevelOf(player) == level) {
			d2r::Engine<void (*)(Unit*, int32_t, Unit*) noexcept>(d2r::sig::ClientMessage)(player, sound, player);
			d2r::Engine<void (*)(Unit*, void*) noexcept>(d2r::sig::SoundPacket)(player, client);
		}
	});
}

auto SetLevelDarkness(Game* game, int32_t level, bool on) noexcept -> bool {
	Unit* inLevel = nullptr;
	ForEachClient(game, [&](void*, Unit* player) {
		inLevel = inLevel == nullptr && LevelOf(player) == level ? player : inLevel;
	});
	if (inLevel != nullptr) {
		SetDarkness(game, inLevel, on);
	}
	return inLevel != nullptr;
}

// --- The eclipse's HD look on a map (#3457) ------------------------------------------------------------------------
// The packet above sets the client act's eclipse, but D2R's HD renderer shows it only as its "TaintedSun" visual event
// (data/hd/env/weather/vis_event_map.json, act2_tainted_sun.json). The client's light update (1.4.0 0x3529e0, under
// ActLightSet) posts that event only in levels 40-46, so a map's eclipse changed nothing in HD and the 2.5D maps' biomes
// keep one look for every light period. This posts the same event for the local player while it stands in a map level
// whose act is dark, and takes it off on the eclipse's end, a level change out of the maps and the game's end. It reads
// only the client's own state, so a TCP/IP guest darkens from the host's packet too. No PluginSDK service reaches the
// renderer's visual events, so this is two engine calls, found by the native post site.

namespace {

namespace life = D2RL::Lifecycle;

// 1.4.0 0x352a6c: call the visual event bus (0x362360), then post {on, instant} to its TaintedSun signal at +0x468 (0x16e6a0)
constexpr char VisPostSite[] = "e8 ?? ?? ?? ?? 48 8d 54 24 60 40 88 74 24 60 40 88 6c 24 61 48 8d 88 68 04 00 00 e8 ?? ?? ?? ??";
sigscan::Entry VisBus {"VisEventBus", "levelfx", sigscan::Kind::Rip, 1, 5, VisPostSite};
sigscan::Entry VisTaintedSun {"VisTaintedSun", "levelfx", sigscan::Kind::Rip, 28, 32, VisPostSite};
sigscan::Entry* const VisSigs[] = {&VisBus, &VisTaintedSun};
constexpr uint64_t TaintedSunSignal = 0x468;

const D2RL::ThreadService* g_threads = nullptr;
// UI thread only
int32_t g_level = 0;
bool g_shown = false;
bool g_polling = false;

auto LocalEclipse() noexcept -> bool {
	using namespace d2r::rva;
	Unit* local = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
		d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	uint8_t* act = local != nullptr ? At<uint8_t*>(local, UnitAct) : nullptr;
	uint8_t* env = act != nullptr ? At<uint8_t*>(act, ActEnv) : nullptr;
	return env != nullptr && At<int32_t>(env, EnvEclipse) != 0;
}

// Posting is idempotent: the event's handler (0x7cada0) skips an on while it is active and an off while it is not
auto Show(bool on, bool instant) noexcept -> void {
	auto* bus = reinterpret_cast<uint8_t* (*)() noexcept>(VisBus.address)();
	if (bus == nullptr || *bus == 0) {
		return;  // no HD renderer (the native post checks the same byte, 0x298800)
	}
	const uint8_t event[2] = {static_cast<uint8_t>(on), static_cast<uint8_t>(instant)};
	reinterpret_cast<void (*)(void*, const uint8_t*) noexcept>(VisTaintedSun.address)(bus + TaintedSunSignal, event);
	if (on != g_shown) {
		plog::Info("level fx: map darkness %s in level %d", on ? "shown" : "cleared", g_level);
	}
	g_shown = on;
}

// Once per UI frame while the local player is in a map level: follows the act's eclipse (packet 0x53)
void Poll(const D2RL::PluginContext* context, void*) noexcept {
	g_polling = false;
	if (!IsMapLevel(g_level)) {
		return;
	}
	if (const bool dark = LocalEclipse(); dark != g_shown) {
		Show(dark, false);
	}
	g_polling = g_threads->runOnUiThread(context, Poll, nullptr) == D2RL::Threads::Result::Success;
}

void OnGameplay(const D2RL::PluginContext* context, const life::GameplayEvent* event, void*) noexcept {
	g_level = event->kind == life::GameplayEventKind::LevelChanged ? event->currentValue : 0;
	const bool map = IsMapLevel(g_level);
	// A new level's look starts at once. Only an event this part showed is taken off: D2R's own (Act II) stays.
	if (const bool dark = map && LocalEclipse(); dark || g_shown) {
		Show(dark, true);
	}
	if (map && !g_polling) {
		g_polling = g_threads->runOnUiThread(context, Poll, nullptr) == D2RL::Threads::Result::Success;
	}
}

}  // namespace

auto InstallMapDarkness(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	sigscan::Resolve(VisSigs, std::size(VisSigs), context->exeBase, nullptr, 0);
	for (const sigscan::Entry* e : VisSigs) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, reportSize, "off: signature %s %s", e->name, sigscan::StateText(e->state));
			return 0;
		}
	}
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		g_threads = nullptr;
		std::snprintf(report, reportSize, "off: no thread or lifecycle service");
		return 0;
	}
	for (const auto kind : {life::GameplayEventKind::LevelChanged, life::GameplayEventKind::GameLeft}) {
		const life::GameplayEventListener listener {.structSize = life::GameplayEventListenerSize, .kind = kind,
		                                            .callback = OnGameplay};
		life::ListenerHandle handle {};
		if (const auto r = lifecycle->registerGameplayEventListener(context, &listener, &handle); r != life::Result::Success) {
			std::snprintf(report, reportSize, "off: registerGameplayEventListener refused (result %d)", static_cast<int>(r));
			return 0;
		}
	}
	std::snprintf(report, reportSize, "map darkness: HD TaintedSun look at bus +0x%llx", static_cast<unsigned long long>(TaintedSunSignal));
	return 1;
}

// --- Table sounds of the sound packet (#3574) ----------------------------------------------------------------------
// D2R's client reads a player's packet 0x2c as a message id (0x106390, 0x106b70: up to 0x68, its own voice lines, UI
// sounds and gold) and drops any other, so the sounds.txt rows PD2 sends in it were silent. This plays those rows on the client that
// receives the packet, a TCP/IP guest too. The SDK has no sound service, so D2R's own player is called (as core-ui's hotkeys.cpp).

namespace {

namespace net = D2RL::Network;

constexpr int LastSoundMessage = 0xff;  // over D2R's last (0x65-0x68: a gold pickup), under the rows sent here (0x26d and up)
sigscan::Entry PlaySoundRow {"PlaySoundRow", "levelfx", sigscan::Kind::Code, 0, 0,
                             "40 55 56 57 41 56 41 57 48 8d 6c 24 d1 48 81 ec 00 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 0f 83 3d"};
sigscan::Entry* const SoundSigs[] = {&PlaySoundRow};
const D2RL::ThreadService* g_soundThreads = nullptr;

void PlayRow(const D2RL::PluginContext*, void* row) noexcept {
	reinterpret_cast<void (*)(int, void*, int, int, char) noexcept>(PlaySoundRow.address)(
		static_cast<int>(reinterpret_cast<intptr_t>(row)), nullptr, 0, 0, 0);
}

void OnSoundPacket(const D2RL::PluginContext* context, const net::ServerCommandEvent* event, void*) noexcept {
	D2RL::ServerCommands::PlaySoundCommand command {};
	if (event->size != sizeof(command)) {
		return;
	}
	std::memcpy(&command, event->bytes, sizeof(command));
	if (command.unitType == 0 && command.soundId > LastSoundMessage) {
		g_soundThreads->runOnUiThread(context, PlayRow, reinterpret_cast<void*>(static_cast<intptr_t>(command.soundId)));
	}
}

}  // namespace

auto InstallSoundRows(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	sigscan::Resolve(SoundSigs, std::size(SoundSigs), context->exeBase, nullptr, 0);
	const D2RL::NetworkService* network = nullptr;
	if (PlaySoundRow.state != sigscan::State::Ok || context->QueryService(&g_soundThreads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_soundThreads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceUnobserveServerCommandsFieldEnd)) {
		std::snprintf(report, reportSize, "off: no sound player (%s) or network service", sigscan::StateText(PlaySoundRow.state));
		return 0;
	}
	const net::ServerCommandObserverRegistration registration {
		.structSize = net::ServerCommandObserverRegistrationSize,
		.opcodes = D2RL::ServerCommands::MakeOpcodeMask(D2RL::ServerCommands::PlaySoundOpcode),
		.callback = OnSoundPacket};
	net::ServerCommandObserverHandle handle {};
	const auto r = network->observeServerCommands(context, &registration, &handle);
	std::snprintf(report, reportSize, "sounds.txt rows in packet 0x2c play (result %d)", static_cast<int>(r));
	return r == net::Result::Success;
}
