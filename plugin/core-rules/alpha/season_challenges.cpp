// Esc > Challenges (#3495): the Alpha League's challenge track in game. Pure logic in alpha/challenge_panel.h.
//
// The pause menu row (pauselayoutgardenhd.json beside Chronicle, pauselayouthd.json below Loot Filter, both controller
// copies) ships hidden and is shown only while the Alpha opt-in is on (persistence::ChallengeFactsOn), so Standard keeps
// a stock menu even without this part. Its click opens a plugin panel (layouts/core-rules/SeasonChallengeshd.json):
// Chronicle's completion bar with confirmed / total, a status line only for a warning or read-only state, then one
// native scroll view with a dark card per objective (left chevron, label, X / Y, and a check, Pending or X) whose
// chevron opens its plain-language how-to and, for a grouped objective, each target. Labels, counts and targets come
// from the pinned catalog the launcher installs beside the track; confirmed
// values from pd2r-challenges-track.txt; pending values from this process's facts (ChallengeTotals).
//
// UI thread only. Files are read on a character's join and on each open, never per frame. A whole challenge completing
// shows one small overlay notice; a kill or a step inside a challenge shows nothing.
#include "challenge_panel.h"

#include "../character_time.h"
#include "log.h"
#include "part_registry.h"
#include "../player_persistence.h"

#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/widgets.h>

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <optional>

namespace pd2::challenges {

namespace {

using D2RL::Widgets::Result;
using D2RL::Widgets::WidgetHandle;

constexpr char PanelId[] = "SeasonChallenges";
constexpr char Panel[] = "core-rules/SeasonChallenges";
constexpr char Prefix[] = "core-rules/SeasonChallenges/";
constexpr const char* PauseLayouts[] = {"PauseLayoutGarden", "PauseLayout"};
constexpr char PauseButton[] = "SeasonChallenges";
// The layout's Challenge0..63 rows. shortcut: a catalog past 64 objectives shows its first 64 and logs it; raise the
// pool (layout and this) if a season ever needs more.
constexpr size_t Pool = 64;
// ROW_H, CARD_GAP, LINE_H, DETAIL_TOP, LIST_H and FILL_W of tools/season_challenges_layout.py (test_season_challenges_panel.py
// checks)
constexpr int32_t RowHeight = 110, CardGap = 10, LineHeight = 40, DetailTop = 92, ListHeight = 1348, FillWidth = 800;
// Detail characters a line holds before it wraps: DETAIL_W (1056 units, 528 px at 1080p) at about 9.4 px a character
constexpr size_t DetailChars = 56;
constexpr float NoticeSeconds = 6.0f;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::PanelService* g_panels = nullptr;
const D2RL::OverlayService* g_overlay = nullptr;
const D2RL::LocalizationService* g_strings = nullptr;  // optional: without it the how-to shows the string keys
D2RL::Panels::RegistrationHandle g_handle = D2RL::Panels::InvalidHandle;

std::optional<alpha::Catalog> g_catalog;
std::optional<alpha::Track> g_track;
std::set<std::string, std::less<>> g_seen;  // whole challenges already done (no notice for them)
bool g_seeded = false;
uint64_t g_version = 0;
alpha::Facts g_merged;
std::set<size_t> g_expanded;
bool g_dirty = true;
bool g_overflowLogged = false;
int g_focusTries = -1;  // frames left to move focus onto the first chevron after a (re)build; -1: done
bool g_bound = false;
uint64_t g_frames = 0;
std::string g_notice;
float g_noticeLeft = 0.0f;

auto ReadFile(const std::filesystem::path& path, size_t cap) -> std::optional<std::string> {
	std::ifstream file(path, std::ios::binary);
	if (!file) return std::nullopt;
	std::string text;
	text.resize(cap + 1);
	file.read(text.data(), static_cast<std::streamsize>(text.size()));
	text.resize(static_cast<size_t>(file.gcount()));
	return text;
}

auto Now() noexcept -> int64_t { return static_cast<int64_t>(std::time(nullptr)); }

void Notice(std::string text) {
	g_notice = std::move(text);
	g_noticeLeft = NoticeSeconds;
}

// The catalog and the track, again: on a join and on each open. A new catalog revision starts a new completion baseline.
void Load() noexcept {
	try {
		const auto folder = persistence::ChallengeFolder();
		if (folder.empty()) return;
		alpha::Catalog catalog;
		const auto text = ReadFile(folder / alpha::CatalogFile, alpha::CatalogCap);
		const bool haveCatalog = text && alpha::ReadCatalog(*text, catalog);
		if (text && !haveCatalog) plog::Warn("Season Challenges: %s is unreadable; the panel shows no objectives", alpha::CatalogFile);
		if (!haveCatalog || !g_catalog || g_catalog->season != catalog.season || g_catalog->revision != catalog.revision) {
			g_seen.clear();
			g_seeded = false;
			g_expanded.clear();
		}
		g_catalog = haveCatalog ? std::optional(std::move(catalog)) : std::nullopt;
		alpha::Track track;
		const auto trackText = ReadFile(folder / alpha::TrackFile, alpha::FactsCap);
		g_track = trackText && alpha::ReadTrack(*trackText, track) ? std::optional(std::move(track)) : std::nullopt;
		g_version = 0;  // evaluate again
		g_dirty = true;
	} catch (...) {
		g_catalog.reset();
		g_track.reset();
	}
}

// New facts: evaluate the track and show one notice per whole challenge that this completes.
void Poll() noexcept {
	if (!g_catalog) return;
	try {
		alpha::Facts merged;
		const uint64_t version = persistence::ChallengeTotals(g_catalog->season, merged, g_version);
		if (version == 0 || version == g_version) return;
		g_version = version;
		g_merged = std::move(merged);
		const auto view = alpha::Evaluate(*g_catalog, g_track ? &*g_track : nullptr, g_merged, Now());
		const auto done = alpha::NewlyDone(*g_catalog, view, g_seen);
		if (std::exchange(g_seeded, true) && !done.empty()) {
			Notice(done.size() == 1 ? "Season challenge complete: " + g_catalog->objectives[done[0]].label
			                        : std::to_string(done.size()) + " season challenges complete");
		}
		g_dirty = true;
	} catch (...) {
	}
}

// Once per join, close to the cutoff.
void Remind() noexcept {
	if (!g_catalog || !g_track) return;
	const auto view = alpha::Evaluate(*g_catalog, &*g_track, {}, Now());
	if (view.state == alpha::View::State::Reminder) Notice(alpha::StatusText(view));
}

auto Find(WidgetHandle panel, const std::string& name, WidgetHandle& out) noexcept -> bool {
	return g_widgets->findWidget(g_context, panel, name.c_str(), &out) == Result::Success;
}

void Show(WidgetHandle panel, const std::string& name, bool on, bool enabled = false) noexcept {
	WidgetHandle w {};
	if (!Find(panel, name, w)) return;
	g_widgets->setWidgetVisible(g_context, w, on);
	g_widgets->setWidgetEnabled(g_context, w, on && enabled);
}

void Text(WidgetHandle panel, const std::string& name, const std::string& text) noexcept {
	if (WidgetHandle w {}; Find(panel, name, w)) g_widgets->setText(g_context, w, text.c_str());
}

// A game string by its key, as plain text (PlainText): monster and level names.
auto Localize(std::string_view key) -> std::string {
	char text[256] {};
	uint32_t required = 0;
	if (!g_strings || g_strings->getStringByKey(g_context, ("d2r:" + std::string(key)).c_str(), text, sizeof text, &required) !=
	                      D2RL::Localization::Result::Success)
		return std::string(key);
	return alpha::PlainText(text);
}

void Place(WidgetHandle panel, const std::string& name, int32_t y, int32_t height) noexcept {
	WidgetHandle w {};
	D2RL::Widgets::Rect r {};
	if (!Find(panel, name, w) || g_widgets->getWidgetRect(g_context, w, &r) != Result::Success) return;
	r.y = y;
	r.height = height;
	g_widgets->setWidgetRect(g_context, w, &r);
}

void Draw(WidgetHandle panel) noexcept {
	try {
		std::vector<alpha::Row> rows;
		size_t confirmed = 0, total = 0;
		std::string status = "No season catalog on this PC yet. Start the game from the launcher while online.";
		if (g_catalog) {
			const auto view = alpha::Evaluate(*g_catalog, g_track ? &*g_track : nullptr, g_merged, Now());
			rows = alpha::Rows(*g_catalog, view, g_merged, Localize);
			confirmed = view.confirmedDone;  // the bar and X / Y: confirmed only, pending shows on its rows
			total = g_catalog->objectives.size();
			status = alpha::StatusText(view);
		}
		Text(panel, "TotalText", total ? std::to_string(confirmed) + " / " + std::to_string(total) : "");
		Text(panel, "StatusText", status);
		if (WidgetHandle fill {}; Find(panel, "ProgressFill", fill)) {
			D2RL::Widgets::Rect r {};
			if (g_widgets->getWidgetRect(g_context, fill, &r) == Result::Success) {
				r.width = total ? static_cast<int32_t>(FillWidth * std::min(confirmed, total) / total) : 0;
				g_widgets->setWidgetRect(g_context, fill, &r);
			}
		}
		if (rows.size() > Pool && !std::exchange(g_overflowLogged, true))
			plog::Warn("Season Challenges: %zu objectives, the panel shows the first %zu", rows.size(), Pool);
		int32_t y = 0;
		for (size_t i = 0; i < Pool; ++i) {
			const auto n = std::to_string(i);
			const auto* row = i < rows.size() ? &rows[i] : nullptr;
			Show(panel, "Challenge" + n, row != nullptr, true);  // a disabled row would take its chevron's clicks and focus
			Show(panel, "Expand" + n, row != nullptr, true);
			if (!row) continue;
			const bool open = g_expanded.contains(i);
			const auto details = alpha::Wrap(row->details, DetailChars);
			std::string detail;
			for (const auto& line : details) detail += (detail.empty() ? "" : "\n") + line;
			const auto lines = open ? static_cast<int32_t>(details.size()) : 0;
			const int32_t height = RowHeight + (open ? lines * LineHeight + 16 : 0);
			Place(panel, "Challenge" + n, y, height);
			Place(panel, "Card" + n, 0, height - CardGap);  // the card grows over the open how-to, a gap to the next
			Place(panel, "Detail" + n, DetailTop, open ? lines * LineHeight : 1);
			y += height;
			using Mark = alpha::Row::Mark;
			Text(panel, "Name" + n, row->label);
			Text(panel, "Count" + n, row->pendingCount ? "" : row->count);
			Text(panel, "CountPending" + n, row->pendingCount ? row->count : "");
			Show(panel, "Check" + n, row->mark == Mark::Confirmed);
			Show(panel, "Pending" + n, row->mark == Mark::Pending);
			Show(panel, "Cross" + n, row->mark == Mark::Open);
			Show(panel, "Expanded" + n, open);
			Text(panel, "Detail" + n, open ? detail : "");
			Show(panel, "Detail" + n, open);
		}
		WidgetHandle content {};
		D2RL::Widgets::Rect r {};
		if (Find(panel, "ChallengeContent", content) && g_widgets->getWidgetRect(g_context, content, &r) == Result::Success) {
			r.height = y + 20;
			g_widgets->setWidgetRect(g_context, content, &r);
		}
		Show(panel, "ChallengeScroll", y + 20 > ListHeight, true);  // as stock lists: the bar only when the rows overflow
		Show(panel, "Undrawn", false);
	} catch (...) {
	}
}

// D2R builds the panel's widgets again from the layout on a switch between mouse and controller, and shows them all
// again on each open: Undrawn is visible in the layout and hidden by Draw, so seeing it means draw everything again.
auto Rebuilt(WidgetHandle panel) noexcept -> bool {
	WidgetHandle w {};
	D2RL::Widgets::State state {};
	return Find(panel, "Undrawn", w) && g_widgets->getWidgetState(g_context, w, &state) == Result::Success && state.visible;
}

// After a (re)build, as the Cosmetics page: put focus on the first chevron, so the D-pad and A work in the panel and
// never reach the game behind it. It can take a few frames before the shown chevron takes focus.
void FocusFirst(WidgetHandle panel) noexcept {
	WidgetHandle w {};
	D2RL::Widgets::State state {};
	if (!Find(panel, "Expand0", w) || g_focusTries < 0) return;
	if (g_widgets->getWidgetState(g_context, w, &state) == Result::Success && state.focused) {
		g_focusTries = -1;
		return;
	}
	const auto r = g_widgets->focusWidget(g_context, w);
	// once per open or rebuild: whether the controller can reach the panel at all (#3520 qa: A fell through to the game)
	if (--g_focusTries < 0)
		plog::Warn("Season Challenges: the first chevron did not take focus (focusWidget %u, visible %d, enabled %d)",
		           static_cast<uint32_t>(r), state.visible, state.enabled);
}

auto PanelOpen(WidgetHandle& panel) noexcept -> bool {
	D2RL::Widgets::State state {};
	return g_widgets->findPanel(g_context, Panel, &panel) == Result::Success &&
	       g_widgets->getWidgetState(g_context, panel, &state) == Result::Success && state.visible;
}

void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame* frame, void*) noexcept {
	const bool on = persistence::ChallengeFactsOn();
	// Every frame, as settings-host does for Loot Filter: D2R shows a panel's widgets again on each open.
	for (const char* layout : PauseLayouts) {
		if (WidgetHandle pause {}; g_widgets->findPanel(g_context, layout, &pause) == Result::Success)
			Show(pause, PauseButton, on, true);
	}
	if (!on) return;
	const bool bound = playtime::LocalMode(nullptr, nullptr) != persistence::ProgressMode::Unknown;
	if (bound && !g_bound) {
		Load();
		Poll();
		Remind();
	}
	g_bound = bound;
	if (++g_frames % 30 == 0) Poll();
	if (WidgetHandle panel {}; PanelOpen(panel)) {
		if (Rebuilt(panel)) {
			g_dirty = true;
			g_focusTries = 30;
		}
		if (g_dirty) {
			g_dirty = false;
			Draw(panel);
		}
		if (g_focusTries >= 0) FocusFirst(panel);
	}
	if (g_noticeLeft > 0.0f && bound) {
		g_noticeLeft -= frame->deltaTimeSeconds;
		const D2RL::Overlay::TextRequest text {.structSize = D2RL::Overlay::TextRequestSize,
		                                       .canvas = frame->canvas,
		                                       .position = {frame->screenWidth * 0.02f, frame->screenHeight * 0.09f},
		                                       .color = {0.85f, 0.75f, 0.45f, 1.0f},
		                                       .text = g_notice.c_str(),
		                                       .textLength = static_cast<uint32_t>(g_notice.size())};
		g_overlay->drawText(g_context, &text);
	}
}

auto OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
    -> D2RL::SharedEvents::UiMessageAction {
	using D2RL::SharedEvents::UiMessageAction;
	if (event == nullptr || event->target == nullptr || event->command == nullptr || event->text == nullptr ||
	    std::strcmp(event->target, "PanelManager") != 0 || std::strcmp(event->command, "OpenPanel") != 0 ||
	    std::strncmp(event->text, Panel, sizeof(Panel) - 1) != 0)
		return UiMessageAction::Continue;
	const char* what = event->text + sizeof(Panel) - 1;
	if (!persistence::ChallengeFactsOn()) return UiMessageAction::Consume;  // Standard: the row is hidden anyway
	if (*what == '\0') {  // the pause menu row, or openPanel's own message (OpenOnce: false, D2R opens the layout)
		static bool opening = false;
		return alpha::OpenOnce(opening, [] {
			Load();
			Poll();
			g_expanded.clear();
			if (const auto r = g_panels->openPanel(g_context, g_handle); r != D2RL::Panels::Result::Success)
				plog::Warn("Season Challenges: the panel did not open (%u)", static_cast<uint32_t>(r));
			g_dirty = true;
		}) ? UiMessageAction::Consume : UiMessageAction::Continue;
	}
	if (*what++ != '/') return UiMessageAction::Continue;
	if (std::strncmp(what, "Expand", 6) == 0 && what[6] >= '0' && what[6] <= '9' && g_catalog) {
		// the chevron of objective n (rows are objectives, in catalog order)
		const auto i = static_cast<size_t>(std::atoi(what + 6));
		if (i < Pool && i < g_catalog->objectives.size() && !g_expanded.erase(i)) g_expanded.insert(i);
	}
	g_dirty = true;
	return UiMessageAction::Consume;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::SharedEventService* events = nullptr;
	const bool ok = context->QueryService(&g_widgets) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd) &&  // focusWidget is before it
	                context->QueryService(&g_panels) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasPanelServiceField(g_panels, D2RL::PanelServiceOpenPanelFieldEnd) &&
	                context->QueryService(&g_overlay) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasOverlayServiceField(g_overlay, D2RL::OverlayServiceRequiredSize) &&
	                context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize);
	if (!ok) {
		std::snprintf(report, size, "FAILED (a widget, panel, overlay or event service is missing)");
		return;
	}
	if (context->QueryService(&g_strings) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLocalizationServiceField(g_strings, D2RL::LocalizationServiceRequiredSize))
		g_strings = nullptr;
	const D2RL::Panels::PanelRegistration panel {.structSize = D2RL::Panels::PanelRegistrationSize,
	                                             .flags = D2RL::Panels::PanelFlags::CloseOnEscape,
	                                             .localId = PanelId};
	const D2RL::SharedEvents::UiMessageListener listener {.structSize = D2RL::SharedEvents::UiMessageListenerSize,
	                                                      .callback = OnUiMessage};
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = OnFrame};
	D2RL::SharedEvents::ListenerHandle listenerHandle = D2RL::SharedEvents::InvalidHandle;
	D2RL::Overlay::CallbackHandle frameHandle = D2RL::Overlay::InvalidCallbackHandle;
	if (g_panels->registerPanel(context, &panel, &g_handle) != D2RL::Panels::Result::Success ||
	    events->registerUiMessageListener(context, &listener, &listenerHandle) != D2RL::SharedEvents::Result::Success ||
	    g_overlay->registerFrameCallback(context, &frame, &frameHandle) != D2RL::Overlay::Result::Success) {
		std::snprintf(report, size, "FAILED (the panel or a listener was refused)");
		return;
	}
	std::snprintf(report, size, "ok (shown on the Alpha profile only)");
}

parts::PartReg g_part(166, "challenges", false, Install);  // after "chat", which starts player persistence

}  // namespace

}  // namespace pd2::challenges
