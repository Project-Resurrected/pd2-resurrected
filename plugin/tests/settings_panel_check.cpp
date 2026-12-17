// Exercise a the filter reopen through the same message and frame callbacks as the game (#3115).
#define MODKIT_PLUGIN_NAME "aa-settings-host"
#define MODKIT_PLUGIN_VERSION "0.0.0"
#include "../settings-host/plugin.cpp"

#include <array>

int main() {
	using Action = D2RL::SharedEvents::UiMessageAction;
	using WidgetResult = D2RL::Widgets::Result;
	const D2RL::WidgetService widgets {.findPanel = [](const D2RL::PluginContext*, const char* name,
	                                                  D2RL::Widgets::WidgetHandle* handle) noexcept {
		if (std::strcmp(name, settings_rows::LootFilterPanel) != 0) {
			return WidgetResult::NotFound;
		}
		*handle = 1;  // the SDK keeps the same path handle across a native layout reload
		return WidgetResult::Success;
	}};
	const D2RL::PanelService panels {.openPanel = [](const D2RL::PluginContext*, D2RL::Panels::RegistrationHandle) noexcept {
		return D2RL::Panels::Result::Success;
	}};
	g_widgets = &widgets;
	g_panels = &panels;
	g_native = g_yield = true;
	g_filterRows = 1;
	LootConfig.address = reinterpret_cast<uint64_t>(+[]() noexcept -> uint8_t* { return nullptr; });
	alignas(int32_t) static std::array<uint8_t, DropdownSelected + sizeof(int32_t)> widget {};
	FetchPanel.address = reinterpret_cast<uint64_t>(+[](const char*) noexcept -> void* { return widget.data(); });
	FindChild.address = reinterpret_cast<uint64_t>(+[](void* panel, const char*) noexcept -> void* { return panel; });
	DropdownSelect.address = reinterpret_cast<uint64_t>(+[](void* native, int32_t state) noexcept {
		std::memcpy(static_cast<uint8_t*>(native) + DropdownSelected, &state, sizeof(state));
	});
	int32_t count = static_cast<int32_t>(std::size(settings_rows::LootFilterLabels));
	std::memcpy(widget.data() + DropdownCount, &count, sizeof(count));
	Row& row = g_rows.emplace_back();
	row.name = settings_rows::Dropdowns[0].row;
	row.dropdown = true;
	row.options.assign(std::begin(settings_rows::LootFilterLabels), std::end(settings_rows::LootFilterLabels));
	row.refreshIndex = [](void* ownerIndex) noexcept { return *static_cast<int32_t*>(ownerIndex); };
	int32_t active = 2;
	row.userData = &active;

	D2RL::SharedEvents::UiMessageEvent open {};
	open.target = "PausePanelMessage";
	open.command = "OpenLootFilter";
	if (OnUiMessage(nullptr, &open, nullptr) != Action::Consume) {
		return 1;
	}
	OnFrame(nullptr, nullptr, nullptr);
	if (row.shown != active) {
		std::puts("FAIL: first open did not show the active profile");
		return 1;
	}

	active = 3;
	const int32_t off = 0;
	std::memcpy(widget.data() + DropdownSelected, &off, sizeof(off));
	g_frames = WatchFrames - 1;  // an open request can land on a regular sync frame
	if (OnUiMessage(nullptr, &open, nullptr) != Action::Consume) {
		return 1;
	}
	OnFrame(nullptr, nullptr, nullptr);
	int32_t shown {};
	std::memcpy(&shown, widget.data() + DropdownSelected, sizeof(shown));
	if (shown != active || row.shown != active) {
		std::printf("FAIL: reopening showed %d, expected %d\n", shown, active);
		return 1;
	}
	++active;
	OnFrame(nullptr, nullptr, nullptr);
	if (row.shown != shown) {
		std::puts("FAIL: the open request was processed again on the next frame");
		return 1;
	}
	std::puts("PASS: reopening restores the active profile on a reset widget");
}
