// Account whispers (#3567), global chat and notices (#3597): the commands, the worker that talks to
// the launcher's pipe, and the UI thread that shows lines.
#include "whisper.h"
#include "chat_line.h"
#include "pipe_client.h"
#include "whisper_chat.h"
#include "whisper_link.h"
#include "whisper_toast.h"

#include "log.h"
#include "off_switch.h"
#include "pad_panel.h"
#include "part_registry.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/overlay.h>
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
Toast g_toast;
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

// A text box's own copy of its style, which it reads again on every draw: alpha of the text and of its shadow, 0 to 255.
// The SDK sets no alpha. The signature is that read in TextBoxWidget::Draw and holds the style's offset (95032: 0x86d489).
sigscan::Entry StyleSite {"TextBoxStyle", "whisper", sigscan::Kind::Code, 0, 0,
    "8b 97 b0 00 00 00 4c 8d 87 b4 00 00 00 48 8d 4c 24 50 4c 89 b4 24 f8 01 00 00 e8"};
constexpr size_t TextAlpha = 0xb4 + 0x14, ShadowAlpha = 0xb4 + 0x84;
constexpr float Shadow = 200;  // $DefaultDropShadow
bool g_fade = false;

void SetAlpha(const char* panel, const char* name, float alpha) noexcept {
	void* parent = g_fade ? reinterpret_cast<void* (*)(const char*) noexcept>(pad_panel::FetchPanel.address)(panel) : nullptr;
	auto* box = parent ? reinterpret_cast<uint8_t* (*)(void*, const char*) noexcept>(pad_panel::FindChild.address)(parent, name) : nullptr;
	if (!box) return;
	*reinterpret_cast<int32_t*>(box + TextAlpha) = static_cast<int32_t>(255 * alpha);
	*reinterpret_cast<int32_t*>(box + ShadowAlpha) = static_cast<int32_t>(Shadow * alpha);
}

// UI thread. The panel of the area names holds the toast, as the game keeps it centred at any size. Only the HD one does:
// in legacy graphics a notice shows in chat only.
void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	using D2RL::Widgets::Result;
	const auto toast = g_toast.Tick(std::chrono::steady_clock::now());
	if (!toast) return;
	const char *const panelName = "HUDLevelNames", *const name = toast->urgent ? "PD2RToastUrgent" : "PD2RToast";
	D2RL::Widgets::WidgetHandle panel {}, box {};
	if (g_widgets->findPanel(g_context, panelName, &panel) != Result::Success ||
	    g_widgets->findWidget(g_context, panel, name, &box) != Result::Success) return;
	SetAlpha(panelName, name, toast->alpha);
	if (!toast->text.empty()) g_widgets->setText(g_context, box, toast->text.c_str());
	if (!toast->text.empty() || toast->last) g_widgets->setWidgetVisible(g_context, box, !toast->last);
}

void OnUi(const D2RL::PluginContext*, void*) noexcept {
	g_scheduled = false;
	Shown shown;
	while (g_inGame && g_link.Take(shown)) {  // left the game: the lines wait for the next one
		for (const auto& line : shown.lines) Show(line, shown);
		if (!shown.banner.empty()) g_toast.Push(shown.banner, shown.colour == UrgentColour);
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
		if (g_inGame && g_link.HasMail()) Schedule();
	}
}

void OnSession(const D2RL::PluginContext*, const life::GameplayEvent* event, void*) noexcept {
	if (event->kind == life::GameplayEventKind::LocalPlayerReady) {
		g_session = event->sessionGeneration;
		g_inGame = true;
	} else if (event->sessionGeneration >= g_session) {  // Recreate Game can send the old game's leave late
		g_inGame = false;
		g_toast.Clear();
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
	const D2RL::OverlayService* overlay {};
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi, .callback = OnFrame};
	D2RL::Overlay::CallbackHandle handle = D2RL::Overlay::InvalidCallbackHandle;
	sigscan::Entry* const sites[] = {&StyleSite, &pad_panel::FetchPanel, &pad_panel::FindChild};
	sigscan::Resolve(sites, std::size(sites), context->exeBase, nullptr, 0);
	g_fade = std::all_of(std::begin(sites), std::end(sites), [](const auto* site) { return site->state == sigscan::State::Ok; });
	const bool toast = context->QueryService(&g_widgets) == D2RL::ServiceQueryResult::Success &&
	                   D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceSetTextFieldEnd) &&
	                   context->QueryService(&overlay) == D2RL::ServiceQueryResult::Success &&
	                   D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceRequiredSize) &&
	                   overlay->registerFrameCallback(context, &frame, &handle) == D2RL::Overlay::Result::Success;
	std::snprintf(report, size, "%s", !toast ? "on, no widget or overlay service: notices show in chat only" : g_fade ? "on" : "on, notices do not fade");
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
