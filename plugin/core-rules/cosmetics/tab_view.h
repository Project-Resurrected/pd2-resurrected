// What the inventory Cosmetics tab shows for one stored portal and aura choice. Pure, so a host check covers it.
#pragma once

#include "cosmetic_aura.h"
#include "player_store.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace pd2::cosmetics {

struct Option {
	const char* widget;
	const char* verb;  // the chat command that owns the choice
	const char* arg;
	const char* label;
	int choice;
};

inline constexpr Option PortalOptions[] = {
    {"CosmeticsPortalDefault", "portal", "default", "Default", 0},
    {"CosmeticsPortalAngelic", "portal", "angelic", "Angelic", persistence::PortalChoice::Angelic},
};
inline constexpr Option BacklightOptions[] = {
    {"CosmeticsBacklightDefault", "aura", "default", "Default", 0},
    {"CosmeticsBacklightDclone", "aura", "dclone", "Diablo Clone", aura::Bosses[0].choice},
    {"CosmeticsBacklightRathma", "aura", "rathma", "Rathma", aura::Bosses[1].choice},
    {"CosmeticsBacklightLucion", "aura", "lucion", "Lucion", aura::Bosses[2].choice},
};
static_assert(sizeof(BacklightOptions) / sizeof(Option) == 1 + sizeof(aura::Bosses) / sizeof(aura::Boss));

struct Snapshot {
	bool valid = false;  // false: no bound character or a failed read; every option stays disabled
	persistence::AuraChoice aura;
	persistence::PortalChoice portal;
};

struct RowView {
	char current[48] = "";
	char note[112] = "";
	bool enabled[4] = {};
	int selected = -1;
};

template <size_t N, class Allows>
auto Row(const Option (&options)[N], int selected, Allows allows) noexcept -> RowView {
	RowView view;
	const char* name = "unknown";
	for (size_t i = 0; i < N; ++i) {
		view.enabled[i] = allows(options[i].choice);
		if (options[i].choice == selected) {
			view.selected = static_cast<int>(i);
			name = options[i].label;
		}
	}
	std::snprintf(view.current, sizeof(view.current), "Current: %s", name);
	return view;
}

inline auto PortalView(const Snapshot& s) noexcept -> RowView {
	if (!s.valid) return {"Current: unavailable", "Enter a game with a saved character to choose."};
	auto view = Row(PortalOptions, s.portal.selected, [&](int c) { return s.portal.Allows(c); });
	if (!s.portal.unlocked) std::snprintf(view.note, sizeof(view.note), "Angelic: locked until 1,000,000 account monster kills.");
	return view;
}

inline auto BacklightView(const Snapshot& s) noexcept -> RowView {
	if (!s.valid) return {"Current: unavailable", "Enter a game with a saved character to choose."};
	auto view = Row(BacklightOptions, s.aura.selected, [&](int c) { return s.aura.Allows(c); });
	size_t used = 0;
	for (size_t i = 1; i < std::size(BacklightOptions); ++i) {
		if (view.enabled[i]) continue;
		const int n = std::snprintf(view.note + used, sizeof(view.note) - used, "%s%s", used ? ", " : "Locked: ",
		                            BacklightOptions[i].label);
		if (n > 0) used = (std::min)(sizeof(view.note) - 1, used + static_cast<size_t>(n));
	}
	if (used) std::snprintf(view.note + used, sizeof(view.note) - used, ". Defeat the boss solo on Tier 2.");
	return view;
}

}  // namespace pd2::cosmetics
