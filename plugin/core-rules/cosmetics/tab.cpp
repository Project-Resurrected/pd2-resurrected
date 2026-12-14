// Inventory | Cosmetics header tabs in the mouse HD inventory panel (prototype). The Cosmetics view covers the backpack
// grid with one icon box per category, Town Portal and Backlight (the cosmetic aura), each showing the equipped option.
// A box opens a picker row of icon cells, paged when a category outgrows it. An unlocked cell equips; a locked one is
// dimmed under a padlock, ignores clicks, and names its unlock rule in its tooltip. Names show only on hover. The grid is
// hidden while the view shows, so no click reaches an item under it. Every view opens on Inventory, picker closed.
//
// No new state: a click runs the /portal or /aura command path (chat_commands.cpp), so the account unlock check, the
// per-character row, guest routing and the chat confirmations are the existing ones. The clock thread reads the stored
// choices for the view while it is open (PollTab), never the UI thread.
//
// Layout: playerinventoryoriginallayouthd.json, with each widget listed by name in the expansion layout (a basedOn
// layout drops base children it does not list). Every widget starts hidden, so without this part the panel is stock.
// The tab stays off where InventoryLockOnArt marks a controller layout, and in the legacy view, which has no widgets.
// shortcut: no controller navigation or legacy view; add them after the mouse design is approved.
#include "tab.h"
#include "tab_view.h"

#include "../character_time.h"
#include "../chat_commands.h"
#include "part_registry.h"
#include "../player_persistence.h"

#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/widgets.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <windows.h>

namespace pd2::cosmetics {

namespace {

using D2RL::Widgets::Result;
using D2RL::Widgets::WidgetHandle;

constexpr char Prefix[] = "core-rules/Cosmetics/";
constexpr const char* Panels[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
struct BoxNames { const char *box, *icon, *open; };
constexpr BoxNames Boxes[] = {{"CosmeticsPortalBox", "CosmeticsPortalIcon", "CosmeticsPortalOpen"},
                              {"CosmeticsBacklightBox", "CosmeticsBacklightIcon", "CosmeticsBacklightOpen"}};
static_assert(std::size(Boxes) == std::size(Categories));
constexpr int IconInset = 8;  // layout units between a slot's edge and its icon
constexpr uint32_t WatchFrames = 10;
constexpr ULONGLONG PollMs = 1000;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;

// The clock thread writes, the UI thread reads.
std::mutex g_lock;
Snapshot g_snapshot;
uint32_t g_seq = 0;
std::atomic<bool> g_want {false};

// UI thread only. g_open: the category whose picker shows, or -1.
bool g_cosmetics = false, g_touched = false;
int g_open = -1;
size_t g_page = 0;
uint32_t g_frames = 0;
uint64_t g_drawn = ~0ull;
ULONGLONG g_nextPoll = 0;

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

void Tooltip(WidgetHandle panel, const char* name, const char* text) noexcept {
	WidgetHandle w {};
	if (Find(panel, name, w)) g_widgets->setTooltipText(g_context, w, text);
}

// The icon fills its slot, inset; an empty icon clears it.
void Icon(WidgetHandle panel, const char* slot, const char* image, const char* icon) noexcept {
	WidgetHandle s {}, i {};
	D2RL::Widgets::Rect r {};
	if (!Find(panel, slot, s) || !Find(panel, image, i) || g_widgets->getWidgetRect(g_context, s, &r) != Result::Success)
		return;
	const D2RL::Widgets::Rect box {r.x + IconInset, r.y + IconInset, r.width - 2 * IconInset, r.height - 2 * IconInset};
	g_widgets->setImageSprite(g_context, i, icon, &box);
	g_widgets->setWidgetVisible(g_context, i, *icon != '\0');
}

void CellName(char* out, size_t size, const char* part, size_t slot) noexcept {
	std::snprintf(out, size, "CosmeticsCell%s%zu", part, slot);
}

// Draw everything that depends on the snapshot, the open picker and its page.
void Draw(WidgetHandle panel, const Snapshot& s) noexcept {
	const bool on = g_cosmetics;
	for (size_t c = 0; c < std::size(Boxes); ++c) {
		const auto box = Box(s, c);
		Show(panel, Boxes[c].box, on, s.valid);
		Tooltip(panel, Boxes[c].box, box.tooltip);
		if (on) Icon(panel, Boxes[c].box, Boxes[c].icon, box.icon);
		else Show(panel, Boxes[c].icon, false);
		Show(panel, Boxes[c].open, on && g_open == static_cast<int>(c));
	}
	char name[40];
	for (size_t slot = 0; slot < PageSize; ++slot) {
		const auto cell = on && g_open >= 0 ? Cell(s, static_cast<size_t>(g_open), g_page, slot) : CellView {};
		CellName(name, sizeof(name), "", slot);
		Show(panel, name, cell.shown, 1);  // a disabled button shows no tooltip in game: Equip refuses locked cells
		if (cell.shown) Tooltip(panel, name, cell.tooltip);
		char icon[40];
		CellName(icon, sizeof(icon), "Icon", slot);
		if (cell.shown) Icon(panel, name, icon, cell.icon);
		else Show(panel, icon, false);
		CellName(name, sizeof(name), "Dim", slot);
		Show(panel, name, cell.shown && !cell.unlocked);
		CellName(name, sizeof(name), "Lock", slot);
		Show(panel, name, cell.shown && !cell.unlocked);
		CellName(name, sizeof(name), "On", slot);
		Show(panel, name, cell.equipped);
	}
	const size_t pages = on && g_open >= 0 ? Pages(static_cast<size_t>(g_open)) : 0;
	Show(panel, "CosmeticsPagePrev", pages > 1, g_page > 0);
	Show(panel, "CosmeticsPageNext", pages > 1, g_page + 1 < pages);
}

void Sync(WidgetHandle panel) noexcept {
	WidgetHandle probe {};
	const bool supported = CosmeticCommandsAvailable() && Find(panel, "CosmeticsBackdrop", probe) &&
	                       !Find(panel, "InventoryLockOnArt", probe);
	if (!supported) g_cosmetics = false;
	if (!supported && !g_touched) return;
	g_touched = supported;
	const bool on = g_cosmetics;
	if (!on) g_open = -1;
	Show(panel, "title", !supported);
	Show(panel, "CosmeticsTabInventory", supported && on, 1);
	Show(panel, "CosmeticsTabInventoryOn", supported && !on, 1);
	Show(panel, "CosmeticsTabCosmetics", supported && !on, 1);
	Show(panel, "CosmeticsTabCosmeticsOn", supported && on, 1);
	Show(panel, "grid", !on);
	Show(panel, "CosmeticsBackdrop", on);
	const ULONGLONG now = GetTickCount64();
	if (on && now >= g_nextPoll) {
		g_want.store(true);
		g_nextPoll = now + PollMs;
	}
	Snapshot snapshot;
	uint32_t seq;
	{
		std::lock_guard lock(g_lock);
		snapshot = g_snapshot;
		seq = g_seq;
	}
	// Redraw only on a change: icons and tooltips are not set every frame.
	const uint64_t drawn = static_cast<uint64_t>(seq) << 32 | static_cast<uint64_t>(g_page) << 8 |
	                       static_cast<uint64_t>(g_open + 1) << 1 | static_cast<uint64_t>(on);
	if (drawn == g_drawn) return;
	g_drawn = drawn;
	Draw(panel, snapshot);
}

void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	if (++g_frames % WatchFrames != 0) return;
	WidgetHandle found[std::size(Panels)] {};
	bool open = false;
	for (size_t i = 0; i < std::size(Panels); ++i) {
		if (g_widgets->findPanel(g_context, Panels[i], &found[i]) != Result::Success) continue;
		D2RL::Widgets::State state {};
		open |= g_widgets->getWidgetState(g_context, found[i], &state) != Result::Success || state.visible;
	}
	if (!open) g_cosmetics = false;  // a closed panel reopens on Inventory, with the grid shown
	for (const WidgetHandle panel : found)
		if (panel != D2RL::Widgets::InvalidHandle) Sync(panel);
}

// A cell click equips an unlocked option through the chat command path, which checks the unlock again. A locked cell
// stays clickable only for its tooltip, so its click does nothing.
void Equip(size_t slot) noexcept {
	if (g_open < 0 || slot >= PageSize) return;
	const auto category = static_cast<size_t>(g_open);
	const auto& c = Categories[category];
	const size_t index = g_page * PageSize + slot;
	if (index >= c.count) return;
	Snapshot snapshot;
	{
		std::lock_guard lock(g_lock);
		snapshot = g_snapshot;
	}
	if (Allows(snapshot, category, c.options[index].choice))
		SelectCosmetic(g_context, c.options[index].verb, c.options[index].arg);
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
	} else if (std::strcmp(what, "Cosmetics") == 0) {
		g_cosmetics = CosmeticCommandsAvailable();
		g_nextPoll = 0;
	} else if (std::strncmp(what, "Box", 3) == 0 && what[3] >= '0' && what[3] < '0' + static_cast<char>(std::size(Boxes))) {
		const int category = what[3] - '0';
		g_open = g_open == category ? -1 : category;  // the open box closes its picker
		g_page = 0;
	} else if (std::strncmp(what, "Cell", 4) == 0 && what[4] >= '0' && what[4] < '0' + static_cast<char>(PageSize)) {
		Equip(static_cast<size_t>(what[4] - '0'));
		g_nextPoll = GetTickCount64() + 500;  // the write commits on the store thread, then RefreshCosmetics
	} else if (std::strcmp(what, "PagePrev") == 0) {
		if (g_page) --g_page;
	} else if (std::strcmp(what, "PageNext") == 0) {
		if (g_open >= 0 && g_page + 1 < Pages(static_cast<size_t>(g_open))) ++g_page;
	}
	g_frames = WatchFrames - 1;  // show the change on the next frame
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::SharedEventService* events = nullptr;
	const D2RL::OverlayService* overlay = nullptr;
	const bool widgets = context->QueryService(&g_widgets) == D2RL::ServiceQueryResult::Success &&
	                     D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd);
	const bool shared = context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize);
	const bool frames = context->QueryService(&overlay) == D2RL::ServiceQueryResult::Success &&
	                    D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceRequiredSize);
	if (!(widgets && shared && frames)) {
		std::snprintf(report, size, "FAILED (service missing: widget %d, event %d, overlay %d)", widgets, shared, frames);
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
	std::snprintf(report, size, "ok (%s)", CosmeticCommandsAvailable() ? "commands on" : "commands OFF, tab hidden");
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
		if (aura && portal) next = {true, *aura, *portal};
	}
	std::lock_guard lock(g_lock);
	g_snapshot = next;
	++g_seq;
}

}  // namespace pd2::cosmetics
