// Inventory | Cosmetics header tabs in the HD inventory panel: the one place to equip a cosmetic. The Cosmetics view
// covers the backpack grid with an inset panel. Its row holds one tile per category, Town Portal, Backlight (the
// cosmetic aura), Footsteps and Back, showing the equipped option. A tile opens the picker beside them: the category's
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
// basedOn layout drops base children it does not list), and the legacy layouts with a toggle beside the padlock
// (CosmeticsLegacyTab) and their own sizes (LegacySizes). Every widget starts hidden, so without this part the panel
// is stock.
//
// A controller gets its own Cosmetics tab instead: a plugin panel (core-rules/CosmeticsPanel) that the controller UI
// switcher lists after Inventory, so the page buttons reach it. The SDK route always opens the player inventory beside
// it; the page shows alone, so ParkInventory moves that inventory off screen and disables it while the page is open
// and puts it back when the page closes. Category tabs, a scrolling grid of the options, and a large preview of the
// focused option with its name, note and unlock rule in text below it (no tooltips to overlap). It shares the options,
// snapshot and EquipCosmetic.
#include "tab.h"
#include "tab_view.h"
#include "chronicle.h"

#include "../character_time.h"
#include "../chat_commands.h"
#include "log.h"
#include "mod_resources.h"
#include "part_registry.h"
#include "../player_persistence.h"
#include "account_appearance.h"

#include <D2RLPlugin/custom_tables.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/resources.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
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
// The equipped tiles: a row (0.7) while no picker shows, else a column (HD 0.42, so four fit) left of the picker. The
// legacy layouts have no Back tiles: its wings draw in HD only, and a missing tile stays hidden.
constexpr const char* EquipTiles[] = {"CosmeticsEquip0", "CosmeticsEquip1", "CosmeticsEquip2", "CosmeticsEquip3"};
constexpr const char* SideTiles[] = {"CosmeticsSide0", "CosmeticsSide1", "CosmeticsSide2", "CosmeticsSide3"};
static_assert(std::size(EquipTiles) == std::size(Categories) && std::size(SideTiles) == std::size(Categories));
constexpr size_t PoolSize = 24;  // picker cards in the HD layouts: 8 rows of 3 (the legacy one has 9 cards)
// The tiles' sizes in a layout's units. HD: a stock reward slot (300 x 421) at the layout's 0.55 (cards) and 0.7
// (equipped) scale. Legacy (no scroll view, its picker fits 3 rows): one DC6 card size, as legacy draws DC6 unscaled.
struct Sizes {
	Grid picker;
	int pickerView, cardInset, equipWidth, equipHeight, equipInset, sideWidth, sideHeight, sideInset;
};
constexpr Sizes HdSizes {{.columns = 3, .tileWidth = 165, .tileHeight = 232, .gap = 18, .viewWidth = 546}, 672, 8, 210, 295, 10,
                         126, 177, 6};
constexpr Sizes LegacySizes {{.columns = 3, .tileWidth = 52, .tileHeight = 73, .gap = 6, .viewWidth = 225}, 231, 3, 52, 73, 3,
                             52, 73, 3};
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
DrawCache g_drawn[2];
chronicle::Progress g_progress;
char g_class = 0;
ULONGLONG g_nextPoll = 0;
bool g_overflowLogged = false;
// The controller panel. g_padCategory: the category shown; g_padFocus: the focused option, or -1. g_padFocusNext: a
// widget to focus once it shows (the equipped option when the panel opens or the category changes).
constexpr char PadPanelId[] = "CosmeticsPanel";
constexpr char PadPanel[] = "core-rules/CosmeticsPanel";
constexpr char PadTabLabel[] = "@d2r:pd2rCosmeticsTab";  // the mod's own strings are D2R's namespace
constexpr Grid PadGrid {.columns = 3, .tileWidth = 300, .tileHeight = 421, .gap = 24, .viewWidth = 948};  // full size slots
constexpr int PadView = 1080, PadInset = 14;
constexpr D2RL::Widgets::Rect PadPreviewBox {773, 353, 364, 521};  // inside the 1.3 scale slot at 760, 340
// The stock inventory panels the route pairs with the page: parked off screen (and disabled) while the page is open.
constexpr const char* InventoryPanels[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
constexpr int ParkOffset = 100000;
struct Parked {
	WidgetHandle panel = D2RL::Widgets::InvalidHandle;
	D2RL::Widgets::Rect rect {};
	bool enabled = true;
	bool on = false;
} g_parked[std::size(InventoryPanels)];
bool g_padOnCard = false;  // the last focus was an option card (up from a card returns to the shown category)
char g_padLast[16] {};      // the last focused tab or card: focus that leaves the page goes back to it
const D2RL::PanelService* g_panels = nullptr;
bool g_padOpen = false;
int g_padCategory = 0;
int g_padFocus = -1;
uint64_t g_padDrawn = ~0ull;
char g_padFocusNext[32] = "";
uint32_t g_padFocusTries = 0;

// The table holds the shipped options; without one (or with a bad one) the header alone loads and the tab stays off.
constexpr char EmptyTable[] = "Category\tChoice\tName\tNote\tRequirement\tPreview\tMilestone\n";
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
	COSMETIC_TEXT("Preview", preview), COSMETIC_TEXT("Milestone", milestone),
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
constexpr char Unverified[] = "Cosmetics save once the host verifies this character. Move to verify it.";

void Draw(WidgetHandle panel, std::span<const Row> rows, const Snapshot& s) noexcept {
	const bool on = g_cosmetics;
	WidgetHandle label {};
	// the legacy layout's toggle beside the padlock names the view it switches to
	const bool legacy = Find(panel, "CosmeticsLegacyTab", label);
	if (legacy) g_widgets->setTooltipText(g_context, label, on ? "Inventory" : "Cosmetics");
	const Sizes& z = legacy ? LegacySizes : HdSizes;
	const Grid& grid = z.picker;
	const bool picking = on && g_open >= 0;
	// a TCP/IP guest saves only once the host verifies its character: the tiles say so instead of going dead (#3427)
	const bool unverified = !s.valid && playtime::IsReplicaSession();
	for (size_t c = 0; c < std::size(EquipTiles); ++c) {
		const auto box = Box(rows, s, c);
		Tile(panel, EquipTiles[c], {.shown = on && !picking && *box.art, .art = box.art,
		                            .tooltip = unverified ? Unverified : box.tooltip, .enabled = s.valid || unverified,
		                            .width = z.equipWidth, .height = z.equipHeight, .inset = z.equipInset});
		Tile(panel, SideTiles[c], {.shown = picking && *box.art, .art = box.art, .tooltip = box.tooltip,
		                           .gold = g_open == static_cast<int>(c), .enabled = s.valid,
		                           .width = z.sideWidth, .height = z.sideHeight, .inset = z.sideInset});
		char labelName[32];
		std::snprintf(labelName, sizeof(labelName), "CosmeticsLabel%zu", c);
		Show(panel, labelName, on && !picking && *box.art);  // ivory names over the row (#3424: the owner found none legible)
		std::snprintf(labelName, sizeof(labelName), "CosmeticsSideLabel%zu", c);
		Show(panel, labelName, picking && *box.art);
	}
	WidgetHandle title {};
	if (Find(panel, "CosmeticsPickerTitle", title)) {
		if (picking) g_widgets->setText(g_context, title, Categories[g_open].name);
		g_widgets->setWidgetVisible(g_context, title, picking);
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
		constexpr auto art = "data/hd/global/ui/panel/pd2r/cosmetics_backdrop.sprite";
		if (pd2::resources::Reader(context).Contains(art)) return true;
		// Some loose installs supply the shared mods directory.
		const std::filesystem::path root(context->modDirectory), mod(context->activeMod);
		std::error_code ec;
		return std::filesystem::is_directory(root, ec) &&
		       std::filesystem::exists(root / mod / (mod.native() + L".mpq") / art, ec);
	} catch (...) {
	}
	return false;
}

void Sync(WidgetHandle panel, size_t slot, bool visible) noexcept {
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
	if (g_drawn[slot].Update(visible, drawn)) {
		Draw(panel, std::span<const Row>(rows, count), snapshot);
	}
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

void SyncPad(WidgetHandle panel) noexcept;

// Moves the paired inventory off screen while the controller page is open, and back (rect and enabled as they were)
// once it closes. Every frame, so the inventory never shows beside the page nor stays away from the next panel.
void ParkInventory() noexcept {
	WidgetHandle pad {};
	D2RL::Widgets::State state {};
	const bool open = g_widgets->findPanel(g_context, PadPanel, &pad) == Result::Success &&
	                  g_widgets->getWidgetState(g_context, pad, &state) == Result::Success && state.visible;
	for (size_t i = 0; i < std::size(InventoryPanels); ++i) {
		Parked& p = g_parked[i];
		if (open && !p.on) {
			WidgetHandle inv {};
			if (g_widgets->findPanel(g_context, InventoryPanels[i], &inv) != Result::Success ||
			    g_widgets->getWidgetRect(g_context, inv, &p.rect) != Result::Success)
				continue;
			p.enabled = g_widgets->getWidgetState(g_context, inv, &state) != Result::Success || state.enabled;
			D2RL::Widgets::Rect away = p.rect;
			away.x += ParkOffset;
			if (g_widgets->setWidgetRect(g_context, inv, &away) != Result::Success) continue;
			g_widgets->setWidgetEnabled(g_context, inv, false);
			// hidden too, so its panel legends (Open Cube) leave the help bar; the page that shows it next opens it
			// again, so the restore below never makes it visible itself
			g_widgets->setWidgetVisible(g_context, inv, false);
			p.panel = inv;
			p.on = true;
		} else if (!open && p.on) {
			p.on = false;
			// the Inventory page places its panel itself as it opens: a rect it already moved stays where it is
			D2RL::Widgets::Rect now {};
			if (g_widgets->getWidgetRect(g_context, p.panel, &now) == Result::Success && now.x == p.rect.x + ParkOffset)
				g_widgets->setWidgetRect(g_context, p.panel, &p.rect);
			g_widgets->setWidgetEnabled(g_context, p.panel, p.enabled);
			// the page focused nothing while the panel was disabled: give the Inventory page its default focus back,
			// unless the Mercenary page holds the inventory beside the hireling
			WidgetHandle hireling {}, grid {};
			const bool shown = g_widgets->getWidgetState(g_context, p.panel, &state) == Result::Success && state.visible;
			const bool mercenary = g_widgets->findPanel(g_context, "HirelingInventoryPanel", &hireling) == Result::Success &&
			                       g_widgets->getWidgetState(g_context, hireling, &state) == Result::Success && state.visible;
			if (shown && !mercenary && Find(p.panel, "grid", grid)) g_widgets->focusWidget(g_context, grid);
		}
	}
}

void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	chronicle::DrawTrails();
	if (g_panels) ParkInventory();
	if (++g_frames % WatchFrames != 0) return;
	// Without the tab (no art or no store) the stock Chronicle panel stays the way to toggle D2R's rewards.
	if (g_art && CosmeticCommandsAvailable()) {
		chronicle::Tick();
		HideChronicleTicks();
	}
	g_progress = chronicle::ReadProgress();
	g_class = chronicle::ClassLetter();
	WidgetHandle found[std::size(Panels)] {};
	bool shown[std::size(Panels)] {};
	bool open = false;
	for (size_t i = 0; i < std::size(Panels); ++i) {
		if (g_widgets->findPanel(g_context, Panels[i], &found[i]) != Result::Success) continue;
		D2RL::Widgets::State state {};
		shown[i] = g_widgets->getWidgetState(g_context, found[i], &state) != Result::Success || state.visible;
		open |= shown[i];
	}
	if (!open) g_cosmetics = false;  // a closed panel reopens on Inventory, with the grid shown
	for (size_t i = 0; i < std::size(Panels); ++i)
		if (found[i] != D2RL::Widgets::InvalidHandle) Sync(found[i], i, shown[i]);
	WidgetHandle pad {};
	if (g_widgets->findPanel(g_context, PadPanel, &pad) == Result::Success) SyncPad(pad);
	else g_padOpen = false;
}

// The picker cell of the category's equipped option, else the first.
auto EquippedIndex(size_t category) noexcept -> size_t {
	std::lock_guard lock(g_lock);
	const std::span<const Row> rows(g_rows, g_rowCount.load());
	for (size_t i = 0; i < PoolSize; ++i)
		if (const Row* r = Option(rows, category, i); r && Equipped(g_snapshot, category, *r))
			return i;
	return 0;
}

// A cell click equips an unlocked option; the store checks the unlock again. A locked cell stays clickable only for its
// tooltip, so its click does nothing.
void Equip(size_t category, size_t index) noexcept {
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
	if (Allows(snapshot, category, row)) EquipCosmetic(static_cast<Cosmetic>(category), static_cast<int>(row.choice));
}

// The controller panel shows a category: its options, and the equipped one focused.
void PadShow(int category) noexcept {
	g_padCategory = category;
	g_padFocus = -1;
	std::snprintf(g_padFocusNext, sizeof(g_padFocusNext), "PadOpt%zu", EquippedIndex(static_cast<size_t>(category)));
	g_padFocusTries = 0;
}

void SetText(WidgetHandle panel, const char* name, const char* text) noexcept {
	WidgetHandle w {};
	if (Find(panel, name, w)) g_widgets->setText(g_context, w, text);
}

void DrawPad(WidgetHandle panel, std::span<const Row> rows, const Snapshot& s) noexcept {
	const auto category = static_cast<size_t>(g_padCategory);
	char name[32];
	for (size_t c = 0; c < std::size(Categories); ++c) {
		std::snprintf(name, sizeof(name), "PadCat%zuOn", c);
		Show(panel, name, c == category);
		std::snprintf(name, sizeof(name), "PadCat%zuText", c);
		Show(panel, name, c != category);
		std::snprintf(name, sizeof(name), "PadCat%zuTextOn", c);
		Show(panel, name, c == category);
	}
	const size_t count = Count(rows, category);
	const size_t shown = count < PoolSize ? count : PoolSize;
	WidgetHandle content {};
	D2RL::Widgets::Rect r {};
	if (Find(panel, "PadOptionsContent", content) && g_widgets->getWidgetRect(g_context, content, &r) == Result::Success) {
		r.height = PadGrid.ContentHeight(shown) + 16;
		g_widgets->setWidgetRect(g_context, content, &r);
	}
	const bool overflow = PadGrid.ContentHeight(shown) > PadView;
	Show(panel, "PadTrack", overflow);
	Show(panel, "PadScroll", overflow);
	for (size_t i = 0; i < PoolSize; ++i) {
		const auto cell = i < shown ? Cell(rows, s, category, i) : CellView {};
		std::snprintf(name, sizeof(name), "PadOpt%zu", i);
		// the text below the preview names the option, so the cards carry no tooltip to overlap it
		// gold is the focus (the slot's hovered frame); the equipped option has the check and the text below
		Tile(panel, name, {.shown = cell.shown, .art = cell.art, .tooltip = "", .gold = false, .checked = cell.equipped,
		                   .x = PadGrid.X(PoolSize, i), .y = PadGrid.Y(i), .width = PadGrid.tileWidth,
		                   .height = PadGrid.tileHeight, .inset = PadInset});
	}
	// the large preview: the focused option, else the equipped one
	const size_t equipped = [&] {
		for (size_t i = 0; i < shown; ++i)
			if (const Row* o = Option(rows, category, i); o && Equipped(s, category, *o)) return i;
		return size_t {0};
	}();
	const size_t focus = g_padFocus >= 0 && static_cast<size_t>(g_padFocus) < shown ? static_cast<size_t>(g_padFocus) : equipped;
	const Row* o = Option(rows, category, focus);
	const auto cell = Cell(rows, s, category, focus);
	WidgetHandle art {};
	if (Find(panel, "PadPreviewArt", art)) {
		if (o) g_widgets->setImageSprite(g_context, art, cell.art, &PadPreviewBox);
		g_widgets->setWidgetVisible(g_context, art, o != nullptr);
	}
	SetText(panel, "PadName", o ? o->name : "");
	SetText(panel, "PadNote", cell.note);
	char rule[96] = "";
	if (!s.valid && playtime::IsReplicaSession())
		std::snprintf(rule, sizeof(rule), "%s", Unverified);
	else if (o && (s.valid || PreviewOnly(s, *o)) && !cell.unlocked)
		std::snprintf(rule, sizeof(rule), "Locked: %s", o->requirement);
	SetText(panel, "PadRule", rule);
	const Row* worn = s.valid ? Option(rows, category, equipped) : nullptr;
	char line[96] = "";
	if (worn && o && worn != o) std::snprintf(line, sizeof(line), "Equipped: %s", worn->name);
	else if (worn) std::snprintf(line, sizeof(line), "Equipped");
	SetText(panel, "PadEquipped", line);
}

void SyncPad(WidgetHandle panel) noexcept {
	D2RL::Widgets::State state {};
	if (g_widgets->getWidgetState(g_context, panel, &state) != Result::Success || !state.visible) {
		g_padOpen = false;
		return;
	}
	if (!g_padOpen) {  // each opening starts on Town Portal, with the equipped option focused
		g_padOpen = true;
		g_padOnCard = false;
		*g_padLast = '\0';
		g_padDrawn = ~0ull;
		g_nextPoll = 0;
		PadShow(0);
	}
	const ULONGLONG now = GetTickCount64();
	if (now >= g_nextPoll) {
		g_want.store(true);
		g_nextPoll = now + PollMs;
	}
	char name[32];
	WidgetHandle w {};
	bool held = false;
	// a focused category tab shows its category, as a tab row does; the preview then shows what is equipped
	for (int c = 0; c < static_cast<int>(std::size(Categories)); ++c) {
		std::snprintf(name, sizeof(name), "PadCat%d", c);
		if (Find(panel, name, w) && g_widgets->getWidgetState(g_context, w, &state) == Result::Success && state.focused) {
			if (g_padOnCard && c != g_padCategory) {  // up from a card lands on one fixed tab: move to the shown one
				std::snprintf(g_padFocusNext, sizeof(g_padFocusNext), "PadCat%d", g_padCategory);
				g_padFocusTries = 0;
			} else {
				g_padCategory = c;
			}
			g_padFocus = -1;
			g_padOnCard = false;
			held = true;
			std::snprintf(g_padLast, sizeof(g_padLast), "%s", name);
		}
	}
	for (size_t i = 0; i < PoolSize; ++i) {
		std::snprintf(name, sizeof(name), "PadOpt%zu", i);
		if (Find(panel, name, w) && g_widgets->getWidgetState(g_context, w, &state) == Result::Success && state.focused) {
			g_padFocus = static_cast<int>(i);
			g_padOnCard = true;
			held = true;
			std::snprintf(g_padLast, sizeof(g_padLast), "%s", name);
		}
	}
	// edge moves can reach the native page strip above the page (#3424): keep focus on the page
	if (!held && *g_padLast && !*g_padFocusNext) {
		std::snprintf(g_padFocusNext, sizeof(g_padFocusNext), "%s", g_padLast);
		g_padFocusTries = 0;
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
	const uint64_t drawn = static_cast<uint64_t>(seq) << 32 | static_cast<uint64_t>(static_cast<uint8_t>(g_class)) << 24 |
	                       static_cast<uint64_t>(g_padFocus + 1) << 16 | static_cast<uint64_t>(snapshot.progress.footsteps) << 11 |
	                       static_cast<uint64_t>(snapshot.progress.level >= 99) << 10 |
	                       static_cast<uint64_t>(snapshot.progress.portal) << 9 |
	                       static_cast<uint64_t>(snapshot.progress.backlight) << 8 | static_cast<uint64_t>(g_padCategory);
	if (drawn != g_padDrawn) {
		g_padDrawn = drawn;
		DrawPad(panel, std::span<const Row>(rows, count), snapshot);
	}
	if (*g_padFocusNext) {
		if ((Find(panel, g_padFocusNext, w) && g_widgets->focusWidget(g_context, w) == Result::Success) || ++g_padFocusTries > 30)
			*g_padFocusNext = '\0';
	}
}

// The controller tab: registered at load, listed by the UI switcher after Inventory with the inventory beside it.
auto RegisterPadTab(const D2RL::PluginContext* context) noexcept -> const char* {
	if (context->QueryService(&g_panels) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasPanelServiceField(g_panels, D2RL::PanelServiceRegisterControllerRouteFieldEnd))
		return "controller tab off: no panel route service";
	D2RL::Panels::RegistrationHandle handle = D2RL::Panels::InvalidHandle;
	const D2RL::Panels::PanelRegistration panel {.structSize = D2RL::Panels::PanelRegistrationSize,
	                                             .flags = D2RL::Panels::PanelFlags::GameplayLeftSlot,
	                                             .localId = PadPanelId};
	if (g_panels->registerPanel(context, &panel, &handle) != D2RL::Panels::Result::Success) return "controller tab off: panel refused";
	const D2RL::Panels::ControllerRouteRegistration route {
		.structSize = D2RL::Panels::ControllerRouteRegistrationSize,
		.flags = D2RL::Panels::ControllerRouteFlags::PairWithPlayerInventory,
		.panel = handle,
		.placement = D2RL::Panels::ControllerRoutePlacement::AfterPlayerInventory,
		.reserved = 0,
		.localizedLabelKey = PadTabLabel};
	D2RL::Panels::ControllerRouteHandle routeHandle = D2RL::Panels::InvalidControllerRouteHandle;
	if (const auto r = g_panels->registerControllerRoute(context, &route, &routeHandle); r != D2RL::Panels::Result::Success) {
		static char refused[64];
		std::snprintf(refused, sizeof(refused), "controller tab off: route refused (%u)", static_cast<uint32_t>(r));
		return refused;
	}
	return "controller tab on";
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
	} else if (std::strcmp(what, "Cosmetics") == 0 || (std::strcmp(what, "Toggle") == 0 && !g_cosmetics)) {
		g_cosmetics = CosmeticCommandsAvailable();
		g_nextPoll = 0;
	} else if (std::strcmp(what, "Toggle") == 0) {
		g_cosmetics = false;
	} else if (std::strncmp(what, "Box", 3) == 0 && what[3] >= '0' && what[3] < '0' + static_cast<char>(std::size(EquipTiles))) {
		const int category = what[3] - '0';
		bool valid;
		{
			std::lock_guard lock(g_lock);
			valid = g_snapshot.valid;
		}
		// the open tile closes its picker; an unverified guest's tile only explains itself
		if (valid || g_open >= 0) g_open = g_open == category ? -1 : category;
	} else if (std::strncmp(what, "Cell", 4) == 0 && what[4] >= '0' && what[4] <= '9') {
		if (g_open >= 0) Equip(static_cast<size_t>(g_open), static_cast<size_t>(std::atoi(what + 4)));
		g_nextPoll = GetTickCount64() + 500;  // the write commits on the store thread, then RefreshCosmetics
	} else if (std::strncmp(what, "PadCat", 6) == 0 && what[6] >= '0' && what[6] < '0' + static_cast<char>(std::size(Categories))) {
		PadShow(what[6] - '0');
	} else if (std::strncmp(what, "PadCell", 7) == 0 && what[7] >= '0' && what[7] <= '9') {
		Equip(static_cast<size_t>(g_padCategory), static_cast<size_t>(std::atoi(what + 7)));
		g_nextPoll = GetTickCount64() + 500;
	}
	g_frames = WatchFrames - 1;  // show the change on the next frame
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

// The launcher's account appearance handoff (docs/features/cosmetic-rewards.md), read once per process. The legacy
// PD2R_GENESIS_FOOTSTEPS=1 flag counts only without PD2R_ACCOUNT_APPEARANCE. No grant leaves every choice stored.
auto LoadAppearance() noexcept -> const char* {
	static char body[32768];
	static appearance::Account account;
	SetLastError(ERROR_SUCCESS);
	const DWORD n = GetEnvironmentVariableA("PD2R_ACCOUNT_APPEARANCE", body, sizeof(body));
	const bool absent = n == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND;
	const std::string_view text = n < sizeof(body) ? std::string_view(body, n) : std::string_view();  // too long: none
	wchar_t grant[2] {};
	const bool legacy = GetEnvironmentVariableW(L"PD2R_GENESIS_FOOTSTEPS", grant, 2) == 1 && grant[0] == L'1';
	account = appearance::Load(absent ? nullptr : &text, legacy);
	appearance::Current = &account;
	if (account.legacy) return "account looks: legacy Genesis";
	if (account.valid == 0) return "account looks: none";
	return account.Current(std::time(nullptr)) ? "account looks: current" : "account looks: stale";
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const char* looks = LoadAppearance();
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
	const char* pad = g_art ? RegisterPadTab(context) : "controller tab off: no art";
	std::snprintf(report, size, "ok (%s; %s; %s; %s)",
	              CosmeticCommandsAvailable() ? "saving on" : "saving OFF, tab hidden", chronicle, pad, looks);
}

parts::PartReg g_part(165, "cosmetictab", Install);  // after "chat": it runs /portal and /aura

}  // namespace

void RefreshGrants() noexcept {
	const auto track = persistence::ReadConfirmedTrack();
	if (!track) {
		// off Alpha nothing is granted; a track that cannot be read now keeps the last grants
		if (!persistence::ChallengeFactsOn()) persistence::ChallengeGrants = 0;
		return;
	}
	try {
		const auto unlocked = alpha::UnlockedMilestones(*track);
		std::lock_guard lock(g_lock);
		persistence::ChallengeGrants = Grants(std::span<const Row>(g_rows, g_rowCount.load()), unlocked);
	} catch (...) {
	}
}

void PollTab() noexcept {
	if (!g_want.exchange(false)) return;
	RefreshGrants();
	Snapshot next;
	const auto identity = playtime::CosmeticIdentity();
	if (identity.key[0]) {
		const auto aura = persistence::ReadAura(identity.View());
		const auto portal = persistence::ReadPortal(identity.View());
		const auto footsteps = persistence::ReadFootsteps(identity.View());
		const auto back = persistence::ReadBack(identity.View());
		if (aura && portal && footsteps && back) next = {true, *aura, *portal, *footsteps, *back};
	} else if (playtime::IsReplicaSession() && g_context) {
		// a TCP/IP guest knows its character only once the host binds it: ask, as the cosmetic chat commands do
		playtime::RequestReplicaBinding(g_context);
	}
	next.alpha = persistence::ChallengeFactsOn();
	std::lock_guard lock(g_lock);
	g_snapshot = next;
	++g_seq;
}

}  // namespace pd2::cosmetics
