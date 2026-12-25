// core-ui: PD2's client-side engine features no companion covers, for PD2 Resurrected. Client-only (not Shared: a UI
// change must never force host and client to match) and NativeHooks; a mod-scoped plugin in <game>\mods\<mod>\d2rloader\plugins
// (ADR 0004, #1180). On a game image other than the one in rvas_*.h it loads, logs the stamp and leaves every part off.
//
// Parts: each feature file registers its own (toolkit part_registry.h); each has a one-word name for the log, the status
// command and core-ui-off.txt (<game>\mods\<mod>\d2rloader\config\core-ui-off.txt), which leaves listed parts out.
// (pictures: retired on loader 1.4, which keeps 4-character item codes in items.json keys and `cheat spawn` itself)
#include <D2RLPlugin/api.h>

#include "part_registry.h"
#include "crash_guard.h"
#include "entry_uses.h"
#include "image_gate.h"
#include "log.h"
#include "off_switch.h"
#include "pd2_engine.h"
#include "stash_tabs.h"
#include "whisper/whisper.h"

#include <cstdio>
#include <cstring>

#ifndef MODKIT_PLUGIN_NAME
#define MODKIT_PLUGIN_NAME "core-ui"
#endif
#ifndef MODKIT_PLUGIN_VERSION
#define MODKIT_PLUGIN_VERSION "0.10.0"
#endif

namespace {

constexpr const char* PluginName = MODKIT_PLUGIN_NAME;
constexpr const char* PluginVersion = MODKIT_PLUGIN_VERSION;

const D2RL::PluginContext* g_context = nullptr;
char g_selfPath[520] = "?";

constexpr D2RL::PluginInfo Info {
	.infoSize    = D2RL::PluginInfoSize,
	.abiVersion  = D2RL_PLUGIN_ABI_VERSION,
	.id          = MODKIT_PLUGIN_NAME,
	.name        = "PD2 Resurrected Core UI",
	.version     = MODKIT_PLUGIN_VERSION,
	.author      = "Synpoo",
	.description = "Project Diablo II client features (HD pictures of its 4-character item codes, its stack split, its item quantity display, legacy level palettes) for PD2 Resurrected.",
	.flags       = D2RL::PluginFlags::Client | D2RL::PluginFlags::NativeHooks,
};

auto StatusCommand(D2R::Game::Client* client, const D2RL::ConsoleCommandContext* command, void* userData) noexcept
	-> D2RL::ConsoleCommandResult {
	(void)client;
	(void)userData;
	if (command == nullptr || command->plugin == nullptr || g_context == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	char line[600];
	const char* args = command->args;
	while (args != nullptr && *args == ' ') {
		++args;
	}
	if (args != nullptr && std::strncmp(args, "stash", 5) == 0 && (args[5] == ' ' || args[5] == '\0')) {
		args += args[5] == ' ' ? 6 : 5;
		while (*args == ' ') {
			++args;
		}
		const bool ok = stash_tabs::Console(args, line, sizeof(line));
		command->plugin->WriteConsoleMessage(line);
		plog::Info("%s", line);
		return ok ? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
	}
	char image[200];
	build_guard::Describe(image, sizeof(image), build_guard::ImageStamp(static_cast<uintptr_t>(g_context->exeBase)), D2RL::GetBuildVersion(g_context), image_gate::Policy);
	std::snprintf(line, sizeof(line), "%s %s | %s | mod %s | file %s", PluginName, PluginVersion, image,
	              g_context->activeMod != nullptr ? g_context->activeMod : "?", g_selfPath);
	command->plugin->WriteConsoleMessage(line);
	if (off_switch::Words()[0] != '\0') {
		std::snprintf(line, sizeof(line), "off-file: %s", off_switch::Words());
		command->plugin->WriteConsoleMessage(line);
	}
	size_t count = 0;
	const parts::Part* list = parts::Parts(&count);
	parts::WriteStatus(list, count, command);
	size_t counterCount = 0;
	const parts::CountersFn* counters = parts::Counters(&counterCount);
	for (size_t i = 0; i < counterCount; ++i) {
		counters[i](line, sizeof(line));
		command->plugin->WriteConsoleMessage(line);
		plog::Info("%s", line);
	}
	return D2RL::ConsoleCommandResult::Handled;
}

}  // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* {
	return &Info;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) {
		return false;
	}
	g_context = context;
	plog::Init(context, PluginName);
	crash_guard::Install(PluginVersion, context->exeBase);
	if (D2RL::GetPluginPath(context) != nullptr) {
		std::snprintf(g_selfPath, sizeof(g_selfPath), "%ls", D2RL::GetPluginPath(context));
	}
	char image[200];
	build_guard::Describe(image, sizeof(image), build_guard::ImageStamp(static_cast<uintptr_t>(context->exeBase)), D2RL::GetBuildVersion(context), image_gate::Policy);
	plog::Info("%s loaded (mod %s, %s, file %s)", PluginVersion, context->activeMod != nullptr ? context->activeMod : "?",
	           image, g_selfPath);
	off_switch::Read(context->pluginConfigPath);
	if (off_switch::Words()[0] != '\0') {
		plog::Info("%s-off.txt leaves out: %s", PluginName, off_switch::Words());
	}
	pd2::whisper::Claim(context);  // outside the image gate and the off list, see whisper/whisper.h
	size_t count = 0;
	parts::Part* list = parts::Parts(&count);
	if (parts::RegistryOverflowed()) {
		plog::Warn("parts registry full: some parts or counters are not registered");
	}
	image_gate::InstallAll(list, count, context, PluginName, image_gate::Bind(context->exeBase), pd2r::EntriesOk);
	return context->RegisterConsoleCommand(PluginName, StatusCommand, "PD2 Resurrected Core UI: its parts and counters.");
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
	pd2::whisper::Stop();
	crash_guard::Remove();
	g_context = nullptr;
}
