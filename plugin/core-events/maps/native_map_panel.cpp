// #2724: restore Cartographer's map text in the HUDWarnings Terror Zone field for native maps.
// WidgetService supplies the text and visibility operations. The game rebuilds both during its update,
// so apply them after that update and position the warning stack as the native layout does.
// HUD contract: Cartographer RE note 30, verified against the Loader 1.4.0 image (0x69a774a9).
#include "native_map_sync.h"

#include "calib.h"
#include "log.h"
#include "native_area.h"
#include "native_map.h"
#include "native_stats.h"
#include "part_registry.h"
#include "property_ids.h"
#include "sig_hook.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#define NOMINMAX
#include <windows.h>

namespace native_map_panel {

namespace {

using d2r::At;
using D2RL::Widgets::InvalidHandle;
using D2RL::Widgets::Result;
using D2RL::Widgets::WidgetHandle;
using Route = native_stats::Route;
static_assert(ItemQuantity == d2r::rva::StatItemQuantity);

constexpr size_t HudChildren = 0x58, HudChildCount = 0x60;
constexpr size_t HudInfo = 0x170, HudZone = 0x180, HudHostile = 0x188, HudDurability = 0x190;
constexpr size_t WidgetParent = 0x30, WidgetVisible = 0x51, WidgetScale = 0x80;
constexpr size_t MaxLines = 28;  // Cartographer: 12 monster properties and 16 player properties

using HudUpdate = void (*)(void*) noexcept;
using WidgetSize = void* (*)(void*, D2RL::Widgets::Rect*) noexcept;
using WidgetMove = void (*)(void*, const int32_t*) noexcept;
HudUpdate g_update = nullptr;
WidgetSize g_size = nullptr;
WidgetMove g_move = nullptr;
const int32_t* g_screenShift = nullptr;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::LocalizationService* g_localization = nullptr;
std::atomic<bool> g_on {false};
std::atomic<uint32_t> g_shown {0};

calib::Txt g_statCost;
int g_nameColumn, g_funcColumn, g_positionColumn, g_positiveColumn, g_negativeColumn, g_suffixColumn;

int32_t g_level = -1;  // UI thread only
uint64_t g_textRevision = 0;
std::string g_text;
void* g_hudObject = nullptr;
WidgetHandle g_hud = InvalidHandle, g_wrapper = InvalidHandle, g_label = InvalidHandle;

auto Localize(std::string_view key) -> std::string {
	if (key.empty()) {
		return {};
	}
	char text[512] {};
	uint32_t required = 0;
	if (g_localization->getStringByKey(g_context, ("d2r:" + std::string(key)).c_str(), text, sizeof text, &required) !=
	    D2RL::Localization::Result::Success) {
		return {};
	}
	std::string result(text);
	StripHudColors(result);
	return result;
}

auto Number(int32_t value, bool sign, bool percent = false) -> std::string {
	return (sign && value >= 0 ? "+" : "") + std::to_string(value) + (percent ? "%" : "");
}

// The map descriptions use one numeric substitution or a localized label and a number.
auto PropertyText(const Stat& stat) -> std::string {
	const size_t id = static_cast<size_t>(stat.id);
	const auto func = g_statCost.Cell(id, g_funcColumn);
	const auto key = g_statCost.Cell(id, stat.value < 0 ? g_negativeColumn : g_positiveColumn);
	std::string label = Localize(key);
	const std::string suffix = Localize(g_statCost.Cell(id, g_suffixColumn));
	if (!suffix.empty()) {
		label = suffix;
	}
	for (const auto token : {std::string_view("%+d"), std::string_view("%d"), std::string_view("%i")}) {
		const size_t at = label.find(token);
		if (at != std::string::npos) {
			const bool alreadySigned = at != 0 && label[at - 1] == '+';
			label.replace(at - (alreadySigned ? 1 : 0), token.size() + (alreadySigned ? 1 : 0),
			              Number(stat.value, alreadySigned || token == "%+d"));
			for (size_t percent = label.find("%%"); percent != std::string::npos; percent = label.find("%%", percent + 1)) {
				label.erase(percent, 1);
			}
			return label;
		}
	}
	if (label.empty()) {
		if (func.empty()) {  // hidden components such as cold and poison duration
			return {};
		}
		label = g_statCost.Cell(id, g_nameColumn);
		std::replace(label.begin(), label.end(), '_', ' ');
	}
	const auto position = g_statCost.Cell(id, g_positionColumn);
	if (position == "0" || func == "3") {
		return label;
	}
	const std::string number = Number(stat.value, func != "2" && func != "7", func == "2" || func == "4" || func == "7" || func == "8");
	if (position == "2" && suffix.empty()) {
		if (!label.empty() && label.back() == ':') {
			label.pop_back();
		}
		return label + " " + number;
	}
	return number + " " + label;
}

// The area level is core-ui's zone info row (#2194), not a line here.
auto Format(const sync::Properties& map) -> std::string {
	std::string text;
	std::array<std::string, MaxStats> monsters, players;
	std::array<Stat, MaxStats> properties;
	size_t propertyCount = 0;
	size_t monsterCount = 0, playerCount = 0;
	int32_t density = 0, rarity = 0;
	for (size_t i = 0; i < map.count; ++i) {
		const Stat& stat = map.stats[i];
		const auto routed = DisplayRoute(stat);
		if (routed.route == Route::Area && routed.stat == native_area::AreaLevel) {
			continue;
		}
		if (routed.route == Route::Area && routed.stat == native_area::Density) {
			density = routed.value;
		} else if (routed.route == Route::Area && routed.stat == native_area::Rarity) {
			rarity = routed.value;
		} else if (ShowsRoll(routed, map.identified != 0)) {
			// Old and native map rolls can both carry the same modifier, particularly Magic Find.
			const auto end = properties.begin() + propertyCount;
			const auto match = std::find_if(properties.begin(), end, [&](const Stat& prior) { return SameProperty(stat, prior); });
			if (match == end) {
				properties[propertyCount++] = stat;
			} else {
				match->value += stat.value;
			}
		}
	}
	for (size_t i = 0; i < propertyCount; ++i) {
		const Stat& stat = properties[i];
		if (std::string line = PropertyText(stat); !line.empty()) {
			if (DisplayRoute(stat).route == Route::Player) {
				players[playerCount++] = std::move(line);
			} else {
				monsters[monsterCount++] = std::move(line);
			}
		}
	}
	size_t remaining = MaxLines;
	const auto append = [&text, &remaining](const auto& lines, size_t count) {
		for (size_t i = 0; i < count && remaining != 0; ++i, --remaining) {
			text += '\n' + lines[i];
		}
	};
	if (monsterCount != 0 || density != 0 || rarity != 0) {
		text += "\nMonsters have";
		append(monsters, monsterCount);
		if (density != 0) {
			text += '\n' + Number(density, true, true) + " Monster Density";
		}
		if (rarity != 0) {
			text += "\nMonster Rarity " + Number(rarity, true, true);
		}
	}
	if (playerCount != 0 && remaining != 0) {
		text += "\nPlayers have";
		append(players, playerCount);
	}
	if (monsterCount + playerCount > MaxLines) {
		text += "\nand " + std::to_string(monsterCount + playerCount - MaxLines) + " more";
	}
	return text.empty() ? text : text.substr(1);  // every line was added with a leading newline
}

void ReleaseWidgets() noexcept {
	for (WidgetHandle handle : {g_label, g_wrapper, g_hud}) {
		if (handle != InvalidHandle) {
			g_widgets->releaseHandle(g_context, handle);
		}
	}
	g_label = g_wrapper = g_hud = InvalidHandle;
	g_hudObject = nullptr;
}

void OnGame(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	sync::Travel(true);
	g_level = -1;
	ReleaseWidgets();
}

void OnLevel(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	sync::Travel(false);
	g_level = event->currentValue;
}

auto CurrentText() -> const std::string& {
	if (!native_map::IsNativeMapLevel(g_level)) {
		g_text.clear();
		return g_text;
	}
	sync::Properties map;
	if (sync::Read(g_level, g_textRevision, map)) {
		g_text = Format(map);
	}
	return g_text;
}

auto FindWidgets(void* self) noexcept -> bool {
	if (self == g_hudObject) {
		return true;
	}
	ReleaseWidgets();
	if (g_widgets->findPanel(g_context, "HUDWarnings", &g_hud) != Result::Success ||
	    g_widgets->findWidget(g_context, g_hud, "TerrorZoneInfoTextWrapper", &g_wrapper) != Result::Success ||
	    g_widgets->findWidget(g_context, g_wrapper, "TerrorZoneInfoText", &g_label) != Result::Success) {
		ReleaseWidgets();
		return false;
	}
	g_hudObject = self;
	return true;
}

void Draw(void* self, const char* text) noexcept {
	__try {
		void* zone = At<void*>(self, HudZone);
		void* wrapper = zone != nullptr ? At<void*>(zone, WidgetParent) : nullptr;
		const auto* children = At<void**>(self, HudChildren);
		const size_t count = At<size_t>(self, HudChildCount);
		if (wrapper == nullptr || children == nullptr || count > 64 || std::find(children, children + count, wrapper) == children + count) {
			return;
		}
		if (!FindWidgets(self) || g_widgets->setText(g_context, g_label, text) != Result::Success ||
		    g_widgets->setWidgetVisible(g_context, g_label, true) != Result::Success ||
		    g_widgets->setWidgetVisible(g_context, g_wrapper, true) != Result::Success) {
			ReleaseWidgets();
			return;
		}
		const void* info = At<void*>(self, HudInfo);
		const void* hostile = At<void*>(self, HudHostile);
		const void* durability = At<void*>(self, HudDurability);
		int32_t y = 0;
		for (size_t i = 0; i < count; ++i) {
			void* child = children[i];
			if (child == nullptr || (!At<bool>(child, WidgetVisible) && child != durability &&
			    !(child == hostile && info != nullptr && !At<bool>(info, WidgetVisible)))) {
				continue;
			}
			D2RL::Widgets::Rect bounds {};
			g_size(child == wrapper ? zone : child, &bounds);
			const float scale = At<float>(child, WidgetScale);
			const int32_t position[] = {-static_cast<int32_t>(bounds.width * scale), y};
			if (child == wrapper && bounds.height > 0 && At<bool>(zone, WidgetVisible)) {
				++g_shown;
			}
			g_move(child, position);
			y += static_cast<int32_t>(bounds.height * scale);
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		g_on = false;
		plog::Error("native map panel: unexpected HUD layout; map display disabled");
	}
}

void OnHudUpdate(void* self) noexcept {
	g_update(self);
	if (!g_on.load(std::memory_order_relaxed) || (*g_screenShift & 1) != 0) {
		return;
	}
	try {
		const std::string& text = CurrentText();
		if (!text.empty()) {
			Draw(self, text.c_str());
		}
	} catch (...) {
		g_on = false;
		plog::Error("native map panel: could not format the map properties");
	}
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (lifecycle service missing)");
		return;
	}
	using Kind = D2RL::Lifecycle::GameplayEventKind;
	const D2RL::Lifecycle::GameplayEventListener listeners[] = {
		{.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = Kind::GameJoined, .callback = OnGame},
		{.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = Kind::GameLeft, .callback = OnGame},
		{.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = Kind::LevelChanged, .callback = OnLevel},
	};
	for (const auto& listener : listeners) {
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
			std::snprintf(report, size, "FAILED (a gameplay listener was refused)");
			return;
		}
	}
	sync::Install(context);
	if (context->QueryService(&g_widgets) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceReleaseHandleFieldEnd) ||
	    context->QueryService(&g_localization) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLocalizationServiceField(g_localization, D2RL::LocalizationServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (widget or localization service missing)");
		return;
	}
	try {
		std::string table;
		if (!propids::ReadExcel(context, L"itemstatcost.txt", &table) || !g_statCost.Parse(std::move(table))) {
			std::snprintf(report, size, "FAILED (cannot read itemstatcost.txt)");
			return;
		}
		g_nameColumn = g_statCost.Column("Stat");
		g_funcColumn = g_statCost.Column("descfunc");
		g_positionColumn = g_statCost.Column("descval");
		g_positiveColumn = g_statCost.Column("descstrpos");
		g_negativeColumn = g_statCost.Column("descstrneg");
		g_suffixColumn = g_statCost.Column("descstr2");
	} catch (...) {
		std::snprintf(report, size, "FAILED (cannot load map property descriptions)");
		return;
	}
	uint64_t sizeRva = 0, moveRva = 0, shiftRva = 0;
	if (sigscan::ScanUnique(context->exeBase, "40 53 48 83 EC 30 80 79 52 00 48 8B DA 74 2A 48 8B 49 30 48 8D 54 24 20 E8 ?? ?? ?? ?? 33 C0 48 89 03 8B 44 24 28 89 43 08 8B 44 24 2C 89 43 0C 48 8B C3 48 83 C4 30 5B C3 0F 10 41", 0, &sizeRva) != 1 ||
	    sigscan::ScanUnique(context->exeBase, "48 89 5C 24 10 57 48 83 EC 20 80 79 52 00 48 8B FA 48 8B D9 74 14 48 8D 4C 24 30 C6 44 24 30 00 E8 ?? ?? ?? ?? 84 C0 74 01 CC 48 8B 07 89 43 70 48 C1", 0, &moveRva) != 1 ||
	    sigscan::ScanUnique(context->exeBase, "48 83 EC 38 44 8B 0D ?? ?? ?? ?? 41 8B C1 99 89 0D ?? ?? ?? ?? 83 E2 03 44 8D 14 02 41 C1 FA 02", 0, &shiftRva) != 1) {
		std::snprintf(report, size, "FAILED (HUD layout signatures missing or ambiguous)");
		return;
	}
	g_size = reinterpret_cast<WidgetSize>(context->exeBase + sizeRva);
	g_move = reinterpret_cast<WidgetMove>(context->exeBase + moveRva);
	const auto* shiftInstruction = reinterpret_cast<const uint8_t*>(context->exeBase + shiftRva + 15);
	int32_t displacement = 0;
	std::memcpy(&displacement, shiftInstruction + 2, sizeof displacement);
	g_screenShift = reinterpret_cast<const int32_t*>(shiftInstruction + 6 + displacement);

	constexpr uint8_t entry[] = {0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57};
	if (!sigscan::HookBySignature(context, "HudWarningsUpdate",
	                             "48 89 5C 24 18 48 89 74 24 20 55 57 41 54 41 56 41 57 48 8D 6C 24 C9 48 81 EC 90 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 1F 48 8B F1 B9 0A 00 00 00",
	                             0, entry, sizeof entry, OnHudUpdate, &g_update)) {
		std::snprintf(report, size, "FAILED (HUD update hook refused)");
		return;
	}
	g_on = true;
	std::snprintf(report, size, "native map properties replace the Terror Zone HUD text");
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "native map panel: %u HUD updates", g_shown.load());
}

sigscan::Entry* const Uses[] = {&d2r::sig::ItemTestFlag, &d2r::sig::RecordOffsets};
parts::PartReg r390(390, "nativemappanel", Install, Uses);
parts::CountersReg c390(390, Counters);

}  // namespace

}  // namespace native_map_panel
