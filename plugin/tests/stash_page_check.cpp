// The Shared tab's page steps (#3822) with D2R's own stepping behind the stash's OnMessage: the arrows stop at both ends, the
// pad's LB/RB and the Previous/Next Stash Page keys go round. No step may leave the Shared tab on a reserved page.
#include "../core-ui/stash_tabs.cpp"

#include <cstdio>

namespace stash_affinity {
void ShowBase(uint32_t) noexcept {}
void SetTabOpen(bool, uint32_t) noexcept {}
void SetStashOpen(bool) noexcept {}
auto TakeGlow() noexcept -> uint32_t { return 0; }
auto TakeMapGlow(int32_t) noexcept -> uint32_t { return 0; }
}  // namespace stash_affinity

namespace {

using namespace stash_tabs;

uint32_t g_shown = 0, g_count = 0;  // D2R's page (0-based) and page count
bool g_label = true;                // the page label can be read
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s (page %u of %u)\n", ok ? "PASS" : "FAIL", what, g_shown + 1, g_count);
	g_failures += ok ? 0 : 1;
}

// D2R's page step (1.4.0 0x23a730)
void Step(bool right, bool round) noexcept {
	const uint32_t last = g_count - 1;
	g_shown = right ? (g_shown < last ? g_shown + 1 : round ? 0 : last) : (g_shown > 0 ? g_shown - 1 : round ? last : 0);
}

void Native(void*, const uint64_t* message) noexcept {
	const auto* data = reinterpret_cast<const int32_t*>(message[0x22]);
	const bool key = message[0x11] == 0x4969a1819cf7201a;  // "BindingDown"
	const int32_t id = key ? data[0] : data[4];
	if (message[0x11] == ControllerActionEndHash) return;
	if (key ? id == 0x3d || id == 0x3e : id == CycleLeft || id == CycleRight) Step(key ? id == 0x3e : id == CycleRight, true);
}

auto Never() noexcept -> bool { return false; }
void Mark() noexcept {}
auto SharedTab(void*) -> uint8_t { return 1; }

auto FindWidget(const D2RL::PluginContext*, WidgetHandle, const char*, WidgetHandle* widget) noexcept -> Result {
	*widget = 1;
	return Result::Success;
}
auto GetText(const D2RL::PluginContext*, WidgetHandle, char* text, uint32_t size, uint32_t*) noexcept -> Result {
	std::snprintf(text, size, "Page %u / %u", g_shown + 1, g_count);
	return g_label ? Result::Success : Result::NotFound;
}
auto Dispatch(const D2RL::PluginContext*, const D2RL::Widgets::UiAction* action) noexcept -> Result {
	Step(std::strcmp(action->command, "SharedStashRight") == 0, false);
	return Result::Success;
}

void Message(uint64_t kind, const void* data) {
	uint64_t message[0x23] {InputMessageHash};
	message[0x11] = kind;
	message[0x22] = reinterpret_cast<uint64_t>(data);
	StashOnMessage(nullptr, message);
	while (g_head < g_tail) Send();  // the frames after it
}
void Pad(int32_t id, bool down) {
	const int32_t action[8] {0, 0, 0, 0, id};
	Message(down ? ControllerActionBeginHash : ControllerActionEndHash, action);
}
void Tap(int32_t id) {
	Pad(id, true);
	Pad(id, false);
}
void Key(int32_t id) { Message(0x4969a1819cf7201a, &id); }

// The mouse's arrow, as D2R sends it: OnUiMessage lets it through or takes it
void Arrow(bool right) {
	const D2RL::SharedEvents::UiMessageEvent event {.structSize = sizeof(D2RL::SharedEvents::UiMessageEvent), .target = "BankPanelMessage",
	                                                .command = right ? "SharedStashRight" : "SharedStashLeft", .text = ""};
	if (OnUiMessage(nullptr, &event, nullptr) == D2RL::SharedEvents::UiMessageAction::Continue) Step(right, false);
	while (g_head < g_tail) Send();
}

void Open(uint32_t pages, uint32_t page) {
	SetOpen(false);
	SetOpen(true);
	g_view = View::None;
	g_tab = 1;
	g_count = pages;
	g_shown = g_page = page;
}

auto Reserved() -> bool { return g_shown >= aff::FirstReservedPage && g_shown <= aff::LastReservedPage; }

template <class Press>
auto Walk(int steps, Press press) -> bool {
	bool clean = true;
	for (int i = 0; i < steps; ++i) {
		press();
		clean = clean && !Reserved() && g_page == g_shown;
	}
	return clean;
}

}  // namespace

int main() {
	static constexpr D2RL::WidgetService Widgets {.serviceSize = D2RL::WidgetServiceSize, .serviceVersion = D2RL::WidgetService::AbiVersion,
	                                              .findWidget = FindWidget, .dispatchUiAction = Dispatch, .getText = GetText};
	g_widgets = &Widgets;
	g_panel = 1;
	g_onMessage = Native;
	MessageHandled.address = reinterpret_cast<uint64_t>(&Never);
	MarkHandled.address = reinterpret_cast<uint64_t>(&Mark);
	BankIndex.address = reinterpret_cast<uint64_t>(&SharedTab);
	BankIndex.state = sigscan::State::Ok;

	for (const uint32_t pages : {22u, 24u}) {  // a Classic or LoD character's, RotW's
		for (const bool label : {true, false}) {
			std::printf("%u pages, the label %s\n", pages, label ? "read" : "not read");
			g_label = label;
			Open(pages, 0);
			Check(Walk(40, [] { Tap(CycleLeft); }), "LB from the first page never shows a reserved page");
			Open(pages, 0);
			Check(Walk(40, [] { Tap(CycleRight); }), "RB from the first page never shows a reserved page");
			Open(pages, 0);
			g_tab = -1;  // the mouse's tab bar names no tab
			Check(Walk(40, [] { Key(0x3d); }), "nor does the Previous Stash Page key");
			Open(pages, 0);
			g_tab = -1;
			Check(Walk(40, [] { Key(0x3e); }), "nor does the Next Stash Page key");
			for (const uint32_t page : {0u, 7u, 14u, 22u, 23u}) {
				if (page > aff::LastReservedPage && (page >= pages || !label)) {
					continue;  // RotW's spare pages, which LB reaches only with the page count off the label
				}
				for (const bool leftFirst : {true, false}) {
					const int32_t first = leftFirst ? CycleLeft : CycleRight, second = leftFirst ? CycleRight : CycleLeft;
					for (const bool firstUp : {true, false}) {
						Open(pages, page);
						std::printf("page %u, %s first, %s up first\n", page + 1, leftFirst ? "LB" : "RB", firstUp == leftFirst ? "LB" : "RB");
						Pad(first, true);
						Pad(second, true);
						Check(g_shown == page && g_page == page, "LB + RB for the Cube chord ends on the page it began on");
						Pad(firstUp ? first : second, false);
						Pad(firstUp ? second : first, false);
						Check(g_shown == page && g_page == page, "and stays there when both are let go");
					}
				}
			}
			Open(pages, 0);
			g_tab = -1;
			Check(Walk(40, [] { Tap(CycleLeft); }), "nor does LB after a mouse click on the tab");
			Open(pages, 3);
			Tap(CycleLeft);
			Check(g_shown == 2, "LB steps one page back");
			Tap(CycleRight);
			Check(g_shown == 3, "RB steps one page on");
		}
	}

	g_label = true;
	Open(24, 0);
	Tap(CycleLeft);
	Check(g_shown == 23, "RotW's spare last page stays in reach of LB");
	Arrow(false);
	Arrow(false);
	Check(g_shown == aff::FirstReservedPage - 1 && g_page == g_shown, "the mouse's left arrow goes from there over the reserved pages");
	Open(24, 22);
	Tap(CycleLeft);
	Check(g_shown == aff::FirstReservedPage - 1 && g_page == g_shown, "so does LB alone");
	Open(24, 22);
	Key(0x3d);
	Check(g_shown == aff::FirstReservedPage - 1 && g_page == g_shown, "and the Previous Stash Page key");
	Open(24, 22);
	Pad(CycleLeft, true);
	Arrow(false);
	Arrow(false);
	Pad(CycleLeft, false);
	Check(g_shown == aff::FirstReservedPage - 2 && g_page == g_shown, "LB let go after the mouse stepped on does not turn the page again");
	Open(24, aff::MapsPage);
	g_view = View::Maps;
	Key(0x3e);
	Check(g_shown == aff::MapsPage, "the page keys leave the Maps tab on its page");
	std::printf(g_failures == 0 ? "all passed\n" : "%d failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
