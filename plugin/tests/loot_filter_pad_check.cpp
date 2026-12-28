// Esc > Loot Filter with a controller (#3946): the filter's panel takes the pad's focus from the pause menu it covers and gives
// it back when it closes, as D2R's own filter screen does. Driven through the plugin's frame callback.
#define MODKIT_PLUGIN_NAME "aa-settings-host"
#define MODKIT_PLUGIN_VERSION "0.0.0"
#include "../settings-host/plugin.cpp"

#include <array>

namespace {

struct FakePanel {
	std::array<uint8_t, 0x600> bytes {};
	void Open(bool open) { bytes[0x51] = open ? 1 : 0; }
};
FakePanel loot, garden, classic, messageBox;
struct {
	std::array<uint8_t, 0x188> before {};
	void* panel = nullptr;  // +0x188
} manager;
static_assert(offsetof(decltype(manager), panel) == 0x188);
bool pad = true;
int focused = 0, cleared = 0;

int failures = 0;
void check(const char* what, bool ok) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++failures;
	}
}

auto Focused() -> void* { return manager.panel; }
void Frame() { OnFrame(nullptr, nullptr, nullptr); }

}  // namespace

int main() {
	const D2RL::WidgetService widgets {.findPanel = [](const D2RL::PluginContext*, const char*, D2RL::Widgets::WidgetHandle*) noexcept {
		return D2RL::Widgets::Result::NotFound;
	}};
	g_widgets = &widgets;
	FetchPanel.address = reinterpret_cast<uint64_t>(+[](const char* name) noexcept -> void* {
		return std::strcmp(name, settings_rows::LootFilterPanel) == 0 ? &loot
		       : std::strcmp(name, "PauseLayoutGarden") == 0          ? &garden
		       : std::strcmp(name, "PauseLayout") == 0                ? &classic
		                                                              : nullptr;
	});
	pad_panel::PadMode.address = reinterpret_cast<uint64_t>(+[]() noexcept { return pad; });
	pad_panel::FocusManager.address = reinterpret_cast<uint64_t>(+[]() noexcept -> void* { return &manager; });
	pad_panel::FocusPanel.address = reinterpret_cast<uint64_t>(+[](void* panel) noexcept {
		check("only an open panel is given the focus (D2R stops on a closed one)", static_cast<uint8_t*>(panel)[0x51] != 0);
		manager.panel = panel;
		++focused;
	});
	pad_panel::ClearFocus.address = reinterpret_cast<uint64_t>(+[](void* panel) noexcept {
		manager.panel = manager.panel == panel ? nullptr : manager.panel;
		++cleared;
	});
	g_pad = true;

	for (FakePanel* pause : {&garden, &classic}) {
		focused = 0;
		pause->Open(true);
		manager.panel = pause;
		Frame();
		check("the pause menu alone keeps its focus", Focused() == pause && focused == 0);
		loot.Open(true);
		Frame();
		check("the open filter panel takes the focus from the pause menu", Focused() == &loot);
		Frame();
		check("once", focused == 1);

		manager.panel = &messageBox;
		Frame();
		check("a message box over the panel keeps its focus", Focused() == &messageBox);
		manager.panel = pause;  // a change to the mouse and back builds the menu again, which takes the focus
		Frame();
		check("the panel takes the focus again after the menu was built anew", Focused() == &loot);

		loot.Open(false);
		Frame();
		check("closing the panel gives the pause menu its focus back", Focused() == pause && cleared > 0);
		focused = 0;
		Frame();
		check("and only once", focused == 0);
		pause->Open(false);
	}

	loot.Open(true);
	manager.panel = &garden;  // the menu closed first
	Frame();
	check("a closed pause menu does not keep the focus", Focused() == &loot);
	loot.Open(false);
	Frame();
	check("without a pause menu nothing stays focused", Focused() == nullptr);

	pad = false;
	garden.Open(true);
	manager.panel = &garden;
	focused = cleared = 0;
	loot.Open(true);
	Frame();
	loot.Open(false);
	Frame();
	check("the mouse moves no focus", focused == 0 && cleared == 0 && Focused() == &garden);

	if (failures == 0) {
		std::puts("PASS: the loot filter panel takes and returns the controller's focus");
	}
	return failures;
}
