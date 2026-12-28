// The player's own choices on the options rows (#3861), without engine types. Controller QoL saves its rows in
// controller-qol-updates.toml. The release manages that file: it holds compatibility settings too, a launcher Repair puts
// the shipped one back and League checks it before Play. So the host keeps the choices apart, in a file of its own, and
// gives them to the owner again when a start finds other values. tests/settings_choices_check.cpp checks it.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace settings_choices {

// Not aim_overlay_enabled: it ships off for loader 1.4 (#2726), and a Repair stays the way back from it. The filter's row is not
// here either: loot-filter.toml is the player's file already (release.toml, preserve).
inline constexpr const char* Rows[] = {
	"controller-qol-updates/qol_prioritize_portals",
	"controller-qol-updates/qol_prioritize_stash_boxes",
	"controller-qol-updates/qol_prioritize_chests",
	"controller-qol-updates/aim_snapping_enabled",
	"controller-qol-updates/aim_ground_reticle_color",
	"controller-qol-updates/aim_lock_reticle_color",
};

inline auto Kept(std::string_view row) -> bool {
	for (const char* kept : Rows) {
		if (row == kept) {
			return true;
		}
	}
	return false;
}

// The launcher's League profile runs only with the release's own bytes in every managed file, so nothing is set again there.
inline auto IsLeague(std::string_view mod) -> bool {
	constexpr std::string_view Name = "pd2rleague";
	if (mod.size() != Name.size()) {
		return false;
	}
	for (size_t i = 0; i < mod.size(); ++i) {
		const char c = mod[i] >= 'A' && mod[i] <= 'Z' ? static_cast<char>(mod[i] - 'A' + 'a') : mod[i];
		if (c != Name[i]) {
			return false;
		}
	}
	return true;
}

using Choices = std::map<std::string, std::string>;  // row -> "on", "off" or a dropdown's option label

inline auto ToggleText(bool on) -> const char* {
	return on ? "on" : "off";
}

inline constexpr std::string_view Header =
	"# Your choices in Options > Gameplay. The game sets them again at each start, also after a launcher Repair.\r\n"
	"# To change one of these in controller-qol-updates.toml by hand while the game is closed, delete its line here.\r\n";

inline auto Text(const Choices& choices) -> std::string {
	std::string text(Header);
	for (const auto& [row, value] : choices) {
		text += row + " = " + value + "\r\n";
	}
	return text;
}

// One "<row> = <value>" a line; any other line, and a row that is not kept, is left out
inline auto Parse(std::string_view text) -> Choices {
	const auto trim = [](std::string_view s) {
		const size_t first = s.find_first_not_of(" \t\r");
		return first == std::string_view::npos ? std::string_view {} : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
	};
	Choices choices;
	while (!text.empty()) {
		const size_t end = text.find('\n');
		const std::string_view line = text.substr(0, end);
		text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);
		const size_t equals = line.find('=');
		if (equals == std::string_view::npos) {
			continue;
		}
		const std::string_view row = trim(line.substr(0, equals)), value = trim(line.substr(equals + 1));
		if (Kept(row) && !value.empty()) {
			choices[std::string(row)] = std::string(value);
		}
	}
	return choices;
}

// What a toggle's owner has to be told: nothing when there is no choice or it has that value already
inline auto ToggleToSet(const Choices& choices, const std::string& row, bool value) -> std::optional<bool> {
	const auto choice = choices.find(row);
	if (choice == choices.end() || (choice->second != ToggleText(true) && choice->second != ToggleText(false))) {
		return std::nullopt;
	}
	const bool chosen = choice->second == ToggleText(true);
	return chosen == value ? std::nullopt : std::optional<bool>(chosen);
}

// The same for a dropdown: the option's index, or -1 (also when the owner no longer offers it)
inline auto IndexToSet(const Choices& choices, const std::string& row, const std::vector<std::string>& options, int32_t index)
	-> int32_t {
	const auto choice = choices.find(row);
	for (size_t i = 0; choice != choices.end() && i < options.size(); ++i) {
		if (options[i] == choice->second) {
			return static_cast<int32_t>(i) == index ? -1 : static_cast<int32_t>(i);
		}
	}
	return -1;
}

}  // namespace settings_choices
