// The Sacrifice Altar when the player changes between the mouse and the controller (#3947). D2R closes every screen at that change,
// tells it with SystemMessage:InputMethodChanged and builds the panels from the other layout an update later; the altar then opens
// again. A close by the player stays closed, and the amulet is always in one place. Driven through the altar's own entry points.
#include "../core-events/altar_panel.cpp"

#include <array>
#include <utility>
#include <vector>

namespace {

int cancels = 0, failures = 0;  // cancels: a guest's grant given back to the host

void check(const char* what, bool ok) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++failures;
	}
}

}  // namespace

// The altar's game side, not reached here
auto AltarPage() noexcept -> D2RL::Inventory::PageRegistrationHandle { return 1; }
auto Desecrate(d2r::Game*, d2r::Unit*, d2r::Unit*) noexcept -> DesecrateResult { return DesecrateResult::Refused; }
auto BrickAmulet(d2r::Game*, d2r::Unit*, D2RL::PlayerHandle, D2RL::ItemHandle) noexcept -> bool { return false; }
auto AtSacrificeAltar(d2r::Unit*) noexcept -> bool { return false; }
auto event_players::Send(D2RL::Network::PeerHandle, uint16_t message, const void*, uint32_t) noexcept -> bool {
	cancels += message == altar::Cancel ? 1 : 0;
	return true;
}
auto event_players::Current() noexcept -> Session { return {}; }
auto event_players::Resolve(D2RL::Network::PeerHandle) noexcept -> D2RL::PlayerHandle { return {}; }

namespace {

void Method() noexcept {}
void PanelMessage(void*, const uint64_t*) noexcept {}
// D2R's vtable of a plain panel: the RTTI slot, five methods (slot 4 takes the messages), then no code
void* stock[] = {nullptr, reinterpret_cast<void*>(&Method), reinterpret_cast<void*>(&Method), reinterpret_cast<void*>(&Method),
                 reinterpret_cast<void*>(&Method), reinterpret_cast<void*>(&PanelMessage), nullptr};

struct alignas(8) FakePanel {
	std::array<uint8_t, 0x600> bytes {};
	void Build() {
		bytes = {};
		*reinterpret_cast<void***>(bytes.data()) = stock + 1;
	}
	void Active(bool on) { bytes[0x51] = on ? 1 : 0; }
};
FakePanel altarPanel, inventoryPanel, overlayPanel;
std::array<uint8_t, 0x200> manager {}, game {}, unit {};
bool pad = false, open = false, handled = false, guest = false, openFails = false;
bool inSlot = false;  // the amulet: in the altar's slot, or
int inInventory = 0;  // moved to the inventory this often
int opens = 0, focused = 0;
uint64_t generation = 0;
std::vector<std::pair<D2RL::Threads::Callback, void*>> uiWork, gameWork;

void Run(std::vector<std::pair<D2RL::Threads::Callback, void*>>& work) {
	for (const auto& [callback, user] : std::exchange(work, {})) callback(nullptr, user);
}

void Frames(int n) {
	for (int i = 0; i < n; ++i) {
		Run(uiWork);
		OnFrame(nullptr, nullptr, nullptr);
		Run(gameWork);
	}
}

void Show(bool on) {
	open = on;
	altarPanel.Active(on);
	inventoryPanel.Active(on);
}

void Message(const char* target, const char* command, const char* text) {
	const D2RL::SharedEvents::UiMessageEvent event {.structSize = D2RL::SharedEvents::UiMessageEventSize, .target = target,
	                                                .command = command, .text = text};
	OnUiMessage(nullptr, &event, nullptr);
}

// D2R's change of input, its two halves: every screen closed and the message, then the panels from the other layout
void CloseForChange() {
	Show(false);
	Message("SystemMessage", "InputMethodChanged", nullptr);
}
void Rebuild(bool toPad) {
	pad = toPad;
	altarPanel.Build();
	inventoryPanel.Build();
	focused = 0;
}
void Change(bool toPad, int between = 0) {
	CloseForChange();
	Frames(between);
	Rebuild(toPad);
	Frames(10);
}

// The controller's B, as D2R sends it to the panel
void PressB() {
	std::array<uint8_t, 0x20> action {};
	action[0x10] = BackAction;
	std::array<uint64_t, 0x23> message {};
	message[0] = InputMessageHash;
	message[0x11] = ControllerActionBeginHash;
	message[0x22] = reinterpret_cast<uint64_t>(action.data());
	handled = false;
	const auto vtable = *reinterpret_cast<void***>(altarPanel.bytes.data());
	reinterpret_cast<OnMessageFn>(vtable[4])(altarPanel.bytes.data(), message.data());
}

void Session(life::GameplayEventKind kind) {
	const life::GameplayEvent event {.structSize = sizeof event, .kind = kind, .playerId = 1, .sessionGeneration = generation};
	OnSession(nullptr, &event, nullptr);
}

// A new game, the altar used in it and an amulet put in
void UseAltar(bool withPad, bool asGuest = false) {
	Session(life::GameplayEventKind::GameLeft);
	uiWork.clear();
	gameWork.clear();
	++generation;
	Session(life::GameplayEventKind::LocalPlayerReady);
	Rebuild(withPad);
	Show(false);
	guest = asGuest;
	openFails = inSlot = false;
	inInventory = opens = cancels = 0;
	Frames(40);
	if (guest) {
		const uint64_t ticket = 9;
		altar::Client(altar::Open, &ticket, sizeof ticket);
	} else {
		OpenAltarPanel(reinterpret_cast<d2r::Game*>(game.data()), reinterpret_cast<d2r::Unit*>(unit.data()));
	}
	Frames(10);
	check("the altar opens when it is used", open && opens == 1);
	inSlot = true;
}

// The altar is still in use: open once more, the amulet untouched, a guest's grant kept
void StillOpen(const char* what) {
	Frames(100);
	check(what, open && opens == 2 && inSlot && inInventory == 0 && cancels == 0 && focused == (pad ? 1 : 0));
}

// Closed for good and the amulet given back once, also after a later change of input
void StaysClosed(const char* what) {
	Frames(100);
	Change(!pad);
	Frames(100);
	check(what, !open && opens == 1 && !inSlot && inInventory == 1);
}

template <class Fn>
void Bind(sigscan::Entry& e, Fn* fn) {
	e.address = reinterpret_cast<uint64_t>(fn);
	e.state = sigscan::State::Ok;
}

}  // namespace

int main() {
	D2RL::PanelService panelService {};
	panelService.openPanel = [](const D2RL::PluginContext*, panels::RegistrationHandle) noexcept {
		if (openFails) return panels::Result::Busy;
		++opens;
		Show(true);
		return panels::Result::Success;
	};
	panelService.closePanel = [](const D2RL::PluginContext*, panels::RegistrationHandle) noexcept {
		Show(false);
		return panels::Result::Success;
	};
	panelService.getPanelInfo = [](const D2RL::PluginContext*, panels::RegistrationHandle, panels::PanelInfo* info) noexcept {
		info->presentationState = open ? panels::PresentationState::Open : panels::PresentationState::Closed;
		return panels::Result::Success;
	};
	D2RL::WidgetService widgetService {};
	widgetService.dispatchUiAction = [](const D2RL::PluginContext*, const D2RL::Widgets::UiAction* action) noexcept {
		if (std::strcmp(action->text, "ControllerOverlay") == 0) overlayPanel.Active(std::strcmp(action->command, "OpenPanel") == 0);
		return D2RL::Widgets::Result::Success;
	};
	D2RL::InventoryService inventoryService {};
	inventoryService.getLocalPlayer = [](const D2RL::PluginContext*, D2RL::PlayerHandle* player) noexcept {
		*player = 5;
		return inv::Result::Success;
	};
	inventoryService.getCursorItem = [](const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle*) noexcept {
		return inv::Result::NotFound;
	};
	inventoryService.forEachInventoryItem = [](const D2RL::PluginContext*, D2RL::PlayerHandle, const inv::ItemFilter*,
	                                           inv::ItemCallback callback, void* user) noexcept {
		const items::ItemInfo amulet {.structSize = sizeof amulet, .handle = 3, .code = AmuletCode, .runtimeId = 21};
		if (inSlot) callback(nullptr, &amulet, user);
		return inv::Result::Success;
	};
	D2RL::ItemService itemService {};
	itemService.executeExistingItemTransaction = [](const D2RL::PluginContext*, const items::ExistingItemTransaction*,
	                                                items::ExistingItemTransactionResult*) noexcept {
		inSlot = false;
		++inInventory;
		return items::Result::Success;
	};
	D2RL::ThreadService threadService {};
	threadService.runOnUiThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback callback, void* user) noexcept {
		uiWork.emplace_back(callback, user);
		return D2RL::Threads::Result::Success;
	};
	threadService.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback callback, void* user) noexcept {
		if (guest) return D2RL::Threads::Result::Unavailable;
		gameWork.emplace_back(callback, user);
		return D2RL::Threads::Result::Success;
	};
	g_panels = &panelService;
	g_widgets = &widgetService;
	g_inventory = &inventoryService;
	g_items = &itemService;
	g_threads = &threadService;
	g_panel = 1;
	*reinterpret_cast<uint16_t*>(game.data() + d2r::rva::GameIdField) = 4;
	*reinterpret_cast<uint32_t*>(unit.data() + d2r::rva::UnitIdField) = 1;
	Bind(d2r::sig::GameKey, +[](uint16_t) noexcept -> uint64_t { return 77; });
	Bind(d2r::sig::GameById, +[](uint64_t) noexcept -> d2r::Game* { return nullptr; });
	Bind(FetchPanel, +[](const char* name) noexcept -> void* {
		return std::strcmp(name, FullPanelName) == 0         ? &altarPanel
		       : std::strcmp(name, "ControllerOverlay") == 0 ? &overlayPanel
		       : std::strcmp(name, "PlayerInventoryExpansionLayout") == 0 ? &inventoryPanel : nullptr;
	});
	Bind(PadMode, +[]() noexcept { return pad; });
	Bind(ResetInput, +[]() noexcept {});
	Bind(OverlayA, +[](void*, int) noexcept {});
	Bind(OverlayB, +[](void*) noexcept {});
	Bind(OverlayC, +[](void*, int) noexcept {});
	Bind(ClearFocus, +[](void*) noexcept {});
	Bind(FocusPanel, +[](void* panel) noexcept { focused += panel == &altarPanel ? 1 : 0; });
	Bind(FocusManager, +[]() noexcept -> void* { return manager.data(); });
	Bind(FindChild, +[](void*, const char*) noexcept -> void* { return nullptr; });
	Bind(MessageHandled, +[]() noexcept { return handled; });
	Bind(MarkHandled, +[]() noexcept { handled = true; });
	g_focusSigs = true;

	// The change, both ways, at every phase of the watcher that gives an amulet back
	for (int phase = 0; phase < static_cast<int>(WatchFrames); ++phase) {
		UseAltar(false);
		Frames(phase);
		Change(true, 5);
		StillOpen("mouse to controller: the altar opens again, with the pad's focus");
		UseAltar(true);
		Frames(phase);
		Change(false, 5);
		StillOpen("controller to mouse: the altar opens again");
		check("the controller's help bar is gone", overlayPanel.bytes[0x51] == 0);
	}
	UseAltar(false);
	Change(true);
	PressB();
	Frames(100);
	check("B closes the altar that opened again", !open && opens == 2 && !inSlot && inInventory == 1);
	UseAltar(true);
	Change(false);
	Change(true);
	check("there and back", open && opens == 3 && inSlot && inInventory == 0 && focused == 1);
	UseAltar(false, true);
	Change(true, 5);
	StillOpen("a guest keeps the host's grant");

	// The player's own closes
	UseAltar(true);
	PressB();
	StaysClosed("B");
	UseAltar(true);
	PressB();
	Change(false);
	StaysClosed("B, and a change before the next frame");
	UseAltar(false);
	Message("PanelManager", "TogglePanel", FullPanelName);
	Change(true);
	StaysClosed("a click on the X, and a change before the next frame");
	UseAltar(false);
	Message("PanelManager", "OpenPanel", ConfirmText);
	Change(true);
	StaysClosed("confirm, and a change before the game takes it");
	UseAltar(false);
	Show(false);
	Frames(1);
	Change(true);
	StaysClosed("Escape, death or a new level: closed without the message, a change right after it");
	UseAltar(false, true);
	Show(false);
	Frames(100);
	Change(true);
	check("a guest's own close gives the grant back once", !open && opens == 1 && cancels == 1);

	// The end of the game, and changes that do not finish
	UseAltar(false);
	CloseForChange();
	Session(life::GameplayEventKind::GameLeft);
	Rebuild(true);
	Frames(100);
	check("the end of the game", !open && opens == 1);
	UseAltar(false);
	CloseForChange();
	StaysClosed("the other layout never comes");
	UseAltar(false);
	openFails = true;
	Change(true);
	openFails = false;
	StaysClosed("the panel does not open");

	if (failures == 0) std::puts("PASS: the altar stays in use through a change of the input and closes when the player closes it");
	return failures == 0 ? 0 : 1;
}
