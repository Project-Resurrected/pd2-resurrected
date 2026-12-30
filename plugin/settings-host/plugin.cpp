// aa-settings-host: the settings host Pyre-Flies' companions look for (provider plugin id "aa-settings-host", service
// "settings" v1, event "ready" v1). The id is theirs and must match. Load order does not matter:
// a client that loads first waits for "ready". No public plugin provides it, so without this one their Options rows never show (#2237).
// Client-only, no hook; it keeps the ADR 0004 image gate.
//
// D2RLoader 1.3.1's WidgetService ends at getInputText: no widget text can change and no dropdown or toggle can be
// read or set. So the rows are static layout rows (gameplayoptionspanelhd.json, names from rows.h). A toggle row is a
// checkbox button whose ticked art this plugin shows and hides. A dropdown row is D2R's own DropdownListWidget with
// static states (rows.h); no SDK call reads or sets its pick, so this plugin calls D2R's panel fetch, child find and
// dropdown select, found by signature, and reads the picked state from the widget. A missing signature leaves the
// dropdowns off. Sliders need runtime text: refused (Unavailable), toml-only. Status rows are accepted, never shown.
// A click applies at once (the Options panel's own Apply button does not cover plugin rows).
//
// the filter's rows sit in this plugin's own panel (aa-settings-host/lootfilterhd.json, #2240, #2243). While the filter has rows,
// Esc > Loot Filter opens that panel instead of D2R's screen, for every character mode: the mod's Classic/Expansion
// pause layout carries RotW's button, which this plugin hides while the filter's panel cannot open (#3100). D2R shows a panel's widgets on open, "visible": false
// too, so rows kept inside D2R's own panel would show when no host runs. This plugin also clears D2R's active filter
// name, which D2R sets from lootfilter.json when a character joins: the native filter goes by that name only, and
// the filter stops while it is set. lootfilter.json is not touched, so without the filter D2R's own pick comes back.
#include <D2RLPlugin/api.h>

#include "choices.h"
#include "crash_guard.h"
#include "image_gate.h"
#include "log.h"
#include "off_switch.h"
#include "pad_panel.h"
#include "parts.h"
#include "pd2_engine.h"
#include "rows.h"
#include "sig.h"

#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef MODKIT_PLUGIN_NAME
#define MODKIT_PLUGIN_NAME "aa-settings-host"
#endif
#ifndef MODKIT_PLUGIN_VERSION
#define MODKIT_PLUGIN_VERSION "0.11.0"
#endif

namespace {

// The service's ABI as its clients call it (plain C structs, fields appended at the end).
namespace abi {
enum class Result : uint32_t { Success = 0, InvalidArgument = 1, Conflict = 2, Unavailable = 3 };
using RowHandle = uint64_t;
using ToggleAppliedFn = void(__cdecl*)(bool value, void* userData) noexcept;
using IntAppliedFn = void(__cdecl*)(int32_t value, void* userData) noexcept;
using RefreshToggleFn = bool(__cdecl*)(void* userData) noexcept;
using RefreshIntFn = int32_t(__cdecl*)(void* userData) noexcept;
inline constexpr uint32_t MaxDropdownOptions = 250;

struct ToggleSpec {
	uint32_t structSize;
	uint32_t section;
	const char* pluginId;
	const char* key;
	const char* label;
	const char* tooltip;
	bool value;
	bool defaultValue;
	ToggleAppliedFn onApplied;
	void* userData;
	RefreshToggleFn onRefresh;
};
struct DropdownSpec {
	uint32_t structSize;
	uint32_t section;
	const char* pluginId;
	const char* key;
	const char* label;
	const char* tooltip;
	const char* const* options;
	uint32_t optionCount;
	int32_t selectedIndex;
	int32_t defaultIndex;
	IntAppliedFn onApplied;
	void* userData;
	RefreshIntFn onRefresh;
};
struct ServiceV1 {
	uint32_t serviceSize;
	uint32_t serviceVersion;
	Result(__cdecl* addToggle)(const ToggleSpec*, RowHandle*) noexcept;
	void(__cdecl* removeRow)(RowHandle) noexcept;
	Result(__cdecl* addSlider)(const void*, RowHandle*) noexcept;
	Result(__cdecl* setToggle)(RowHandle, bool) noexcept;
	Result(__cdecl* setSlider)(RowHandle, int32_t) noexcept;
	Result(__cdecl* addDropdown)(const DropdownSpec*, RowHandle*) noexcept;
	Result(__cdecl* setDropdown)(RowHandle, int32_t) noexcept;
	Result(__cdecl* setDropdownOptions)(RowHandle, const char* const*, uint32_t, int32_t) noexcept;
	Result(__cdecl* addStatus)(const void*, RowHandle*) noexcept;
	Result(__cdecl* setStatus)(RowHandle, const char*) noexcept;
};
static_assert(sizeof(ToggleSpec) == 72 && sizeof(DropdownSpec) == 88 && sizeof(ServiceV1) == 88);
}  // namespace abi

constexpr const char* PluginName = MODKIT_PLUGIN_NAME;
constexpr const char* PluginVersion = MODKIT_PLUGIN_VERSION;
constexpr const char* Panels[] = {settings_rows::OptionsPanel, settings_rows::LootFilterPanel};
constexpr uint32_t WatchFrames = 6;  // the padlock's pace: a few frames after a click or an open is soon enough

// D2R's calls for the dropdowns (93847 RVAs for reference only), as core-ui's stash tabs
// 93847: 0x846170, void* (name): PanelManager::FetchPanel
sigscan::Entry FetchPanel {"PanelFetch", "settings", sigscan::Kind::Code, 0, 0, "48 8b d1 48 8b 0d ?? ?? ?? ?? 48 85 c9 0f 85 ?? ?? ?? ??"};
// 93847: 0x855c90, void* (widget, name): the named child widget, searched down the tree
sigscan::Entry FindChild {"WidgetFind", "settings", sigscan::Kind::Code, 0, 0,
                          "40 53 55 56 57 41 54 48 83 ec 20 4c 89 7c 24 68 48 8b f2 48 8b f9 e8 ?? ?? ?? ?? 44 0f b6 80 18 01 00 00"};
// 93847: 0x8efbb0, void (dropdown, index): DropdownListWidget's select (shows states[index], sends no message); the
// pattern holds the count field's offset (0x3794), so a build that moves the fields misses here
sigscan::Entry DropdownSelect {"DropdownSelect", "settings", sigscan::Kind::Code, 0, 0,
                               "40 56 57 48 81 ec 88 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 60 48 63 f2 48 8b f9 3b b1 94 37 00 00 7c"};
// 93847: 0x8efdd0, void (dropdown, const Span*): DropdownListWidget's set states (assigns each, count = n, picked = -1,
// refreshes an open list); the layout's "states" go through it. The plugin adds a player's own filters with it (#2251).
sigscan::Entry DropdownStates {"DropdownStates", "settings", sigscan::Kind::Code, 0, 0,
                               "48 89 5c 24 10 48 89 6c 24 18 48 89 74 24 20 57 41 56 41 57 48 83 ec 30 48 8b 42 08 48 8b f2 48 ff c8 4c 8b "
                               "f1 48 3d f9 00 00 00 76"};
sigscan::Entry* const Sigs[] = {&FetchPanel, &FindChild, &DropdownSelect, &DropdownStates};
// D2R's string {data, size, capacity}: set states reads data and size only, so a view of ours (capacity's top bit:
// not D2R's to free) is a valid source. The states are an inline array of these.
struct NativeString {
	const char* data;
	size_t size;
	uint64_t capacity;
	char inline_[16];
};
static_assert(sizeof(NativeString) == 0x28);
struct NativeSpan {
	const NativeString* data;
	size_t count;
};
constexpr size_t DropdownStatesAt = 0x1080;  // NativeString[250]
constexpr size_t DropdownCount = 0x3794;     // int32 state count
constexpr size_t DropdownSelected = 0x3798;  // int32 picked state, written before its onUpdateMessage goes out
bool g_native = false;
// D2R's loot filter config (LootFilterConfig, its active profile name a string {data, size, capacity} at +0x20) and
// its clear. No service covers D2R's loot filter. Both from the character join (93847: 0x9b360), which reads
// lootfilter.json and selects or clears the profile.
// 93847: 0x1bf9d0, LootFilterConfig* (): the config singleton
sigscan::Entry LootConfig {"LootFilterConfig", "settings", sigscan::Kind::Rip, 12, 16,
                           "48 8b cf e8 ?? ?? ?? ?? 48 8b f8 e8 ?? ?? ?? ?? 80 3f 00 4c 8b f8 74"};
// 93847: 0x1bf520, void (config): empties the active profile name
sigscan::Entry LootClear {"LootFilterClear", "settings", sigscan::Kind::Rip, 21, 25,
                          "80 7d 37 00 49 8b cf 74 0b 48 8d 55 0f e8 ?? ?? ?? ?? eb 05 e8 ?? ?? ?? ?? 80 7d 37 00"};
sigscan::Entry* const YieldSigs[] = {&LootConfig, &LootClear};
// The host part's gate is the image alone: the service must come up even when a dropdown or loot signature misses (those
// rows alone drop, see InstallHost), so only the gate's RecordOffsets is listed, not the six native entries.
sigscan::Entry* const HostUses[] = {&d2r::sig::RecordOffsets};
constexpr size_t ActiveNameSize = 0x28;
bool g_yield = false;  // both found: the filter's rows replace D2R's filter screen
// The pad's focus for the filter's panel (SyncPadFocus). Any miss leaves the panel to mouse and keyboard, as before.
sigscan::Entry* const PadSigs[] = {&FetchPanel, &pad_panel::FocusPanel, &pad_panel::PadMode, &pad_panel::ClearFocus,
                                   &pad_panel::FocusManager};
bool g_pad = false;
bool g_padFocused = false;  // UI thread: the filter's panel was given the focus, so its close gives it back

struct Row {
	std::string name;  // settings_rows::RowName
	bool dropdown = false;
	bool removed = false;
	bool restore = false;  // new: the player's kept choice was not compared with it yet
	bool value = false;    // toggle
	int32_t index = 0;   // dropdown
	int32_t shown = -1;  // the state its widget showed at the last sync or pick (OnPick tells the picked dropdown by it)
	std::vector<std::string> options;
	abi::ToggleAppliedFn onToggle = nullptr;
	abi::IntAppliedFn onIndex = nullptr;
	abi::RefreshToggleFn refreshToggle = nullptr;
	abi::RefreshIntFn refreshIndex = nullptr;
	void* userData = nullptr;
};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::PanelService* g_panels = nullptr;
D2RL::Panels::RegistrationHandle g_lootPanel {};  // the filter's screen; registered only with g_yield
std::atomic<const D2RL::PluginCommunicationService*> g_comms {nullptr};  // until "ready" is published
std::mutex g_lock;
std::deque<Row> g_rows;  // handle = index + 1; a deque keeps the rows in place as more are added
std::atomic<uint32_t> g_frames {0}, g_clicks {0};
std::atomic<bool> g_dirty[std::size(Panels)] {true, true};
std::atomic<int> g_filterRows {0};    // the filter's live rows: while any, the filter owns Esc > Loot Filter
std::atomic<bool> g_lootOpened {false};  // sync the filter's rows on the next frame after opening its panel
bool g_panelSeen[std::size(Panels)] {};  // UI thread only
// The player's choices (choices.h), under g_lock; no path (League, or no config folder): none are kept
std::wstring g_choicesPath;
settings_choices::Choices g_choices;
std::atomic<bool> g_newRows {false}, g_choicesChanged {false};

auto FilterOwns() noexcept -> bool {
	return g_yield && g_filterRows > 0;
}

void Dirty() noexcept {
	for (auto& dirty : g_dirty) {
		dirty = true;
	}
}

auto IsFilterRow(const Row& row) -> bool {
	return settings_rows::PanelOf(row.name) == settings_rows::LootFilterPanel;
}

// g_lock held. A kept row has a new value: a player's click makes it a choice, a change by the owner (its config edited while
// the game runs) only moves a choice that is there.
void Keep(const Row& row, bool player) noexcept {
	if (g_choicesPath.empty() || row.restore || !settings_choices::Kept(row.name)) {
		return;
	}
	if (row.dropdown && (row.index < 0 || static_cast<size_t>(row.index) >= row.options.size())) {
		return;
	}
	try {
		const std::string value = row.dropdown ? row.options[row.index] : settings_choices::ToggleText(row.value);
		const auto choice = g_choices.find(row.name);
		if (choice == g_choices.end() ? !player : choice->second == value) {
			return;
		}
		g_choices[row.name] = value;
		g_choicesChanged = true;
	} catch (...) {  // out of memory: this choice is not kept
	}
}

auto Find(abi::RowHandle handle) -> Row* {
	return handle == 0 || handle > g_rows.size() || g_rows[handle - 1].removed ? nullptr : &g_rows[handle - 1];
}

auto Add(Row&& row, abi::RowHandle* handle) -> abi::Result {
	const std::lock_guard guard(g_lock);
	for (const Row& old : g_rows) {
		if (!old.removed && old.name == row.name) {
			return abi::Result::Conflict;
		}
	}
	g_filterRows += IsFilterRow(row) ? 1 : 0;
	row.restore = true;
	g_rows.push_back(std::move(row));
	g_newRows = true;
	*handle = g_rows.size();
	Dirty();
	return abi::Result::Success;
}

auto __cdecl AddToggle(const abi::ToggleSpec* spec, abi::RowHandle* handle) noexcept -> abi::Result {
	if (spec == nullptr || handle == nullptr || spec->structSize < offsetof(abi::ToggleSpec, onRefresh) ||
	    spec->pluginId == nullptr || spec->key == nullptr) {
		return abi::Result::InvalidArgument;
	}
	try {
		Row row;
		row.name = settings_rows::RowName(spec->pluginId, spec->key);
		row.value = spec->value;
		row.onToggle = spec->onApplied;
		row.userData = spec->userData;
		row.refreshToggle = spec->structSize >= sizeof(abi::ToggleSpec) ? spec->onRefresh : nullptr;
		return Add(std::move(row), handle);
	} catch (...) {
		return abi::Result::Unavailable;
	}
}

auto CopyOptions(const char* const* options, uint32_t count, std::vector<std::string>& out) -> bool {
	if (options == nullptr || count == 0 || count > abi::MaxDropdownOptions) {
		return false;
	}
	out.clear();
	for (uint32_t i = 0; i < count; ++i) {
		if (options[i] == nullptr) {
			return false;
		}
		out.emplace_back(options[i]);
	}
	return true;
}

auto __cdecl AddDropdown(const abi::DropdownSpec* spec, abi::RowHandle* handle) noexcept -> abi::Result {
	if (spec == nullptr || handle == nullptr || spec->structSize < offsetof(abi::DropdownSpec, onRefresh) ||
	    spec->pluginId == nullptr || spec->key == nullptr) {
		return abi::Result::InvalidArgument;
	}
	try {
		Row row;
		if (!CopyOptions(spec->options, spec->optionCount, row.options)) {
			return abi::Result::InvalidArgument;
		}
		row.name = settings_rows::RowName(spec->pluginId, spec->key);
		row.dropdown = true;
		row.index = spec->selectedIndex;
		row.onIndex = spec->onApplied;
		row.userData = spec->userData;
		row.refreshIndex = spec->structSize >= sizeof(abi::DropdownSpec) ? spec->onRefresh : nullptr;
		return Add(std::move(row), handle);
	} catch (...) {
		return abi::Result::Unavailable;
	}
}

void __cdecl RemoveRow(abi::RowHandle handle) noexcept {
	const std::lock_guard guard(g_lock);
	if (Row* row = Find(handle)) {
		row->removed = true;
		g_filterRows -= IsFilterRow(*row) ? 1 : 0;
		Dirty();
	}
}

auto __cdecl SetToggle(abi::RowHandle handle, bool value) noexcept -> abi::Result {
	const std::lock_guard guard(g_lock);
	Row* row = Find(handle);
	if (row == nullptr || row->dropdown) {
		return abi::Result::InvalidArgument;
	}
	row->value = value;
	Keep(*row, false);
	Dirty();
	return abi::Result::Success;
}

auto __cdecl SetDropdown(abi::RowHandle handle, int32_t index) noexcept -> abi::Result {
	const std::lock_guard guard(g_lock);
	Row* row = Find(handle);
	if (row == nullptr || !row->dropdown) {
		return abi::Result::InvalidArgument;
	}
	row->index = index;
	Keep(*row, false);
	Dirty();
	return abi::Result::Success;
}

auto __cdecl SetDropdownOptions(abi::RowHandle handle, const char* const* options, uint32_t count, int32_t index) noexcept
	-> abi::Result {
	const std::lock_guard guard(g_lock);
	Row* row = Find(handle);
	if (row == nullptr || !row->dropdown) {
		return abi::Result::InvalidArgument;
	}
	try {
		std::vector<std::string> copy;
		if (!CopyOptions(options, count, copy)) {
			return abi::Result::InvalidArgument;
		}
		row->options = std::move(copy);
		row->index = index;
		Dirty();
		return abi::Result::Success;
	} catch (...) {
		return abi::Result::Unavailable;
	}
}

// Sliders and status rows show runtime text, which no 1.3.1 widget call can write.
auto __cdecl Refuse(const void*, abi::RowHandle*) noexcept -> abi::Result {
	return abi::Result::Unavailable;
}
auto __cdecl SetSlider(abi::RowHandle, int32_t) noexcept -> abi::Result {
	return abi::Result::InvalidArgument;
}
// A status row is accepted but never shown: a refusal makes the filter log a warning at startup (#2244).
// Find() never matches this handle, so RemoveRow ignores it.
inline constexpr abi::RowHandle HiddenStatus = UINT64_MAX;
auto __cdecl AddStatus(const void* spec, abi::RowHandle* handle) noexcept -> abi::Result {
	if (spec == nullptr || handle == nullptr) {
		return abi::Result::InvalidArgument;
	}
	*handle = HiddenStatus;
	return abi::Result::Success;
}
auto __cdecl SetStatus(abi::RowHandle handle, const char*) noexcept -> abi::Result {
	return handle == HiddenStatus ? abi::Result::Success : abi::Result::InvalidArgument;
}

constexpr abi::ServiceV1 Service {
	.serviceSize = sizeof(abi::ServiceV1),
	.serviceVersion = 1,
	.addToggle = AddToggle,
	.removeRow = RemoveRow,
	.addSlider = Refuse,
	.setToggle = SetToggle,
	.setSlider = SetSlider,
	.addDropdown = AddDropdown,
	.setDropdown = SetDropdown,
	.setDropdownOptions = SetDropdownOptions,
	.addStatus = AddStatus,
	.setStatus = SetStatus,
};

// The row's DropdownListWidget, or nullptr (signatures missing, panel gone, or fewer states than the table: not ours)
auto NativeDropdown(const settings_rows::Dropdown& d) noexcept -> uint8_t* {
	if (!g_native) {
		return nullptr;
	}
	void* panel = reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(settings_rows::PanelOf(d.row));
	const auto find = reinterpret_cast<void* (*)(void*, const char*) noexcept>(FindChild.address);
	auto* widget = panel != nullptr ? static_cast<uint8_t*>(find(panel, d.widget)) : nullptr;
	const int32_t count = widget != nullptr ? *reinterpret_cast<int32_t*>(widget + DropdownCount) : 0;
	return count >= static_cast<int32_t>(d.count) && count <= static_cast<int32_t>(settings_rows::MaxStates) ? widget : nullptr;
}

auto StateAt(uint8_t* widget, size_t i) noexcept -> NativeString* {
	return reinterpret_cast<NativeString*>(widget + DropdownStatesAt) + i;
}

// The layout's states, then one per owner option the layout lacks; set only when they differ (it clears the pick).
void SetExtraStates(uint8_t* widget, const settings_rows::Dropdown& d, const std::vector<std::string>& options) {
	const std::vector<std::string> extra = settings_rows::ExtraOptions(d, options);
	bool same = *reinterpret_cast<int32_t*>(widget + DropdownCount) == static_cast<int32_t>(d.count + extra.size());
	for (size_t k = 0; same && k < extra.size(); ++k) {
		const NativeString* s = StateAt(widget, d.count + k);
		same = std::string_view(s->data, s->size) == extra[k];
	}
	if (same) {
		return;
	}
	std::vector<NativeString> states;
	for (size_t i = 0; i < d.count; ++i) {  // the layout's own: D2R's assign copies a string onto itself safely
		states.push_back({StateAt(widget, i)->data, StateAt(widget, i)->size, 1ull << 63, {}});
	}
	for (const std::string& text : extra) {
		states.push_back({text.data(), text.size(), 1ull << 63, {}});
	}
	const NativeSpan span {states.data(), states.size()};
	reinterpret_cast<void (*)(void*, const NativeSpan*) noexcept>(DropdownStates.address)(widget, &span);
}

void Show(D2RL::Widgets::WidgetHandle panel, const std::string& name, bool shown) noexcept {
	D2RL::Widgets::WidgetHandle widget {};
	if (g_widgets->findWidget(g_context, panel, name.c_str(), &widget) == D2RL::Widgets::Result::Success) {
		g_widgets->setWidgetVisible(g_context, widget, shown);
		g_widgets->setWidgetEnabled(g_context, widget, shown);  // a hidden button would still take the hover
	}
}

// The owners' refresh callbacks may call back into the service, so they run without the lock.
void RefreshAll() noexcept {
	struct Pull {
		abi::RowHandle handle;
		abi::RefreshToggleFn toggle;
		abi::RefreshIntFn index;
		void* userData;
	};
	std::vector<Pull> pulls;
	try {
		const std::lock_guard guard(g_lock);
		for (size_t i = 0; i < g_rows.size(); ++i) {
			const Row& row = g_rows[i];
			if (!row.removed && (row.refreshToggle != nullptr || row.refreshIndex != nullptr)) {
				pulls.push_back({i + 1, row.refreshToggle, row.refreshIndex, row.userData});
			}
		}
	} catch (...) {
		return;
	}
	for (const Pull& pull : pulls) {
		if (pull.toggle != nullptr) {
			(void)SetToggle(pull.handle, pull.toggle(pull.userData));
		} else {
			(void)SetDropdown(pull.handle, pull.index(pull.userData));
		}
	}
}

// UI thread, every frame. D2R's own filter screen takes the pad's focus when it opens and hands it back to the pause menu when
// it closes (1.4.0: 0x14b40c0, 0x14b2920). The filter's panel is a plain Panel, whose open (0x856c70) moves no focus, so the
// D-pad and A never reached its rows: a button takes A only while it has the focus (#3946). The SDK neither tells
// the pad from the mouse nor names the focused panel. The layout's defaultWidget is the row the focus lands on. B needs nothing
// here: the close button takes it (acceptsEscKeyEverywhere).
// shortcut: the pause menu, the only way in, keeps the pad out of the world; a panel opened from the world needs the
// ControllerOverlay for that too (core-events/altar_panel.cpp).
void SyncPadFocus() noexcept {
	if (!g_pad) {
		return;
	}
	const auto fetch = reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address);
	const auto active = [](const void* panel) { return panel != nullptr && static_cast<const uint8_t*>(panel)[0x51] != 0; };
	void* const loot = fetch(settings_rows::LootFilterPanel);
	const bool open = active(loot);
	if ((!open && !g_padFocused) || !reinterpret_cast<bool (*)() noexcept>(pad_panel::PadMode.address)()) {
		g_padFocused = g_padFocused && open;
		return;
	}
	const auto* manager = reinterpret_cast<const uint8_t* (*)() noexcept>(pad_panel::FocusManager.address)();
	const void* const held = manager != nullptr ? *reinterpret_cast<void* const*>(manager + 0x188) : nullptr;  // the focused panel
	bool behind = held == nullptr;
	void* pause = nullptr;
	for (const char* name : settings_rows::PausePanels) {
		void* const menu = fetch(name);
		behind = behind || held == menu;
		pause = active(menu) ? menu : pause;
	}
	const auto focus = reinterpret_cast<void (*)(void*) noexcept>(pad_panel::FocusPanel.address);
	if (open) {
		if (behind) {  // a message box over the panel keeps the focus it took
			focus(loot);
			g_padFocused = true;
		}
		return;
	}
	g_padFocused = false;
	if (loot != nullptr) {
		reinterpret_cast<void (*)(void*) noexcept>(pad_panel::ClearFocus.address)(loot);
	}
	if (pause != nullptr) {
		focus(pause);
	}
}

auto ReadChoices(const std::wstring& path) -> settings_choices::Choices {
	std::string text;
	FILE* in = nullptr;
	if (_wfopen_s(&in, path.c_str(), L"rb") == 0 && in != nullptr) {
		char buffer[1024];
		for (size_t n; text.size() < 0x10000 && (n = std::fread(buffer, 1, sizeof(buffer), in)) > 0;) {
			text.append(buffer, n);
		}
		std::fclose(in);
	}
	return settings_choices::Parse(text);
}

// UI thread, after a change only: a temp file moved over the old one
void SaveChoices() noexcept {
	if (!g_choicesChanged.exchange(false)) {
		return;
	}
	bool saved = false;
	try {
		std::string text;
		{
			const std::lock_guard guard(g_lock);
			text = settings_choices::Text(g_choices);
		}
		const std::wstring temp = g_choicesPath + L".tmp";
		FILE* out = nullptr;
		if (_wfopen_s(&out, temp.c_str(), L"wb") == 0 && out != nullptr) {
			const bool wrote = std::fwrite(text.data(), 1, text.size(), out) == text.size();
			saved = std::fclose(out) == 0 && wrote && MoveFileExW(temp.c_str(), g_choicesPath.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
			if (!saved) {
				DeleteFileW(temp.c_str());
			}
		}
	} catch (...) {
	}
	if (!saved) {
		plog::Info("the player's choices were not saved (error %lu)", GetLastError());
	}
}

// UI thread, the frame after rows came in: the owner read its config before it added them, so a choice that config no longer
// has (a Repair put the shipped file back) goes to the owner as a click would.
void RestoreChoices() noexcept {
	if (!g_newRows.exchange(false)) {
		return;
	}
	struct Apply {
		abi::ToggleAppliedFn onToggle;
		abi::IntAppliedFn onIndex;
		int32_t value;
		void* userData;
	};
	std::vector<Apply> applies;
	try {
		const std::lock_guard guard(g_lock);
		for (Row& row : g_rows) {
			if (!row.restore) {
				continue;
			}
			row.restore = false;
			if (row.removed) {
				continue;
			}
			if (row.dropdown) {
				const int32_t at = settings_choices::IndexToSet(g_choices, row.name, row.options, row.index);
				if (at >= 0 && row.onIndex != nullptr) {
					applies.push_back({nullptr, row.onIndex, at, row.userData});
					row.index = at;
				}
			} else if (const auto on = settings_choices::ToggleToSet(g_choices, row.name, row.value); on && row.onToggle != nullptr) {
				applies.push_back({row.onToggle, nullptr, *on ? 1 : 0, row.userData});
				row.value = *on;
			}
		}
	} catch (...) {  // out of memory: what was collected still goes out
	}
	if (applies.empty()) {
		return;
	}
	Dirty();
	for (const Apply& apply : applies) {  // the owner saves its toml: no lock held
		if (apply.onToggle != nullptr) {
			apply.onToggle(apply.value != 0, apply.userData);
		} else {
			apply.onIndex(apply.value, apply.userData);
		}
	}
	plog::Info("%zu of the player's choices in Options > Gameplay set again", applies.size());
}

// UI thread: each registered row shows the button that matches its value
void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	// Clients that loaded first (the loader sorts file names case-sensitively: "Controller QOL Updates.dll" comes before
	// us) subscribed to "ready" and acquire the service when it fires. An acquire fails while our load call runs, so
	// it fires on the first frame.
	if (const D2RL::PluginCommunicationService* comms = g_comms.exchange(nullptr)) {
		const D2RL::PluginCommunication::PublishEventRequest ready {
			.structSize = D2RL::PluginCommunication::PublishEventRequestSize,
			.name = "ready",
			.eventVersion = 1,
		};
		const auto result = comms->publishEvent(g_context, &ready);
		plog::Info("published \"ready\" for the companions that loaded first (result %u)", static_cast<unsigned>(result));
	}
	RestoreChoices();
	SaveChoices();
	// Every frame, so the native filter set on a character's join never gets to run.
	if (FilterOwns()) {
		auto* config = reinterpret_cast<uint8_t* (*)() noexcept>(LootConfig.address)();
		if (config != nullptr && *reinterpret_cast<size_t*>(config + ActiveNameSize) != 0) {
			reinterpret_cast<void (*)(void*) noexcept>(LootClear.address)(config);
		}
	}
	// Every frame: D2R shows a panel's widgets again on each open, so a dead button must not get a frame to be clicked.
	if (D2RL::Widgets::WidgetHandle pause {};
	    g_widgets->findPanel(g_context, settings_rows::PausePanel, &pause) == D2RL::Widgets::Result::Success) {
		for (const char* name : settings_rows::PauseLootFilterWidgets) {
			Show(pause, name, FilterOwns());
		}
	}
	SyncPadFocus();
	const bool lootOpened = g_lootOpened.exchange(false);
	if (++g_frames % WatchFrames != 0 && !lootOpened) {
		return;
	}
	for (size_t p = 0; p < std::size(Panels); ++p) {
		D2RL::Widgets::WidgetHandle panel {};
		if (g_widgets->findPanel(g_context, Panels[p], &panel) != D2RL::Widgets::Result::Success) {
			g_panelSeen[p] = false;
			continue;
		}
		// D2R can reset the loot panel's widgets on reopen while the panel path is still resolvable.
		if (!g_panelSeen[p] || (lootOpened && Panels[p] == settings_rows::LootFilterPanel)) {
			g_panelSeen[p] = true;
			RefreshAll();
			Dirty();
		}
		if (!g_dirty[p].exchange(false)) {
			continue;
		}
		try {
			const std::lock_guard guard(g_lock);
			for (Row& row : g_rows) {
				if (settings_rows::PanelOf(row.name) != Panels[p]) {
					continue;
				}
				if (!row.dropdown) {
					Show(panel, settings_rows::ToggleWidget(row.name, true), !row.removed && row.value);
					continue;
				}
				const settings_rows::Dropdown* d = settings_rows::FindDropdown(row.name);
				const bool valid = row.index >= 0 && static_cast<size_t>(row.index) < row.options.size();
				uint8_t* widget = d != nullptr && !row.removed ? NativeDropdown(*d) : nullptr;
				if (widget == nullptr) {
					continue;
				}
				SetExtraStates(widget, *d, row.options);
				const int32_t state = valid ? settings_rows::StateFor(*d, row.options, static_cast<size_t>(row.index)) : -1;
				if (state >= 0) {  // a no-op when it already shows that state
					reinterpret_cast<void (*)(void*, int32_t) noexcept>(DropdownSelect.address)(widget, state);
				}
				row.shown = *reinterpret_cast<int32_t*>(widget + DropdownSelected);
			}
		} catch (...) {
			g_dirty[p] = true;
		}
	}
}

// A dropdown pick: its onUpdateMessage (PanelManager:OpenPanel) carries the picked index as a payload in place of
// the text, so it names no row; each dropdown whose picked state differs from its row's is the one picked.
auto OnPick() noexcept -> D2RL::SharedEvents::UiMessageAction {
	struct Apply {
		abi::IntAppliedFn onIndex;
		int32_t index;
		void* userData;
	};
	std::vector<Apply> applies;
	try {
		const std::lock_guard guard(g_lock);
		for (Row& row : g_rows) {
			const settings_rows::Dropdown* d = row.dropdown && !row.removed ? settings_rows::FindDropdown(row.name) : nullptr;
			uint8_t* widget = d != nullptr ? NativeDropdown(*d) : nullptr;
			if (widget == nullptr) {
				continue;
			}
			const int32_t picked = *reinterpret_cast<int32_t*>(widget + DropdownSelected);
			// compared with what it showed, not with the owner's option: that may have no state, or be a change not yet shown
			if (picked == row.shown) {
				continue;
			}
			row.shown = picked;
			const int32_t at = settings_rows::OptionOf(*d, picked, row.options);
			Dirty();  // a pick the owner does not offer goes back to the owner's
			if (at >= 0) {
				row.index = at;
				Keep(row, true);
				applies.push_back({row.onIndex, at, row.userData});
			}
		}
	} catch (...) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	if (applies.empty()) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	g_clicks += static_cast<uint32_t>(applies.size());
	// the owner saves its toml and may call setDropdownOptions back: no lock held
	for (const Apply& apply : applies) {
		if (apply.onIndex != nullptr) {
			apply.onIndex(apply.index, apply.userData);
		}
	}
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

auto OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
	-> D2RL::SharedEvents::UiMessageAction {
	constexpr size_t PrefixSize = sizeof(settings_rows::ClickPrefix) - 1;
	if (event == nullptr || event->target == nullptr || event->command == nullptr) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	if (std::strcmp(event->target, "PausePanelMessage") == 0 && std::strcmp(event->command, "OpenLootFilter") == 0) {
		if (!FilterOwns() || g_panels->openPanel(g_context, g_lootPanel) != D2RL::Panels::Result::Success) {
			return D2RL::SharedEvents::UiMessageAction::Continue;  // D2R's own screen
		}
		g_lootOpened = true;
		return D2RL::SharedEvents::UiMessageAction::Consume;
	}
	if (std::strcmp(event->target, "PanelManager") != 0 || std::strcmp(event->command, "OpenPanel") != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	if (event->text == nullptr) {
		return OnPick();
	}
	// D2RCore opens our panel with this same message: let it through
	if (std::strncmp(event->text, settings_rows::ClickPrefix, PrefixSize) != 0 ||
	    std::strcmp(event->text, settings_rows::LootFilterPanel) == 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	const char* clicked = event->text + PrefixSize;  // a toggle row
	abi::ToggleAppliedFn onToggle = nullptr;
	void* userData = nullptr;
	bool value = false;
	{
		const std::lock_guard guard(g_lock);
		for (Row& row : g_rows) {
			if (!row.removed && !row.dropdown && row.name == clicked) {
				row.value = value = !row.value;
				Keep(row, true);
				onToggle = row.onToggle;
				userData = row.userData;
				Dirty();
				break;
			}
		}
	}
	++g_clicks;
	if (onToggle != nullptr) {  // the owner saves its toml: no lock held
		onToggle(value, userData);
	}
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

template <class Service>
auto Query(const Service*& service, bool (*has)(const Service*, uint32_t), uint32_t required) noexcept -> bool {
	if (g_context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, required)) {
		service = nullptr;
	}
	return service != nullptr;
}

void InstallHost(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::PluginCommunicationService* comms = nullptr;
	const D2RL::SharedEventService* events = nullptr;
	const D2RL::OverlayService* overlay = nullptr;
	const bool widgets = Query(g_widgets, D2RL::HasWidgetServiceField, D2RL::WidgetServiceRequiredSize);
	const bool shared = Query(events, D2RL::HasSharedEventServiceField, D2RL::SharedEventServiceRequiredSize);
	const bool frames = Query(overlay, D2RL::HasOverlayServiceField, D2RL::OverlayServiceRequiredSize);
	const bool comm = Query(comms, D2RL::HasPluginCommunicationServiceField, D2RL::PluginCommunicationServiceRequiredSize);
	if (!(widgets && shared && frames && comm)) {
		std::snprintf(report, size, "FAILED (service missing: widget %d, event %d, overlay %d, communication %d)", widgets,
		              shared, frames, comm);
		return;
	}
	sigscan::Resolve(Sigs, std::size(Sigs), context->exeBase, nullptr, 0);
	g_native = true;
	for (const sigscan::Entry* e : Sigs) {
		if (e->state != sigscan::State::Ok) {
			g_native = false;
			plog::Info("signature %s %s: the dropdown rows are off", e->name, sigscan::StateText(e->state));
		}
	}
	sigscan::Resolve(YieldSigs, std::size(YieldSigs), context->exeBase, nullptr, 0);
	g_yield = true;
	for (const sigscan::Entry* e : YieldSigs) {
		if (e->state != sigscan::State::Ok) {
			g_yield = false;
			plog::Info("signature %s %s: D2R's own loot filter screen stays, the filter's rows are off", e->name,
			           sigscan::StateText(e->state));
		}
	}
	sigscan::Resolve(PadSigs + 1, std::size(PadSigs) - 1, context->exeBase, nullptr, 0);  // the first is one of Sigs
	g_pad = true;
	for (const sigscan::Entry* e : PadSigs) {
		if (e->state != sigscan::State::Ok) {
			g_pad = false;
			plog::Info("signature %s %s: a controller cannot use the filter's rows", e->name, sigscan::StateText(e->state));
		}
	}
	const D2RL::Panels::PanelRegistration lootPanel {.structSize = D2RL::Panels::PanelRegistrationSize,
	                                                 .flags = D2RL::Panels::PanelFlags::CloseOnEscape,
	                                                 .localId = settings_rows::LootFilterPanelId};
	if (g_yield && !(Query(g_panels, D2RL::HasPanelServiceField, D2RL::PanelServiceRequiredSize) &&
	                 g_panels->registerPanel(context, &lootPanel, &g_lootPanel) == D2RL::Panels::Result::Success)) {
		g_yield = false;
		plog::Info("no loot filter panel: D2R's own loot filter screen stays, the filter's rows are off");
	}
	const D2RL::SharedEvents::UiMessageListener listener {.structSize = D2RL::SharedEvents::UiMessageListenerSize,
	                                                      .callback = OnUiMessage};
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = OnFrame};
	D2RL::SharedEvents::ListenerHandle listenerHandle = D2RL::SharedEvents::InvalidHandle;
	D2RL::Overlay::CallbackHandle frameHandle = D2RL::Overlay::InvalidCallbackHandle;
	if (events->registerUiMessageListener(context, &listener, &listenerHandle) != D2RL::SharedEvents::Result::Success ||
	    overlay->registerFrameCallback(context, &frame, &frameHandle) != D2RL::Overlay::Result::Success) {
		std::snprintf(report, size, "FAILED (a listener was refused)");
		return;
	}
	const D2RL::PluginCommunication::PublishServiceRequest publish {
		.structSize = D2RL::PluginCommunication::PublishServiceRequestSize,
		.name = "settings",
		.serviceVersion = Service.serviceVersion,
		.tableSize = Service.serviceSize,
		.table = &Service,
	};
	const auto published = comms->publishService(context, &publish);
	if (published != D2RL::PluginCommunication::Result::Success) {
		std::snprintf(report, size, "FAILED (publishing the settings service: result %u)", static_cast<unsigned>(published));
		return;
	}
	g_comms = comms;  // the first frame publishes "ready"
	std::snprintf(report, size, "the settings service is up: companion rows show in Options > Gameplay, the filter's in Esc > Loot Filter");
}

parts::Part g_parts[] = {
	{"host", true, InstallHost, nullptr, HostUses},
};

constexpr D2RL::PluginInfo Info {
	.infoSize = D2RL::PluginInfoSize,
	.abiVersion = D2RL_PLUGIN_ABI_VERSION,
	.id = MODKIT_PLUGIN_NAME,  // the provider id the companions acquire
	.name = "PD2 Resurrected Settings Host",
	.version = MODKIT_PLUGIN_VERSION,
	.author = "Synpoo",
	.description = "Shows the companions' settings rows in Options > Gameplay, and filter settings in Esc > Loot Filter.",
	.flags = D2RL::PluginFlags::Client,
};

auto StatusCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept
	-> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	parts::WriteStatus(g_parts, std::size(g_parts), command);
	char line[200];
	size_t rows = 0;
	{
		const std::lock_guard guard(g_lock);
		for (const Row& row : g_rows) {
			rows += row.removed ? 0 : 1;
		}
	}
	std::snprintf(line, sizeof(line), "%s %s: %zu rows, %u clicks", PluginName, PluginVersion, rows, g_clicks.load());
	command->plugin->WriteConsoleMessage(line);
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
	char image[200];
	build_guard::Describe(image, sizeof(image), build_guard::ImageStamp(static_cast<uintptr_t>(context->exeBase)),
	                      D2RL::GetBuildVersion(context), image_gate::Policy);
	plog::Info("%s loaded (mod %s, %s)", PluginVersion, context->activeMod != nullptr ? context->activeMod : "?", image);
	off_switch::Read(context->pluginConfigPath);
	if (context->pluginConfigPath != nullptr && !settings_choices::IsLeague(context->activeMod != nullptr ? context->activeMod : "")) {
		const std::wstring config = context->pluginConfigPath;  // <config folder>\aa-settings-host.toml
		g_choicesPath = config.substr(0, config.find_last_of(L'.')) + L"-choices.txt";
		g_choices = ReadChoices(g_choicesPath);
	}
	image_gate::InstallAll(g_parts, std::size(g_parts), context, PluginName, image_gate::Bind(context->exeBase));
	return context->RegisterConsoleCommand(PluginName, StatusCommand, "PD2 Resurrected Settings Host: its rows and clicks.");
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
	crash_guard::Remove();
	g_context = nullptr;
}
