// Account whispers (#3567), global chat and notices (#3597): the commands, the worker that talks to
// the launcher's pipe, and the UI thread that shows lines.
#include "whisper.h"
#include "chat_line.h"
#include "pipe_client.h"
#include "whisper_banner.h"
#include "whisper_chat.h"
#include "whisper_link.h"

#include "log.h"
#include "off_switch.h"
#include "part_registry.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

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
const D2RL::WidgetService* g_widgets {};
const D2RL::PluginCommunicationService* g_plugins {};
Link g_link;
Chat g_chat;
Banner g_banner;
wchar_t g_path[128] {};
std::thread* g_worker {};
std::mutex g_wakeLock;
std::condition_variable g_wake;
bool g_typed = false, g_stop = false;  // under g_wakeLock
std::atomic<bool> g_inGame {false}, g_scheduled {false};
std::atomic<uint64_t> g_session {0};

// core-rules can load after this plugin, or not at all.
using Rules = D2RL::PluginCommunication::ServiceLease<chat::LineService>;
auto AcquireRules() noexcept -> Rules {
	Rules rules;
	if (g_plugins)
		D2RL::PluginCommunication::Acquire(g_context, g_plugins, "core-rules", chat::LineServiceName, 1, sizeof(chat::LineService), &rules);
	return rules;
}

void Show(const std::string& text, const Shown& shown) noexcept {
	struct Line {
		const std::string& text;
		uint32_t colour;
	} line {text, shown.colour};
	const auto show = [](void* arg) noexcept {
		const auto& l = *static_cast<const Line*>(arg);
		g_chat.Show(l.text, l.colour);
	};
	if (!shown.badge.empty())
		if (const auto rules = AcquireRules()) return rules->badged(shown.badge.c_str(), show, &line);
	show(&line);
}

// Only the HD layout has the group: in legacy graphics a notice shows in chat only. None of its widgets takes input.
void ShowBanner() noexcept {
	using D2RL::Widgets::Result;
	const auto notice = g_banner.Next(std::chrono::steady_clock::now());
	D2RL::Widgets::WidgetHandle panel {}, group {}, gold {}, red {}, hud {};
	if (!notice || !g_widgets || g_widgets->findPanel(g_context, "HUDMessagePanel", &panel) != Result::Success ||
	    g_widgets->findWidget(g_context, panel, "PD2RBanner", &group) != Result::Success ||
	    g_widgets->findWidget(g_context, panel, "PD2RBannerText", &gold) != Result::Success ||
	    g_widgets->findWidget(g_context, panel, "PD2RBannerUrgent", &red) != Result::Success) return;
	if (!notice->text.empty()) {
		g_widgets->setText(g_context, notice->urgent ? red : gold, notice->text.c_str());
		g_widgets->setWidgetVisible(g_context, gold, !notice->urgent);
		g_widgets->setWidgetVisible(g_context, red, notice->urgent);
		// The chat panel has no size, so nothing in it can be anchored to the centre. The HUD panel is: take it from there.
		// Without it the layout's own place stays, the centre of a 16:9 screen.
		D2RL::Widgets::Rect local {};
		D2RL::Widgets::ScreenRect bar {}, own {};
		if (g_widgets->findPanel(g_context, "HUDPanel", &hud) == Result::Success &&
		    g_widgets->getWidgetScreenRect(g_context, hud, &bar) == Result::Success &&
		    g_widgets->getWidgetScreenRect(g_context, group, &own) == Result::Success &&
		    g_widgets->getWidgetRect(g_context, group, &local) == Result::Success && own.width > 0) {
			const float centre = (bar.x + bar.width / 2 - own.x) * static_cast<float>(local.width) / own.width;
			local.x += static_cast<int32_t>(centre) - local.width / 2;
			g_widgets->setWidgetRect(g_context, group, &local);
		}
	}
	g_widgets->setWidgetVisible(g_context, group, !notice->text.empty());
}

void OnUi(const D2RL::PluginContext*, void*) noexcept {
	g_scheduled = false;
	Shown shown;
	while (g_inGame && g_link.Take(shown)) {  // left the game: the lines wait for the next one
		for (const auto& line : shown.lines) Show(line, shown);
		if (!shown.banner.empty()) g_banner.Push({shown.banner, shown.colour == UrgentColour});
		g_link.Displayed(shown);
	}
	if (g_inGame) ShowBanner();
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

void OnCommand(const D2RL::PluginContext* context, const char* args, void* command) noexcept {
	std::string reason = g_link.Typed(*static_cast<const Command*>(command), args ? args : "", NewId());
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
	uint64_t session = 0;
	auto mode = ProgressMode::Unknown;  // the character's, asked for once in each game
	int waited = 0;                     // half seconds in this game without it
	for (;;) {
		{
			std::unique_lock lock(g_wakeLock);
			g_wake.wait_for(lock, std::chrono::milliseconds(500), [] { return g_typed || g_stop; });
			if (g_stop) return;
			g_typed = false;
		}
		const bool inGame = g_inGame;
		if (!inGame || session != g_session) mode = ProgressMode::Unknown;
		session = g_session;
		if (inGame && mode == ProgressMode::Unknown)
			if (const auto rules = AcquireRules()) mode = rules->mode();
		g_link.SetMode(mode);
		waited = inGame && mode == ProgressMode::Unknown ? waited + 1 : 0;
		// A version 1 poll would acknowledge past global lines that it cannot see: give the mode a moment first.
		g_link.Step(inGame && (waited == 0 || waited > 10), [](std::string_view request, char* reply, size_t cap, bool& gone) -> size_t {
			return pipe::Call(g_path, request.data(), static_cast<DWORD>(request.size()), reply, static_cast<DWORD>(cap), &gone);
		});
		if (g_inGame && (g_link.HasMail() || g_banner.Due(std::chrono::steady_clock::now()))) Schedule();
	}
}

void OnSession(const D2RL::PluginContext*, const life::GameplayEvent* event, void*) noexcept {
	if (event->kind == life::GameplayEventKind::LocalPlayerReady) {
		g_session = event->sessionGeneration;
		g_inGame = true;
	} else if (event->sessionGeneration >= g_session) {  // Recreate Game can send the old game's leave late
		g_inGame = false;
		g_banner.Clear();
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
	if (context->QueryService(&g_plugins) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasPluginCommunicationServiceField(g_plugins, D2RL::PluginCommunicationServiceRequiredSize)) g_plugins = nullptr;
	if (context->QueryService(&g_widgets) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd)) g_widgets = nullptr;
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
	std::snprintf(report, size, "%s", g_widgets ? "on" : "on, no widget service: notices show in chat only");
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
	// A name must be ASCII, so D2R's Chinese ones stay in the JSON.
	for (const auto& c : Commands) {
		const auto result = g_commands->registerCommand(context, c.name, OnCommand, const_cast<Command*>(&c));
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
