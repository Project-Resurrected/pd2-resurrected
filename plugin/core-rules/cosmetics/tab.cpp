// Inventory | Cosmetics header tabs in the mouse HD inventory panel (prototype). The Cosmetics view covers the backpack
// grid with two rows, Town Portal and Backlight (the cosmetic aura), and hides the grid while it shows, so no click
// reaches an item under it. Equipment slots, gold and the padlock stay live. Every view opens on Inventory.
//
// No new state: a click runs the /portal or /aura command path (chat_commands.cpp), so the account unlock check, the
// per-character row, guest routing and the chat confirmations are the existing ones. The clock thread reads the stored
// choices for the view while it is open (PollTab), never the UI thread.
//
// Layout: playerinventoryoriginallayouthd.json (the expansion layout inherits it). Every widget starts hidden, so
// without this part the panel is stock. The controller layouts inherit them hidden too; InventoryLockOnArt marks those
// and the tab stays off there, as in the legacy view, which has no widgets.
// shortcut: no controller navigation or legacy view; add them after the mouse design is approved.
#include "tab.h"
#include "tab_view.h"

#include "../character_time.h"
#include "../chat_commands.h"
#include "part_registry.h"
#include "log.h"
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
constexpr const char* Content[] = {"CosmeticsBackdrop",       "CosmeticsPortalLabel",    "CosmeticsPortalCurrent",
                                   "CosmeticsPortalNote",     "CosmeticsBacklightLabel", "CosmeticsBacklightCurrent",
                                   "CosmeticsBacklightNote",  "CosmeticsFooter"};
constexpr uint32_t WatchFrames = 10;
constexpr ULONGLONG PollMs = 1000;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;

// The clock thread writes, the UI thread reads.
std::mutex g_lock;
Snapshot g_snapshot;
uint32_t g_seq = 0;
std::atomic<bool> g_want {false};

// UI thread only.
bool g_cosmetics = false, g_touched = false;
uint32_t g_frames = 0, g_applied = ~0u;
ULONGLONG g_nextPoll = 0;

auto Find(WidgetHandle panel, const char* name, WidgetHandle& out) noexcept -> bool {
	return g_widgets->findWidget(g_context, panel, name, &out) == Result::Success;
}

// A hidden button still takes the hover (inventory_lock.cpp): disable it with its visibility.
void Show(WidgetHandle panel, const char* name, bool on, bool button = false) noexcept {
	WidgetHandle w {};
	if (!Find(panel, name, w)) return;
	g_widgets->setWidgetVisible(g_context, w, on);
	if (button && !on) g_widgets->setWidgetEnabled(g_context, w, false);
	if (button && on && std::strncmp(name, "CosmeticsTab", 12) == 0) g_widgets->setWidgetEnabled(g_context, w, true);
}

template <size_t N>
void ShowOptions(WidgetHandle panel, const Option (&options)[N], bool on) noexcept {
	for (const auto& option : options) Show(panel, option.widget, on, true);
}

template <size_t N>
void Apply(WidgetHandle panel, const Option (&options)[N], const RowView& view, const char* current, const char* note,
           const char* frame) noexcept {
	WidgetHandle w {}, f {};
	if (Find(panel, current, w)) g_widgets->setText(g_context, w, view.current);
	if (Find(panel, note, w)) g_widgets->setText(g_context, w, view.note);
	for (size_t i = 0; i < N; ++i)
		if (Find(panel, options[i].widget, w)) g_widgets->setWidgetEnabled(g_context, w, view.enabled[i]);
	if (!Find(panel, frame, f)) return;
	D2RL::Widgets::Rect rect {};
	const bool on = view.selected >= 0 && Find(panel, options[view.selected].widget, w) &&
	                g_widgets->getWidgetRect(g_context, w, &rect) == Result::Success &&
	                g_widgets->setWidgetRect(g_context, f, &rect) == Result::Success;
	g_widgets->setWidgetVisible(g_context, f, on);
}

void Sync(WidgetHandle panel) noexcept {
	WidgetHandle probe {};
	const bool supported = CosmeticCommandsAvailable() && Find(panel, "CosmeticsBackdrop", probe) &&
	                       !Find(panel, "InventoryLockOnArt", probe);
	static int s_debug = -1;  // DEBUG(prototype): remove before review
	if (s_debug != supported) {
		s_debug = supported;
		WidgetHandle a {}, b {};
		plog::Info("cosmetictab: panel %llx supported %d commands %d backdrop %d lockart %d", panel, supported,
		           CosmeticCommandsAvailable(), Find(panel, "CosmeticsBackdrop", a), Find(panel, "InventoryLockOnArt", b));
	}
	if (!supported) g_cosmetics = false;
	if (!supported && !g_touched) return;
	g_touched = supported;
	const bool on = g_cosmetics;
	Show(panel, "title", !supported);
	Show(panel, "CosmeticsTabInventory", supported && on, true);
	Show(panel, "CosmeticsTabInventoryOn", supported && !on, true);
	Show(panel, "CosmeticsTabCosmetics", supported && !on, true);
	Show(panel, "CosmeticsTabCosmeticsOn", supported && on, true);
	Show(panel, "grid", !on);
	for (const char* name : Content) Show(panel, name, on);
	ShowOptions(panel, PortalOptions, on);
	ShowOptions(panel, BacklightOptions, on);
	if (!on) {
		Show(panel, "CosmeticsPortalSelected", false);
		Show(panel, "CosmeticsBacklightSelected", false);
		g_applied = ~0u;
		return;
	}
	const ULONGLONG now = GetTickCount64();
	if (now >= g_nextPoll) {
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
	if (seq == g_applied) return;
	g_applied = seq;
	Apply(panel, PortalOptions, PortalView(snapshot), "CosmeticsPortalCurrent", "CosmeticsPortalNote",
	      "CosmeticsPortalSelected");
	Apply(panel, BacklightOptions, BacklightView(snapshot), "CosmeticsBacklightCurrent", "CosmeticsBacklightNote",
	      "CosmeticsBacklightSelected");
}

void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	if (++g_frames % WatchFrames != 0) return;
	WidgetHandle found[std::size(Panels)] {};
	bool open = false;
	for (size_t i = 0; i < std::size(Panels); ++i) {
		if (g_widgets->findPanel(g_context, Panels[i], &found[i]) != Result::Success) continue;
		D2RL::Widgets::State state {};
		const auto r = g_widgets->getWidgetState(g_context, found[i], &state);
		open |= r != Result::Success || state.visible;
		static uint32_t s_last[2] = {99, 99};  // DEBUG(prototype): remove before review
		if (s_last[i] != (static_cast<uint32_t>(r) << 1 | state.visible)) {
			s_last[i] = static_cast<uint32_t>(r) << 1 | state.visible;
			plog::Info("cosmetictab: %s state %u visible %d", Panels[i], static_cast<unsigned>(r), state.visible);
		}
	}
	if (!open) g_cosmetics = false;  // a closed panel reopens on Inventory, with the grid shown
	for (const WidgetHandle panel : found)
		if (panel != D2RL::Widgets::InvalidHandle) Sync(panel);
}

template <size_t N>
auto Select(const char* what, const Option (&options)[N]) noexcept -> bool {
	for (const auto& option : options) {
		const size_t verb = std::strlen(option.verb);
		if (std::strncmp(what, option.verb, verb) != 0 || what[verb] != '/' || std::strcmp(what + verb + 1, option.arg) != 0)
			continue;
		SelectCosmetic(g_context, option.verb, option.arg);
		return true;
	}
	return false;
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
	} else if (Select(what, PortalOptions) || Select(what, BacklightOptions)) {
		g_nextPoll = GetTickCount64() + 500;  // the write commits on the store thread, then RefreshCosmetics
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
