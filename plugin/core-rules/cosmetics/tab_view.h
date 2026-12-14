// What the inventory Cosmetics picker shows for one stored portal and aura choice. Pure, so a host check covers it.
#pragma once

#include "cosmetic_aura.h"
#include "player_store.h"

#include <cstdio>
#include <iterator>

namespace pd2::cosmetics {

struct Option {
	const char* verb;  // the chat command that owns the choice
	const char* arg;
	const char* name;
	const char* icon;         // an existing HD UI sprite, without .sprite
	const char* requirement;  // the existing unlock rule; empty for Default
	int choice;
};

inline constexpr Option PortalOptions[] = {
    {"portal", "default", "Default", "items\\misc\\scroll\\town_portal_scroll", "", 0},
    {"portal", "angelic", "Angelic", "items\\misc\\pd2\\scarab", "Requires 1,000,000 account monster kills",
     persistence::PortalChoice::Angelic},
};
inline constexpr Option BacklightOptions[] = {
    {"aura", "default", "Default", "items\\misc\\pd2\\invcrfu", "", 0},
    {"aura", "dclone", "Diablo Clone", "items\\misc\\pd2\\invdiabsoul", "Requires a solo Tier 2 Diablo Clone kill",
     aura::Bosses[0].choice},
    {"aura", "rathma", "Rathma", "items\\misc\\pd2\\invrathmatpbk", "Requires a solo Tier 2 Rathma kill",
     aura::Bosses[1].choice},
    {"aura", "lucion", "Lucion", "items\\misc\\pd2\\invlucb", "Requires a solo Tier 2 Lucion kill",
     aura::Bosses[2].choice},
};
static_assert(std::size(BacklightOptions) == 1 + std::size(aura::Bosses));

struct Category {
	const char* name;
	const Option* options;
	size_t count;
};
inline constexpr Category Categories[] = {
    {"Town Portal", PortalOptions, std::size(PortalOptions)},
    {"Backlight", BacklightOptions, std::size(BacklightOptions)},
};

struct Snapshot {
	bool valid = false;  // false: no bound character or a failed read; nothing can be equipped
	persistence::AuraChoice aura;
	persistence::PortalChoice portal;
};

inline auto Selected(const Snapshot& s, size_t category) noexcept -> int {
	return category == 0 ? s.portal.selected : s.aura.selected;
}

inline auto Allows(const Snapshot& s, size_t category, int choice) noexcept -> bool {
	return s.valid && (category == 0 ? s.portal.Allows(choice) : s.aura.Allows(choice));
}

// The collapsed box: the equipped option's icon, its names on hover.
struct BoxView {
	const char* icon = "";
	char tooltip[64] = "";
};

inline auto Box(const Snapshot& s, size_t category) noexcept -> BoxView {
	const auto& c = Categories[category];
	BoxView view;
	for (size_t i = 0; s.valid && i < c.count; ++i) {
		if (c.options[i].choice != Selected(s, category)) continue;
		view.icon = c.options[i].icon;
		std::snprintf(view.tooltip, sizeof(view.tooltip), "%s: %s", c.name, c.options[i].name);
	}
	if (!*view.icon) std::snprintf(view.tooltip, sizeof(view.tooltip), "%s", c.name);
	return view;
}

// One picker cell. A locked option is inspectable (its tooltip names the rule) but never equippable.
struct CellView {
	bool shown = false;
	const char* icon = "";
	bool unlocked = false;
	bool equipped = false;
	char tooltip[96] = "";
};

inline constexpr size_t PageSize = 8;  // one row of cells; Prev and Next show past that

inline auto Pages(size_t category) noexcept -> size_t {
	return (Categories[category].count + PageSize - 1) / PageSize;
}

inline auto Cell(const Snapshot& s, size_t category, size_t page, size_t slot) noexcept -> CellView {
	const auto& c = Categories[category];
	const size_t index = page * PageSize + slot;
	CellView view;
	if (slot >= PageSize || index >= c.count) return view;
	const auto& o = c.options[index];
	view.shown = true;
	view.icon = o.icon;
	view.unlocked = Allows(s, category, o.choice);
	view.equipped = s.valid && o.choice == Selected(s, category);
	if (view.unlocked || !s.valid || !*o.requirement) std::snprintf(view.tooltip, sizeof(view.tooltip), "%s", o.name);
	else std::snprintf(view.tooltip, sizeof(view.tooltip), "%s\n%s", o.name, o.requirement);
	return view;
}

}  // namespace pd2::cosmetics
