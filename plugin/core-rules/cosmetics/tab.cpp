// Inventory | Cosmetics header tabs in the HD inventory panel: the one place to equip a cosmetic. The Cosmetics view
// covers the backpack grid with an inset panel. Its row holds one tile per category, Town Portal, Backlight (the
// cosmetic aura) and Footsteps, showing the equipped option. A tile opens the picker beside them: the category's
// options from data/global/excel/d2rloader/core-rules/cosmetics.txt as a grid in a native scroll view (wheel, arrows
// and bar), clipped, so a part row shows that more follow. Each tile is a stock Chronicle reward slot with a preview
// of the effect alone (tools/cosmetics_art.py renders them at install); a locked option shows the same still in grey,
// ignores clicks, and names its unlock rule in its tooltip. The equipped option carries the Chronicle check mark. A
// picker tooltip opens below its tile, so it covers neither that tile nor the stationary row. The grid is hidden
// while the view shows, so no click reaches an item under it. Every view opens on Inventory, picker closed.
//
// A click saves the choice through EquipCosmetic (chat_commands.cpp), with no chat: the store checks the account unlock
// and keeps one row per character, and the existing display read sends it to a host. D2R's own Chronicle options
// (chronicle.h) need their Chronicle category complete, read here on the UI thread, and D2R's server checks it again.
// The clock thread reads the stored choices for the view while it is open (PollTab), never the UI thread.
//
// Layout: playerinventoryoriginallayouthd.json, with each top-level widget listed by name in the expansion layout (a
// basedOn layout drops base children it does not list), the controller layouts with pad navigation and one toggle
// beside the gold (CosmeticsPadTab), and the legacy layouts with a toggle beside the padlock (CosmeticsLegacyTab) and
// their own sizes (LegacySizes). Every widget starts hidden, so without this part the panel is stock.
#include "tab.h"
#include "tab_view.h"
#include "chronicle.h"

#include "../character_time.h"
#include "../chat_commands.h"
#include "log.h"
#include "part_registry.h"
#include "../player_persistence.h"

#include <D2RLPlugin/custom_tables.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/resources.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <span>

#include <windows.h>

namespace pd2::cosmetics {

namespace {

using D2RL::Widgets::Result;
using D2RL::Widgets::WidgetHandle;

constexpr char Prefix[] = "core-rules/Cosmetics/";
constexpr const char* Panels[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
// A tile is a stock Chronicle reward slot (the frame button), <name>On (the slot's gold frame), <name>Art (the
// preview) and, in the picker, <name>Check (the equipped check mark).
// The equipped tiles: a row (0.7) while no picker shows, else a column (0.55, as the cards) left of the picker.
constexpr const char* EquipTiles[] = {"CosmeticsEquip0", "CosmeticsEquip1", "CosmeticsEquip2"};
constexpr const char* SideTiles[] = {"CosmeticsSide0", "CosmeticsSide1", "CosmeticsSide2"};
static_assert(std::size(EquipTiles) == std::size(Categories) && std::size(SideTiles) == std::size(Categories));
constexpr size_t PoolSize = 24;  // picker cards in the HD layouts: 8 rows of 3 (the legacy one has 9 cards)
// The tiles' sizes in a layout's units. HD: a stock reward slot (300 x 421) at the layout's 0.55 (cards) and 0.7
// (equipped) scale. Legacy (no scroll view, its picker fits 3 rows): one DC6 card size, as legacy draws DC6 unscaled.
struct Sizes {
	Grid picker;
	int pickerView, cardInset, equipWidth, equipHeight, equipInset;
};
constexpr Sizes HdSizes {{.columns = 3, .tileWidth = 165, .tileHeight = 232, .gap = 18, .viewWidth = 546}, 672, 8, 210, 295, 10};
constexpr Sizes LegacySizes {{.columns = 3, .tileWidth = 52, .tileHeight = 73, .gap = 6, .viewWidth = 225}, 231, 3, 52, 73, 3};
constexpr int CheckSize = 29;    // the check mark, at its 0.42 scale (HD only: legacy marks the equipped card gold)
constexpr size_t MaxRows = 64;
constexpr uint32_t WatchFrames = 10;
constexpr ULONGLONG PollMs = 1000;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::CustomTableService* g_tables = nullptr;
D2RL::CustomTables::TableHandle g_table = D2RL::CustomTables::InvalidHandle;

// The clock thread and the table loader write, the UI thread reads.
std::mutex g_lock;
Snapshot g_snapshot;
Row g_rows[MaxRows] {};
std::atomic<size_t> g_rowCount {0};
uint32_t g_seq = 0;
std::atomic<bool> g_want {false};

// UI thread only. g_open: the category whose picker shows, or -1. g_progress, g_class: the local player's, each watch.
bool g_cosmetics = false;
int g_open = -1;
uint32_t g_frames = 0;
// Per panel: what was drawn. The pad and mouse layouts are separate widget trees that D2R swaps when the input changes,
// so the key holds which one, and a swap draws the new tree whole (its layout's "visible": false hides nothing).
uint64_t g_drawn[2] = {~0ull, ~0ull};
chronicle::Progress g_progress;
char g_class = 0;
ULONGLONG g_nextPoll = 0;
bool g_overflowLogged = false;
// The pad's next focus: a click hides the widget it came from (a tab, a tile), so the view focuses what replaces it.
char g_focus[32] = "";
uint32_t g_focusTries = 0;

// The table holds the shipped options; without one (or with a bad one) the header alone loads and the tab stays off.
constexpr char EmptyTable[] = "Category\tChoice\tName\tNote\tRequirement\tPreview\n";
constexpr const char* TablePath = "data/global/excel/d2rloader/core-rules/cosmetics.txt";
#define COSMETIC_TEXT(n, f) \
	D2RL::CustomTables::ColumnDefinition {.structSize = D2RL::CustomTables::ColumnDefinitionSize, .name = n, \
	                                      .type = D2RL::CustomTables::ColumnType::Ascii, \
	                                      .offset = static_cast<uint32_t>(offsetof(Row, f)), \
	                                      .length = static_cast<uint32_t>(sizeof(Row::f))}
const D2RL::CustomTables::ColumnDefinition Columns[] = {
	COSMETIC_TEXT("Category", category),
	D2RL::CustomTables::ColumnDefinition {.structSize = D2RL::CustomTables::ColumnDefinitionSize, .name = "Choice",
	                                      .type = D2RL::CustomTables::ColumnType::Dword,
	                                      .offset = static_cast<uint32_t>(offsetof(Row, choice))},
	COSMETIC_TEXT("Name", name), COSMETIC_TEXT("Note", note), COSMETIC_TEXT("Requirement", requirement),
	COSMETIC_TEXT("Preview", preview),
};
#undef COSMETIC_TEXT

void __cdecl OnTablesLoaded(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*,
                            void*) noexcept {
	using namespace D2RL::CustomTables;
	TableInfo info {.structSize = TableInfoSize};
	Row rows[MaxRows];
	size_t count = 0;
	if (g_tables->getTableInfo(context, g_table, TableBank::Rotw, &info) == D2RL::CustomTables::Result::Success &&
	    info.state == TableState::Ready && info.rowSize == sizeof(Row) && info.rowCount <= MaxRows &&
	    (info.rowCount == 0 || g_tables->copyRows(context, g_table, TableBank::Rotw, info.revision, rows,
	                                              static_cast<uint64_t>(info.rowCount) * sizeof(Row)) == D2RL::CustomTables::Result::Success)) {
		count = info.rowCount;
	} else {
		plog::Warn("cosmetics tab: the options table did not load (state %u, %u rows)", static_cast<uint32_t>(info.state),
		           info.rowCount);
	}
	std::lock_guard lock(g_lock);
	std::copy_n(rows, count, g_rows);
	g_rowCount = count;
	++g_seq;
}

auto Find(WidgetHandle panel, const char* name, WidgetHandle& out) noexcept -> bool {
	return g_widgets->findWidget(g_context, panel, name, &out) == Result::Success;
}

// A hidden button still takes the hover (inventory_lock.cpp): it is enabled only while shown and usable.
void Show(WidgetHandle panel, const char* name, bool on, int enabled = -1) noexcept {
	WidgetHandle w {};
	if (!Find(panel, name, w)) return;
	g_widgets->setWidgetVisible(g_context, w, on);
	if (enabled >= 0) g_widgets->setWidgetEnabled(g_context, w, on && enabled);
}

// Moves a widget to x, y (keeping its size); x < 0 keeps it where it is.
void Place(WidgetHandle w, int x, int y) noexcept {
	D2RL::Widgets::Rect r {};
	if (x < 0 || g_widgets->getWidgetRect(g_context, w, &r) != Result::Success || (r.x == x && r.y == y)) return;
	r.x = x;
	r.y = y;
	g_widgets->setWidgetRect(g_context, w, &r);
}

struct TileState {
	bool shown = false;
	const char* art = "";
	const char* tooltip = "";
	bool gold = false;     // the open category, or the equipped option
	bool checked = false;  // the equipped option (picker only)
	bool enabled = true;
	int x = -1, y = -1;    // picker tiles: their place in the scroll view
	int width = 0, height = 0, inset = 0;  // the slot as scaled
};

void Tile(WidgetHandle panel, const char* tile, const TileState& t) noexcept {
	char name[48];
	WidgetHandle frame {}, gold {}, art {}, check {};
	const bool found = Find(panel, tile, frame) && (std::snprintf(name, sizeof(name), "%sOn", tile), Find(panel, name, gold)) &&
	                   (std::snprintf(name, sizeof(name), "%sArt", tile), Find(panel, name, art));
	std::snprintf(name, sizeof(name), "%sCheck", tile);
	const bool hasCheck = Find(panel, name, check);
	if (!found) return;
	D2RL::Widgets::Rect r {};
	if (t.shown) {
		Place(frame, t.x, t.y);
		Place(gold, t.x, t.y);
		if (hasCheck) Place(check, t.x < 0 ? -1 : t.x + t.width - CheckSize - t.inset, t.y + t.height - CheckSize - t.inset);
		if (g_widgets->getWidgetRect(g_context, frame, &r) == Result::Success) {
			// the rect is the slot sprite's own size: the layout's scale is not in it
			const D2RL::Widgets::Rect box {r.x + t.inset, r.y + t.inset, t.width - 2 * t.inset, t.height - 2 * t.inset};
			g_widgets->setImageSprite(g_context, art, t.art, &box);
		}
		g_widgets->setTooltipText(g_context, frame, t.tooltip);
	}
	g_widgets->setWidgetVisible(g_context, frame, t.shown);
	g_widgets->setWidgetEnabled(g_context, frame, t.shown && t.enabled);
	g_widgets->setWidgetVisible(g_context, gold, t.shown && t.gold);
	g_widgets->setWidgetVisible(g_context, art, t.shown);
	if (hasCheck) g_widgets->setWidgetVisible(g_context, check, t.shown && t.checked);
}

// Draw everything that depends on the options, the snapshot and the open picker.
void Draw(WidgetHandle panel, std::span<const Row> rows, const Snapshot& s) noexcept {
	const bool on = g_cosmetics;
	WidgetHandle label {};
	if (Find(panel, "CosmeticsPadTabText", label)) g_widgets->setText(g_context, label, on ? "Inventory" : "Cosmetics");
	// the legacy layout's toggle beside the padlock names the view it switches to
	const bool legacy = Find(panel, "CosmeticsLegacyTab", label);
	if (legacy) g_widgets->setTooltipText(g_context, label, on ? "Inventory" : "Cosmetics");
	const Sizes& z = legacy ? LegacySizes : HdSizes;
	const Grid& grid = z.picker;
	const bool picking = on && g_open >= 0;
	for (size_t c = 0; c < std::size(EquipTiles); ++c) {
		const auto box = Box(rows, s, c);
		Tile(panel, EquipTiles[c], {.shown = on && !picking && *box.art, .art = box.art, .tooltip = box.tooltip,
		                            .enabled = s.valid, .width = z.equipWidth, .height = z.equipHeight, .inset = z.equipInset});
		Tile(panel, SideTiles[c], {.shown = picking && *box.art, .art = box.art, .tooltip = box.tooltip,
		                           .gold = g_open == static_cast<int>(c), .enabled = s.valid,
		                           .width = grid.tileWidth, .height = grid.tileHeight, .inset = z.cardInset});
	}
	const size_t count = picking ? Count(rows, static_cast<size_t>(g_open)) : 0;
	if (count > PoolSize && !g_overflowLogged) {
		g_overflowLogged = true;
		plog::Warn("cosmetics tab: %zu options, the picker shows the first %zu", count, PoolSize);
	}
	const size_t shown = count < PoolSize ? count : PoolSize;
	WidgetHandle content {};
	if (Find(panel, "CosmeticsPickerContent", content)) {
		D2RL::Widgets::Rect r {};
		if (g_widgets->getWidgetRect(g_context, content, &r) == Result::Success) {
			r.height = grid.ContentHeight(shown);
			g_widgets->setWidgetRect(g_context, content, &r);
		}
	}
	Show(panel, "CosmeticsPicker", picking);
	// the scrollbar only appears when the options overflow the viewport, as in stock lists
	const bool overflow = picking && grid.ContentHeight(shown) > z.pickerView;
	Show(panel, "CosmeticsPickerTrack", overflow);
	Show(panel, "CosmeticsPickerScroll", overflow);
	char tile[32];
	for (size_t i = 0; i < PoolSize; ++i) {
		const auto cell = i < shown ? Cell(rows, s, static_cast<size_t>(g_open), i) : CellView {};
		std::snprintf(tile, sizeof(tile), "CosmeticsPick%zu", i);
		// a disabled button shows no tooltip in game, so a locked tile stays enabled and Equip refuses it
		Tile(panel, tile, {.shown = cell.shown, .art = cell.art, .tooltip = cell.tooltip, .gold = cell.equipped,
		                   .checked = cell.equipped, .x = grid.X(shown, i), .y = grid.Y(i),
		                   .width = grid.tileWidth, .height = grid.tileHeight, .inset = z.cardInset});
	}
}

// The tab's art is derived from Blizzard art, so installs copy it from a local folder (tools/cosmetics_art.py) and a
// build can lack it. Without it the tab stays off: its buttons would draw their labels with no sprite behind them.
bool g_art = false;

bool ArtInstalled(const D2RL::PluginContext* context) noexcept {
	if (!context->modDirectory || !*context->modDirectory || !context->activeMod || !*context->activeMod) return false;
	try {
		const std::filesystem::path root(context->modDirectory), mod(context->activeMod);
		const auto mpq = std::filesystem::path(mod.native() + L".mpq");
		const std::filesystem::path art = "data/hd/global/ui/panel/pd2r/cosmetics_backdrop.sprite";
		std::error_code ec;
		for (const auto& path : {root / mpq / art, root / mod / mpq / art, root / art})
			if (std::filesystem::exists(path, ec)) return true;
	} catch (...) {
	}
	return false;
}

// The pad layouts move focus by their navigation fields; a mouse layout needs none.
void Focus(WidgetHandle panel) noexcept {
	WidgetHandle target {};
	D2RL::Widgets::State state {};
	if (!*g_focus || g_widgets->getWidgetState(g_context, panel, &state) != Result::Success || !state.visible) return;
	if (!Find(panel, "InventoryLockOnArt", target)) *g_focus = '\0';  // only the controller layouts have it
	else if ((Find(panel, g_focus, target) && g_widgets->focusWidget(g_context, target) == Result::Success) || ++g_focusTries > 30)
		*g_focus = '\0';
}

void Sync(WidgetHandle panel, size_t slot) noexcept {
	WidgetHandle probe {};
	const bool supported = g_art && CosmeticCommandsAvailable() && g_rowCount > 0 && Find(panel, "CosmeticsBackdrop", probe);
	if (!supported) g_cosmetics = false;
	// no early return when unsupported: the layout's "visible": false does not hide these widgets, so this does
	const bool on = g_cosmetics;
	if (!on) g_open = -1;
	Show(panel, "title", !supported);
	Show(panel, "CosmeticsTabInventory", supported && on, 1);
	Show(panel, "CosmeticsTabInventoryOn", supported && !on, 1);
	Show(panel, "CosmeticsTabCosmetics", supported && !on, 1);
	Show(panel, "CosmeticsTabCosmeticsOn", supported && on, 1);
	// the pad layouts have one toggle beside the gold instead, shown in both views so it keeps the pad focus
	Show(panel, "CosmeticsPadTab", supported, 1);
	Show(panel, "CosmeticsPadTabText", supported);
	Show(panel, "CosmeticsLegacyTab", supported, 1);
	// the hidden grid would still take clicks that fall between the Cosmetics tiles and pick up items
	Show(panel, "grid", !on, 1);
	Show(panel, "CosmeticsBackdrop", on);
	const ULONGLONG now = GetTickCount64();
	if (on && now >= g_nextPoll) {
		g_want.store(true);
		g_nextPoll = now + PollMs;
	}
	Snapshot snapshot;
	Row rows[MaxRows];
	size_t count;
	uint32_t seq;
	{
		std::lock_guard lock(g_lock);
		snapshot = g_snapshot;
		snapshot.progress = g_progress;
		snapshot.classLetter = g_class;
		count = g_rowCount;
		std::copy_n(g_rows, count, rows);
		seq = g_seq;
	}
	// Redraw only on a change: icons and tooltips are not set every frame.
	const uint64_t drawn = static_cast<uint64_t>(seq) << 32 | static_cast<uint64_t>(static_cast<uint8_t>(g_class)) << 16 |
	                       static_cast<uint64_t>(Find(panel, "CosmeticsLegacyTab", probe)) << 13 |  // the legacy layout
	                       static_cast<uint64_t>(Find(panel, "InventoryLockOnArt", probe)) << 12 |  // the pad layout
	                       static_cast<uint64_t>(snapshot.progress.footsteps) << 11 |
	                       static_cast<uint64_t>(snapshot.progress.level >= 99) << 10 |
	                       static_cast<uint64_t>(snapshot.progress.portal) << 9 |
	                       static_cast<uint64_t>(snapshot.progress.backlight) << 8 | static_cast<uint64_t>(g_open + 1) << 2 |
	                       static_cast<uint64_t>(supported) << 1 | static_cast<uint64_t>(on);
	if (drawn != g_drawn[slot]) {
		g_drawn[slot] = drawn;
		Draw(panel, std::span<const Row>(rows, count), snapshot);
	}
	Focus(panel);
}

// The stock Chronicle rewards panel keeps its progress and reward art, but its reward ticks are hidden: the Cosmetics
// tab is the one place to equip, and chronicle::Decide writes a setting changed anyway back to the stored choice.
void HideChronicleTicks() noexcept {
	WidgetHandle panel {}, entry {}, tick {};
	D2RL::Widgets::State state {};
	if (g_widgets->findPanel(g_context, "ChronicleRewardsPanel", &panel) != Result::Success ||
	    g_widgets->getWidgetState(g_context, panel, &state) != Result::Success || !state.visible) return;
	for (const char* name : {"UniquesRewards", "SetsRewards", "RunewordsRewards"}) {
		if (!Find(panel, name, entry) || !Find(entry, "ToggleSkillCheck", tick)) continue;
		g_widgets->setWidgetVisible(g_context, tick, false);
		g_widgets->setWidgetEnabled(g_context, tick, false);
	}
}

void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	if (++g_frames % WatchFrames != 0) return;
	// Without the tab (no art or no store) the stock Chronicle panel stays the way to toggle D2R's rewards.
	if (g_art && CosmeticCommandsAvailable()) {
		chronicle::Tick();
		HideChronicleTicks();
	}
	g_progress = chronicle::ReadProgress();
	g_class = chronicle::ClassLetter();
	WidgetHandle found[std::size(Panels)] {};
	bool open = false;
	for (size_t i = 0; i < std::size(Panels); ++i) {
		if (g_widgets->findPanel(g_context, Panels[i], &found[i]) != Result::Success) continue;
		D2RL::Widgets::State state {};
		open |= g_widgets->getWidgetState(g_context, found[i], &state) != Result::Success || state.visible;
	}
	if (!open) {  // a closed panel reopens on Inventory, with the grid shown
		g_cosmetics = false;
		*g_focus = '\0';
	}
	for (size_t i = 0; i < std::size(Panels); ++i)
		if (found[i] != D2RL::Widgets::InvalidHandle) Sync(found[i], i);
}

// The picker cell of the category's equipped option, else the first.
auto EquippedIndex(size_t category) noexcept -> size_t {
	std::lock_guard lock(g_lock);
	const std::span<const Row> rows(g_rows, g_rowCount.load());
	for (size_t i = 0; i < PoolSize; ++i)
		if (const Row* r = Option(rows, category, i); r && g_snapshot.valid && static_cast<int>(r->choice) == Selected(g_snapshot, category))
			return i;
	return 0;
}

// A cell click equips an unlocked option; the store checks the unlock again. A locked cell stays clickable only for its
// tooltip, so its click does nothing.
void Equip(size_t index) noexcept {
	if (g_open < 0) return;
	const auto category = static_cast<size_t>(g_open);
	Snapshot snapshot;
	Row row;
	{
		std::lock_guard lock(g_lock);
		const Row* r = Option(std::span<const Row>(g_rows, g_rowCount.load()), category, index);
		if (!r) return;
		row = *r;
		snapshot = g_snapshot;
	}
	snapshot.progress = g_progress;
	if (Allows(snapshot, category, row.choice)) EquipCosmetic(static_cast<Cosmetic>(category), static_cast<int>(row.choice));
}

auto OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
    -> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->target == nullptr || event->command == nullptr || event->text == nullptr ||
	    std::strcmp(event->target, "PanelManager") != 0 || std::strcmp(event->command, "OpenPanel") != 0 ||
	    std::strncmp(event->text, Prefix, sizeof(Prefix) - 1) != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	const char* what = event->text + sizeof(Prefix) - 1;
	if (std::strcmp(what, "Inventory") == 0) {
		g_cosmetics = false;
		std::snprintf(g_focus, sizeof(g_focus), "grid");
	} else if (std::strcmp(what, "Cosmetics") == 0 || (std::strcmp(what, "Toggle") == 0 && !g_cosmetics)) {
		g_cosmetics = CosmeticCommandsAvailable();
		g_nextPoll = 0;
		std::snprintf(g_focus, sizeof(g_focus), "%s", EquipTiles[0]);
	} else if (std::strcmp(what, "Toggle") == 0) {
		g_cosmetics = false;  // the pad keeps its focus on the toggle
	} else if (std::strncmp(what, "Box", 3) == 0 && what[3] >= '0' && what[3] < '0' + static_cast<char>(std::size(EquipTiles))) {
		const int category = what[3] - '0';
		g_open = g_open == category ? -1 : category;  // the open tile closes its picker
		if (g_open < 0) std::snprintf(g_focus, sizeof(g_focus), "%s", EquipTiles[category]);
		else std::snprintf(g_focus, sizeof(g_focus), "CosmeticsPick%zu", EquippedIndex(static_cast<size_t>(category)));
	} else if (std::strncmp(what, "Cell", 4) == 0 && what[4] >= '0' && what[4] <= '9') {
		Equip(static_cast<size_t>(std::atoi(what + 4)));
		g_nextPoll = GetTickCount64() + 500;  // the write commits on the store thread, then RefreshCosmetics
	}
	g_focusTries = 0;
	g_frames = WatchFrames - 1;  // show the change on the next frame
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	g_art = ArtInstalled(context);
	if (!g_art) plog::Warn("cosmetics tab: off, its art is not installed (run tools/cosmetics_art.py, then install)");
	const D2RL::SharedEventService* events = nullptr;
	const D2RL::OverlayService* overlay = nullptr;
	const D2RL::ResourceService* resources = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const bool widgets = context->QueryService(&g_widgets) == D2RL::ServiceQueryResult::Success &&
	                     D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd);
	const bool shared = context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize);
	const bool frames = context->QueryService(&overlay) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceRequiredSize);
	const bool tables = context->QueryService(&g_tables) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasCustomTableServiceField(g_tables, D2RL::CustomTableServiceRequiredSize) &&
	                    context->QueryService(&resources) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasResourceServiceField(resources, D2RL::ResourceServiceRequiredSize) &&
	                    context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize);
	if (!(widgets && shared && frames && tables)) {
		std::snprintf(report, size, "FAILED (service missing: widget %d, event %d, overlay %d, table %d)", widgets, shared,
		              frames, tables);
		return;
	}
	const D2RL::Resources::ResourceRegistration empty {.structSize = D2RL::Resources::ResourceRegistrationSize,
	                                                   .path = TablePath,
	                                                   .bytes = EmptyTable,
	                                                   .byteCount = sizeof(EmptyTable) - 1};
	D2RL::Resources::RegistrationHandle resource = D2RL::Resources::InvalidHandle;
	const D2RL::CustomTables::TableRegistration table {.structSize = D2RL::CustomTables::TableRegistrationSize,
	                                                   .name = "cosmetics",
	                                                   .banks = D2RL::CustomTables::TableBank::Rotw,
	                                                   .rowSize = sizeof(Row),
	                                                   .columns = Columns,
	                                                   .columnCount = static_cast<uint32_t>(std::size(Columns)),
	                                                   .columnStride = D2RL::CustomTables::ColumnDefinitionSize};
	const D2RL::Lifecycle::DataTablesLoadedListener loaded {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                        .callback = OnTablesLoaded};
	D2RL::Lifecycle::ListenerHandle loadedHandle = D2RL::Lifecycle::InvalidHandle;
	if (resources->registerResource(context, &empty, &resource) != D2RL::Resources::Result::Success ||
	    g_tables->registerTable(context, &table, &g_table) != D2RL::CustomTables::Result::Success ||
	    lifecycle->registerDataTablesLoadedListener(context, &loaded, &loadedHandle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, size, "FAILED (the options table was refused)");
		return;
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
	char chronicle[96] = "Chronicle rewards on";
	chronicle::Resolve(context->exeBase, chronicle, sizeof(chronicle));
	std::snprintf(report, size, "ok (%s; %s)", CosmeticCommandsAvailable() ? "saving on" : "saving OFF, tab hidden", chronicle);
}

parts::PartReg g_part(165, "cosmetictab", Install);  // after "chat": it runs /portal and /aura

}  // namespace

void PollTab() noexcept {
	if (!g_want.exchange(false)) return;
	Snapshot next;
	const auto identity = playtime::CosmeticIdentity();
	if (identity.key[0]) {
		const auto aura = persistence::ReadAura(identity.View());
		const auto portal = persistence::ReadPortal(identity.View());
		const auto footsteps = persistence::ReadFootsteps(identity.View());
		if (aura && portal && footsteps) next = {true, *aura, *portal, *footsteps};
	} else if (playtime::IsReplicaSession() && g_context) {
		// a TCP/IP guest knows its character only once the host binds it: ask, as the cosmetic chat commands do
		playtime::RequestReplicaBinding(g_context);
	}
	std::lock_guard lock(g_lock);
	g_snapshot = next;
	++g_seq;
}

}  // namespace pd2::cosmetics
