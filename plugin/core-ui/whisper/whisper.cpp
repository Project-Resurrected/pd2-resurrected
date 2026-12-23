// Account whispers (#3567): the commands, the worker that talks to the launcher's pipe, and the UI thread that shows lines.
#include "whisper.h"
#include "pipe_client.h"
#include "whisper_chat.h"
#include "whisper_link.h"

#include "log.h"
#include "off_switch.h"
#include "part_registry.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/threads.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <random>
#include <thread>

namespace pd2::whisper {
namespace {

namespace life = D2RL::Lifecycle;

const D2RL::PluginContext* g_context {};
const D2RL::ChatCommandService* g_commands {};
const D2RL::ThreadService* g_threads {};
Link g_link;
Chat g_chat;
wchar_t g_path[128] {};
std::thread* g_worker {};
std::mutex g_wakeLock;
std::condition_variable g_wake;
bool g_typed = false, g_stop = false;  // under g_wakeLock
std::atomic<bool> g_inGame {false}, g_scheduled {false};
std::atomic<uint64_t> g_session {0};

void OnUi(const D2RL::PluginContext*, void*) noexcept {
	g_scheduled = false;
	Shown shown;
	while (g_inGame && g_link.Take(shown)) {  // left the game: the lines wait for the next one
		for (const auto& line : shown.lines) g_chat.Show(line, shown.colour);
		g_link.Displayed(shown);
	}
}

auto Schedule() noexcept -> bool {
	if (!g_chat.Ready() || !g_threads) return false;
	if (g_scheduled.exchange(true)) return true;
	if (g_threads->runOnUiThread(g_context, OnUi, nullptr) == D2RL::Threads::Result::Success) return true;
	g_scheduled = false;
	return false;
}

// The same id on every retry, so the service never stores one whisper twice.
auto NewId() -> std::string {
	std::random_device random;
	char id[33];
	std::snprintf(id, sizeof(id), "%08x%08x%08x%08x", random(), random(), random(), random());
	return id;
}

void OnCommand(const D2RL::PluginContext* context, const char* args, void* reply) noexcept {
	std::string reason = g_link.Typed(reply != nullptr, args ? args : "", NewId());
	if (reason.empty()) {
		std::lock_guard lock(g_wakeLock);
		g_typed = true;
		g_wake.notify_one();
		return;
	}
	if (g_chat.Ready() && g_inGame) {
		g_link.Say(reason);
		if (Schedule() || !g_link.Unsay(reason)) return;  // one way or the other, never both
	}
	g_commands->reply(context, reason.c_str());  // best effort: seen to succeed without showing
}

void Work() noexcept {
	for (;;) {
		{
			std::unique_lock lock(g_wakeLock);
			g_wake.wait_for(lock, std::chrono::milliseconds(500), [] { return g_typed || g_stop; });
			if (g_stop) return;
			g_typed = false;
		}
		g_link.Step(g_inGame, [](std::string_view request, char* reply, size_t cap, bool& gone) -> size_t {
			return pipe::Call(g_path, request.data(), static_cast<DWORD>(request.size()), reply, static_cast<DWORD>(cap), &gone);
		});
		if (g_inGame && g_link.HasMail()) Schedule();
	}
}

void OnSession(const D2RL::PluginContext*, const life::GameplayEvent* event, void*) noexcept {
	if (event->kind == life::GameplayEventKind::LocalPlayerReady) {
		g_session = event->sessionGeneration;
		g_inGame = true;
	} else if (event->sessionGeneration >= g_session) {  // Recreate Game can send the old game's leave late
		g_inGame = false;
	}
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::LifecycleService* lifecycle {};
	if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		g_threads = nullptr;
		std::snprintf(report, size, "off: thread or lifecycle service missing");
		return;
	}
	for (const auto kind : {life::GameplayEventKind::LocalPlayerReady, life::GameplayEventKind::GameLeft}) {
		const life::GameplayEventListener listener {.structSize = life::GameplayEventListenerSize, .kind = kind, .callback = OnSession};
		life::ListenerHandle handle = life::InvalidHandle;
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != life::Result::Success) {
			std::snprintf(report, size, "off: a listener was refused");
			return;
		}
	}
	if (const char* missing = g_chat.Find(context->exeBase)) {
		std::snprintf(report, size, "off: %s not found in this game version; /w and /r say so", missing);
		return;
	}
	char name[96] {};
	const DWORD n = GetEnvironmentVariableA("PD2R_CHAT_PIPE", name, sizeof(name));
	if (n == 0 || n >= sizeof(name) || !pipe::Path({name, n}, "pd2r-chat-", g_path)) {
		g_link.Set(State::NoPipe);
		std::snprintf(report, size, "on, %s", n == 0 ? "no launcher pipe: /w and /r say so" : "invalid launcher pipe name");
		return;
	}
	g_link.Set(State::Ready);
	try {
		g_worker = new std::thread(Work);
	} catch (...) {
		g_link.Set(State::NoPipe);
		std::snprintf(report, size, "on, no worker thread: /w and /r say so");
		return;
	}
	std::snprintf(report, size, "on");
}

parts::PartReg g_part(170, "whisper", Install);

}  // namespace

void Claim(const D2RL::PluginContext* context) noexcept {
	g_context = context;
	if (off_switch::Off("whisper")) g_link.Set(State::SwitchedOff);
	if (context->QueryService(&g_commands) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasChatCommandServiceField(g_commands, D2RL::ChatCommandServiceRequiredSize)) {
		plog::Warn("whisper: no chat command service: /w and /r are not claimed");
		return;
	}
	// Success does not prove a command reaches us: D2R's own names win, so the mod's whisper.json and reply.json give them up.
	// D2R rewrites its own /reply to "/w <last Battle.net whisperer>", so a player's text would become the username.
	// The last rows are D2R's names in Polish, Spanish and Portuguese. A name must be ASCII, so the Chinese ones stay in the JSON.
	static bool reply = true;
	const struct { const char* name; void* user; } commands[] = {
		{"w", nullptr}, {"pm", nullptr}, {"whisper", nullptr}, {"r", &reply}, {"reply", &reply},
		{"szepnij", nullptr}, {"susurrar", nullptr}, {"sussurrar", nullptr}, {"odpisz", &reply}, {"responder", &reply}};
	for (const auto& c : commands) {
		const auto result = g_commands->registerCommand(context, c.name, OnCommand, c.user);
		if (result != D2RL::ChatCommands::Result::Success) plog::Warn("whisper: /%s refused (%u)", c.name, static_cast<unsigned>(result));
	}
}

void Stop() noexcept {
	{
		std::lock_guard lock(g_wakeLock);
		g_stop = true;
	}
	g_wake.notify_all();
	if (g_worker) {
		g_worker->join();
		delete g_worker;
		g_worker = nullptr;
	}
}

}  // namespace pd2::whisper
