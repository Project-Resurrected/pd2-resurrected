// Esc > Challenges (#3495): the Alpha League's challenge track in game. Pure logic in alpha/challenge_panel.h.
//
// The pause menu row (pauselayoutgardenhd.json beside Chronicle, pauselayouthd.json below Loot Filter, both controller
// copies) ships hidden and is shown only while the Alpha opt-in is on (persistence::ChallengeFactsOn), so Standard keeps
// a stock menu even without this part. Its click opens a plugin panel (layouts/core-rules/SeasonChallengeshd.json):
// Chronicle's completion bar with confirmed / total, a status line only for a warning or read-only state, then one
// native scroll view with a dark card per objective (left chevron, label, X / Y, and the check once confirmed) whose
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
#include "sig.h"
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
#include <iterator>
#include <optional>

#define NOMINMAX
#include <windows.h>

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
constexpr int32_t RowHeight = 110, CardGap = 10, LineHeight = 40, DetailTop = 92, ListHeight = 1348, FillWidth = 892;
// Detail characters a line holds before it wraps: DETAIL_W (1056 units, 528 px at 1080p) at about 9.4 px a character
constexpr size_t DetailChars = 56;
// ICON_POOL of the layout: target status icons, one per target line shown. shortcut: past it a line shows no icon and
// one log line says so; raise both if open rows ever need more.
constexpr size_t IconPool = 96;
constexpr int32_t IconDrop = 3;  // from a line's top to its icon's (a 33-unit icon on a 40-unit line)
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
bool g_iconsLogged = false;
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
	if (height >= 0) r.height = height;  // -1: keep it (an image's size is its sprite's)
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
		using Mark = alpha::Row::Mark;
		int32_t y = 0;
		size_t icon = 0;
		for (size_t i = 0; i < Pool; ++i) {
			const auto n = std::to_string(i);
			const auto* row = i < rows.size() ? &rows[i] : nullptr;
			Show(panel, "Challenge" + n, row != nullptr, true);  // a disabled row would take its chevron's clicks and focus
			Show(panel, "Expand" + n, row != nullptr, true);
			if (!row) continue;
			const bool open = g_expanded.contains(i);
			std::string detail;
			int32_t lines = 0;
			for (size_t d = 0; d < row->details.size(); ++d) {
				// a target's icon sits beside the first line it wraps to
				if (open && row->marks[d]) {
					if (icon < IconPool) {
						const auto k = std::to_string(icon++);
						const int32_t top = y + DetailTop + lines * LineHeight + IconDrop;
						for (const auto& [name, mark] : {std::pair {"TargetOpen", Mark::Open}, std::pair {"TargetPending", Mark::Pending},
						                                  std::pair {"TargetDone", Mark::Confirmed}}) {
							Place(panel, name + k, top, -1);
							Show(panel, name + k, *row->marks[d] == mark);
						}
					} else if (!std::exchange(g_iconsLogged, true)) {
						plog::Warn("Season Challenges: more than %zu target lines open, the rest show no icon", IconPool);
					}
				}
				for (const auto& line : alpha::Wrap({row->details[d]}, DetailChars)) {
					detail += (detail.empty() ? "" : "\n") + line;
					++lines;
				}
			}
			if (!open) lines = 0;
			const int32_t height = RowHeight + (open ? lines * LineHeight + 16 : 0);
			Place(panel, "Challenge" + n, y, height);
			Place(panel, "Card" + n, 0, height - CardGap);  // the card grows over the open how-to, a gap to the next
			Place(panel, "Detail" + n, DetailTop, open ? lines * LineHeight : 1);
			y += height;
			Text(panel, "Name" + n, row->label);
			Text(panel, "Count" + n, row->pendingCount ? "" : row->count);
			Text(panel, "CountPending" + n, row->pendingCount ? row->count : "");
			Show(panel, "Check" + n, row->mark == Mark::Confirmed);  // else a blank slot: a pending row has its blue count
			Show(panel, "Expanded" + n, open);
			Text(panel, "Detail" + n, open ? detail : "");
			Show(panel, "Detail" + n, open);
		}
		for (; icon < IconPool; ++icon)
			for (const char* name : {"TargetOpen", "TargetPending", "TargetDone"}) Show(panel, name + std::to_string(icon), false);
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

// --- The controller (#3520) ---
// openPanel skips D2R's controller UI switcher, so the pad stayed on the world: D-pad and A reached the game behind the
// panel (A opened the stash). No SDK service gives a plugin panel pad focus or pad buttons, and the one controller route
// is Cosmetics'. The altar has the same gap and its fix is checked in game (#1456, core-events/altar_panel.cpp,
// docs/research/controller/altar-world-focus.md); this repeats it for a panel without an inventory beside it: once the
// panel is active in pad mode, the stash's pad open (93847 0x23cc40): input reset, the ControllerOverlay opened, then
// its help bar refreshed and the panel focused on its first chevron; B through the panel object's own vtable copy. The
// overlay's two-panel frame (0x1f6e50) is left out: this panel keeps its own frame. Signatures are the altar's; any
// miss leaves the panel as before (mouse and keyboard; B and Esc close it).
namespace pad {
sigscan::Entry FocusPanel {"PanelFocus", "season-pad", sigscan::Kind::Code, 0, 0,
                           "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 48 83 c4 20 5b e9 ?? ?? ?? ?? cc cc 48 89 5c 24 10"};
sigscan::Entry FetchPanel {"PanelFetch", "season-pad", sigscan::Kind::Code, 0, 0, "48 8b d1 48 8b 0d ?? ?? ?? ?? 48 85 c9 0f 85 ?? ?? ?? ??"};
sigscan::Entry ResetInput {"InputReset", "season-pad", sigscan::Kind::Code, 0, 0,
                           "8b 0d ?? ?? ?? ?? 33 c0 89 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 88 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 88 05 ?? ?? ?? ?? c7 05 ?? ?? ?? ?? 10 00 00 00 c7 05 ?? ?? ?? ?? 10 00 00 00 e9 ?? ?? ?? ??"};
sigscan::Entry PadMode {"PadMode", "season-pad", sigscan::Kind::Code, 0, 0, "48 83 ec 28 e8 ?? ?? ?? ?? 80 b8 c8 0d 00 00 00 75 10"};
sigscan::Entry ClearFocus {"PanelFocusClear", "season-pad", sigscan::Kind::Code, 0, 0,
                           "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 48 83 c4 20 5b e9 ?? ?? ?? ?? cc cc 48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 49 8b f8"};
sigscan::Entry FocusManager {"FocusManager", "season-pad", sigscan::Kind::Code, 0, 0,
                             "48 83 ec 28 48 8b 05 ?? ?? ?? ?? 48 85 c0 75 1a 48 8d 4c 24 30 88 44 24 30 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b 05 ?? ?? ?? ?? 48 8b 80 d0 00 00 00"};
sigscan::Entry OverlayB {"OverlayB", "season-pad", sigscan::Kind::Code, 0, 0, "40 56 57 41 57 48 83 ec 20 48 8b f1"};
sigscan::Entry OverlayC {"OverlayC", "season-pad", sigscan::Kind::Code, 0, 0,
                         "40 55 57 41 56 48 8b ec 48 81 ec 80 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 f8"};
sigscan::Entry FocusWidget {"WidgetFocus", "season-pad", sigscan::Kind::Code, 0, 0,
                            "48 89 5c 24 18 56 48 83 ec 20 48 8b da 48 8b f1 48 85 d2 75 1e 48 8d 4c 24 38 88 54 24 38 e8 ?? ?? ?? ?? 84 c0 74 43 cc"};
sigscan::Entry FindChild {"WidgetFind", "season-pad", sigscan::Kind::Code, 0, 0,
                          "40 53 55 56 57 41 54 48 83 ec 20 4c 89 7c 24 68 48 8b f2 48 8b f9 e8 ?? ?? ?? ?? 44 0f b6 80 18 01 00 00"};
sigscan::Entry MessageHandled {"MessageHandled", "season-pad", sigscan::Kind::Code, 0, 0,
                               "48 8b 05 ?? ?? ?? ?? 48 85 c0 74 08 0f b6 80 b8 00 00 00 c3 c3"};
sigscan::Entry MarkHandled {"MessageMarkHandled", "season-pad", sigscan::Kind::Code, 0, 0,
                            "48 8b 05 ?? ?? ?? ?? 48 85 c0 74 07 c6 80 b8 00 00 00 01 c3"};
sigscan::Entry* const Sigs[] = {&FocusPanel, &FetchPanel, &ResetInput, &PadMode,   &ClearFocus,     &FocusManager,
                                &OverlayB,   &OverlayC,   &FocusWidget, &FindChild, &MessageHandled, &MarkHandled};

template <class Fn>
auto Call(const sigscan::Entry& e) noexcept -> Fn* {
	return reinterpret_cast<Fn*>(e.address);
}
template <class T>
auto At(const void* p, int offset) noexcept -> T {
	return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(p) + offset);
}
auto Active(void* panel) noexcept -> bool { return panel != nullptr && At<uint8_t>(panel, 0x51) != 0; }  // a panel's active flag
auto Fetch(const char* name) noexcept -> void* { return Call<void*(const char*) noexcept>(FetchPanel)(name); }
auto InPad() noexcept -> bool { return Call<bool() noexcept>(PadMode)(); }

bool g_sigs = false;
int g_step = -1;        // frames into a pad open; -1: none waiting
bool g_open = false;    // a pad open asked for the ControllerOverlay, so the close undoes it
bool g_close = false;   // B pressed: closed on the next frame, not inside the panel's own message

void Dispatch(const char* command, const char* text) noexcept {
	const D2RL::Widgets::UiAction action {.structSize = D2RL::Widgets::UiActionSize, .target = "PanelManager", .command = command,
	                                      .text = text};
	g_widgets->dispatchUiAction(g_context, &action);
}

// B: D2R's own panels close on the controller action "back" (0x17) in their OnMessage; the SDK's plain Panel only passes
// messages to its children. The panel object alone gets a copy of its vtable with OnMessage (slot 4) wrapped, as the
// altar's; no game code is patched.
constexpr uint64_t InputMessageHash = 0x4ae067c6248b6042;           // "InputMessage", the message's first field
constexpr uint64_t ControllerActionBeginHash = 0x1e439768f7dd4594;  // "ControllerActionBegin", field 0x11
constexpr int BackAction = 0x17;
constexpr size_t VtableMax = 256;
void* g_vtable[VtableMax + 1] = {};  // [0] the RTTI slot before the table
void** g_panelVtable = nullptr;
using OnMessageFn = void (*)(void*, const uint64_t*) noexcept;
OnMessageFn g_onMessage = nullptr;

void OnPanelMessage(void* panel, const uint64_t* message) noexcept {
	g_onMessage(panel, message);
	if (message != nullptr && message[0] == InputMessageHash && message[0x11] == ControllerActionBeginHash) {
		const auto* action = reinterpret_cast<const uint8_t*>(message[0x22]);
		if (action != nullptr && At<int>(action, 0x10) == BackAction && action[0x18] == 0 &&
		    !Call<bool() noexcept>(MessageHandled)() && InPad()) {
			g_close = true;
			Call<void() noexcept>(MarkHandled)();
		}
	}
}

auto Executable(void* p) noexcept -> bool {
	MEMORY_BASIC_INFORMATION info {};
	return p != nullptr && VirtualQuery(p, &info, sizeof info) == sizeof info && info.State == MEM_COMMIT &&
	       (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

void Wrap(void* panel) noexcept {
	void**& vtable = *static_cast<void***>(panel);
	if (vtable == g_vtable + 1) return;
	if (g_panelVtable != nullptr && g_panelVtable != vtable) {
		plog::Info("Season Challenges: panel vtable changed (%p, was %p), B not handled", static_cast<void*>(vtable),
		           static_cast<void*>(g_panelVtable));
		return;
	}
	size_t n = 0;
	while (n < VtableMax && Executable(vtable[n])) ++n;
	if (n <= 4) {
		plog::Info("Season Challenges: panel vtable has %zu methods, B not handled", n);
		return;
	}
	g_panelVtable = vtable;
	g_vtable[0] = vtable[-1];
	std::memcpy(g_vtable + 1, vtable, n * sizeof(void*));
	g_onMessage = reinterpret_cast<OnMessageFn>(vtable[4]);
	g_vtable[1 + 4] = reinterpret_cast<void*>(&OnPanelMessage);
	vtable = g_vtable + 1;
}

// UI thread, each frame of a pad open (on an open, and on a switch to the pad, which builds the panel again)
void Step() noexcept {
	if (!InPad() || ++g_step > 120) {
		g_step = -1;
		return;
	}
	void* panel = Fetch(Panel);
	if (!Active(panel)) return;
	void* overlay = Fetch("ControllerOverlay");
	if (!g_open) {
		g_open = true;
		Call<void() noexcept>(ResetInput)();
		if (!Active(overlay)) Dispatch("OpenPanel", "ControllerOverlay");  // skipped when up: a second open adds nothing
		return;
	}
	if (!Active(overlay) && g_step < 10) return;  // shortcut: the overlay is waited for 10 frames, then the focus goes on
	g_step = -1;
	if (overlay != nullptr) {
		Call<void(void*) noexcept>(OverlayB)(overlay);
		Call<void(void*, int) noexcept>(OverlayC)(overlay, 1);
	}
	*reinterpret_cast<void**>(static_cast<char*>(panel) + 0x160) = nullptr;  // the remembered widget: start on the first row
	Call<void(void*) noexcept>(FocusPanel)(panel);
	Wrap(panel);
	void* manager = Call<void*() noexcept>(FocusManager)();
	void* chevron = Call<void*(void*, const char*) noexcept>(FindChild)(panel, "Expand0");
	if (manager != nullptr && chevron != nullptr && At<void*>(chevron, 0x550) == panel &&  // +0x550: a widget's panel
	    (At<void*>(manager, 0x188) != panel || At<void*>(manager, 0x190) == nullptr))
		Call<void(void*, void*) noexcept>(FocusWidget)(manager, chevron);
	plog::Info("Season Challenges: pad focus %s", manager != nullptr && At<void*>(manager, 0x188) == panel ? "on the panel" : "not taken");
}

// UI thread, once the panel is closed after a pad open: what the stash's close does in pad mode (0x23c2e0)
void Cleanup() noexcept {
	if (!g_open) return;
	g_open = false;
	g_step = -1;
	if (void* panel = Fetch(Panel)) Call<void(void*) noexcept>(ClearFocus)(panel);
	Dispatch("ClosePanel", "ControllerOverlay");
}
}  // namespace pad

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
			if (pad::g_sigs) pad::g_step = 0;
			else g_focusTries = 30;
		}
		if (g_dirty) {
			g_dirty = false;
			Draw(panel);
		}
		if (pad::g_close) {
			pad::g_close = false;
			g_panels->closePanel(g_context, g_handle);
		} else if (pad::g_step >= 0) {
			pad::Step();
		} else if (g_focusTries >= 0) {
			FocusFirst(panel);
		}
	} else if (pad::g_open) {
		pad::Cleanup();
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
	                D2RL::HasPanelServiceField(g_panels, D2RL::PanelServiceClosePanelFieldEnd) &&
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
	sigscan::Resolve(pad::Sigs, std::size(pad::Sigs), context->exeBase, nullptr, 0);
	pad::g_sigs = true;
	for (const sigscan::Entry* e : pad::Sigs) {
		if (e->state != sigscan::State::Ok) {
			pad::g_sigs = false;
			plog::Info("Season Challenges: signature %s %s, no pad focus", e->name, sigscan::StateText(e->state));
		}
	}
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
