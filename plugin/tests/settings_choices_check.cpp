// The settings host's kept choices (#3861): the plugin's own code with a stand-in for Controller QoL, whose config a Repair resets.
#include "../settings-host/plugin.cpp"

#include <filesystem>

namespace {

int g_failed = 0;
void Check(const char* name, bool ok) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_failed += ok ? 0 : 1;
}

constexpr const char* Colors[] = {"Ice Blue", "Gold", "Emerald"};
constexpr const char* Portals = "controller-qol-updates/qol_prioritize_portals";
constexpr const char* Overlay = "controller-qol-updates/aim_overlay_enabled";
constexpr const char* Color = "controller-qol-updates/aim_ground_reticle_color";

// Controller QoL's config as the release ships it, and how often the host changed it
struct Config {
	bool portals = true, overlay = false;
	int32_t color = 0;
	int writes = 0;
	abi::RowHandle portalsRow = 0, overlayRow = 0, colorRow = 0;
};
void __cdecl OnPortals(bool value, void* data) noexcept {
	static_cast<Config*>(data)->portals = value;
	++static_cast<Config*>(data)->writes;
}
void __cdecl OnOverlay(bool value, void* data) noexcept {
	static_cast<Config*>(data)->overlay = value;
	++static_cast<Config*>(data)->writes;
}
void __cdecl OnColor(int32_t value, void* data) noexcept {
	static_cast<Config*>(data)->color = value;
	++static_cast<Config*>(data)->writes;
}

// A start of the game: the host reads its file, the owner adds its rows, the first frame runs
void Start(Config& config, const std::wstring& path) {
	g_rows.clear();
	g_choicesPath = path;
	g_choices = path.empty() ? settings_choices::Choices {} : ReadChoices(path);
	abi::ToggleSpec toggle {.structSize = sizeof(abi::ToggleSpec), .pluginId = "controller-qol-updates",
	                        .key = "qol_prioritize_portals", .value = config.portals, .onApplied = OnPortals, .userData = &config};
	(void)AddToggle(&toggle, &config.portalsRow);
	toggle.key = "aim_overlay_enabled";
	toggle.value = config.overlay;
	toggle.onApplied = OnOverlay;
	(void)AddToggle(&toggle, &config.overlayRow);
	const abi::DropdownSpec dropdown {.structSize = sizeof(abi::DropdownSpec), .pluginId = "controller-qol-updates",
	                                  .key = "aim_ground_reticle_color", .options = Colors, .optionCount = 3,
	                                  .selectedIndex = config.color, .onApplied = OnColor, .userData = &config};
	(void)AddDropdown(&dropdown, &config.colorRow);
	RestoreChoices();
	SaveChoices();
}

void Click(const char* row) {
	const std::string text = std::string(settings_rows::ClickPrefix) + row;
	D2RL::SharedEvents::UiMessageEvent event {};
	event.target = "PanelManager";
	event.command = "OpenPanel";
	event.text = text.c_str();
	(void)OnUiMessage(nullptr, &event, nullptr);
	SaveChoices();
}

// A dropdown pick; its widget is D2R's, so the test does what OnPick does with the picked option
void Pick(Config& config, int32_t index) {
	{
		const std::lock_guard guard(g_lock);
		Row* row = Find(config.colorRow);
		row->index = index;
		Keep(*row, true);
	}
	OnColor(index, &config);
	SaveChoices();
}

}  // namespace

int main() {
	using namespace settings_choices;
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / L"pd2r_settings_choices_check";
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	const std::wstring path = (folder / L"aa-settings-host-choices.txt").wstring();

	Config config;
	Start(config, path);
	Check("without choices nothing is set and no file is made", config.writes == 0 && !std::filesystem::exists(path));
	(void)SetToggle(config.portalsRow, false);
	SaveChoices();
	Check("the owner's own change is no choice", g_choices.empty() && !std::filesystem::exists(path));
	(void)SetToggle(config.portalsRow, true);

	Click(Portals);
	Click(Overlay);
	Pick(config, 2);
	Check("clicks reach the owner", !config.portals && config.overlay && config.color == 2 && config.writes == 3);
	Check("the choices are saved, the overlay's is not", ReadChoices(path) == Choices {{Portals, "off"}, {Color, "Emerald"}});

	config.writes = 0;
	Start(config, path);
	Check("a normal start sets nothing", config.writes == 0);

	config = {};  // Repair: the shipped file is back
	Start(config, path);
	Check("after a Repair the choices are set again", !config.portals && config.color == 2 && config.writes == 2);
	Check("the overlay stays as shipped", !config.overlay);
	RestoreChoices();
	Check("once", config.writes == 2);

	(void)SetToggle(config.portalsRow, true);  // the config was edited while the game runs
	(void)SetDropdown(config.colorRow, 1);
	SaveChoices();
	Check("the owner's change moves a choice", ReadChoices(path) == Choices {{Portals, "on"}, {Color, "Gold"}});
	(void)SetDropdown(config.colorRow, 7);
	Check("an index the owner does not have moves none", g_choices.at(Color) == "Gold");

	config = {};
	Start(config, L"");
	Click(Portals);
	Check("without a path nothing is kept", g_choices.empty() && !g_choicesChanged && !config.portals);
	Check("League keeps none", IsLeague("PD2RLeague") && IsLeague("pd2rleague") && !IsLeague("PD2Resurrected") && !IsLeague(""));

	const Choices parsed = Parse(std::string(Header) + " " + Portals + "=off \r\n" + Overlay + " = on\nno line\n" + Color + " =\n");
	Check("a file with other lines gives the kept rows with a value", parsed == Choices {{Portals, "off"}});
	Check("text and back", Parse(Text({{Portals, "on"}, {Color, "Ice Blue"}})) == Choices {{Portals, "on"}, {Color, "Ice Blue"}});
	Check("a toggle's odd value sets nothing", !ToggleToSet({{Portals, "maybe"}}, Portals, true));
	Check("an option the owner dropped sets nothing", IndexToSet({{Color, "Violet"}}, Color, {"Ice Blue", "Gold"}, 0) == -1);

	std::filesystem::remove_all(folder);
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
