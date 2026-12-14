// What the inventory Cosmetics picker shows: the options of data/global/excel/d2rloader/core-rules/cosmetics.txt (one
// row per option, in table order), the stored portal and aura choice, and where each picker tile sits. Pure, so a
// host check covers it.
#pragma once

#include "player_store.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

namespace pd2::cosmetics {

// One table row, as the loader's custom table copies it (Ascii cells end in NUL).
struct Row {
	char category[16];     // "portal" or "aura": the chat command and the stored choice it sets
	char command[16];      // the command's argument
	uint32_t choice;       // the stored value; a value the store never allows stays locked
	char name[40];
	char note[64];         // what the preview cannot say; usually empty
	char requirement[64];  // the unlock rule, shown while locked
	char preview[40];      // cosmetics_preview_<preview>, from tools/cosmetics_art.py
};

struct Category {
	const char* key;
	const char* name;
};
inline constexpr Category Categories[] = {{"portal", "Town Portal"}, {"aura", "Backlight"}};

struct Snapshot {
	bool valid = false;  // false: no bound character or a failed read; nothing can be equipped
	persistence::AuraChoice aura;
	persistence::PortalChoice portal;
};

inline auto InCategory(const Row& r, size_t category) noexcept -> bool {
	return std::strcmp(r.category, Categories[category].key) == 0;
}

// The category's index-th option, or null past its last.
inline auto Option(std::span<const Row> rows, size_t category, size_t index) noexcept -> const Row* {
	for (const auto& r : rows)
		if (InCategory(r, category) && index-- == 0) return &r;
	return nullptr;
}

inline auto Count(std::span<const Row> rows, size_t category) noexcept -> size_t {
	size_t n = 0;
	for (const auto& r : rows) n += InCategory(r, category);
	return n;
}

inline auto Selected(const Snapshot& s, size_t category) noexcept -> int {
	return category == 0 ? s.portal.selected : s.aura.selected;
}

inline auto Allows(const Snapshot& s, size_t category, uint32_t choice) noexcept -> bool {
	const int c = choice > 0xffff ? -1 : static_cast<int>(choice);
	return s.valid && (category == 0 ? s.portal.Allows(c) : s.aura.Allows(c));
}

inline void Preview(char* out, size_t size, const Row& r, bool locked) noexcept {
	std::snprintf(out, size, "PANEL\\pd2r\\cosmetics_preview_%s%s", r.preview, locked ? "_locked" : "");
}

// A stationary category tile: the equipped option's preview and names. Unread or unknown, Default's (the category's
// first row) preview and the category name only.
struct BoxView {
	char art[72] = "";
	char tooltip[96] = "";
	bool known = false;
};

inline auto Box(std::span<const Row> rows, const Snapshot& s, size_t category) noexcept -> BoxView {
	BoxView view;
	const Row* shown = nullptr;
	for (size_t i = 0; const Row* r = Option(rows, category, i); ++i)
		if (s.valid && static_cast<int>(r->choice) == Selected(s, category)) shown = r;
	view.known = shown != nullptr;
	if (const Row* art = shown ? shown : Option(rows, category, 0)) Preview(view.art, sizeof(view.art), *art, false);
	if (shown) std::snprintf(view.tooltip, sizeof(view.tooltip), "%s: %s", Categories[category].name, shown->name);
	else std::snprintf(view.tooltip, sizeof(view.tooltip), "%s", Categories[category].name);
	return view;
}

// One picker tile. A locked option is inspectable (grey, its tooltip names the rule) but never equippable.
struct CellView {
	bool shown = false;
	char art[72] = "";
	bool unlocked = false;
	bool equipped = false;
	char tooltip[200] = "";
};

inline auto Cell(std::span<const Row> rows, const Snapshot& s, size_t category, size_t index) noexcept -> CellView {
	CellView view;
	const Row* o = Option(rows, category, index);
	if (!o) return view;
	view.shown = true;
	view.unlocked = Allows(s, category, o->choice);
	view.equipped = s.valid && static_cast<int>(o->choice) == Selected(s, category);
	const bool locked = s.valid && !view.unlocked;
	Preview(view.art, sizeof(view.art), *o, locked);
	std::snprintf(view.tooltip, sizeof(view.tooltip), "%s%s%s%s%s", o->name, *o->note ? "\n" : "", o->note,
	              locked && *o->requirement ? "\n" : "", locked ? o->requirement : "");
	return view;
}

// The picker grid inside its scroll view, in layout units. One row that fits is centred; more fill whole rows from
// the left of a centred block, and the view scrolls over them.
struct Grid {
	int columns, tileWidth, tileHeight, gap, viewWidth;
	auto Step() const noexcept -> int { return tileWidth + gap; }
	auto Rows(size_t n) const noexcept -> int { return static_cast<int>((n + columns - 1) / columns); }
	auto ContentHeight(size_t n) const noexcept -> int { return n ? Rows(n) * (tileHeight + gap) - gap : 0; }
	auto X(size_t n, size_t i) const noexcept -> int {
		const int across = static_cast<int>(n < static_cast<size_t>(columns) ? n : columns);
		return (viewWidth - (across * Step() - gap)) / 2 + static_cast<int>(i % columns) * Step();
	}
	auto Y(size_t i) const noexcept -> int { return static_cast<int>(i / columns) * (tileHeight + gap); }
};

}  // namespace pd2::cosmetics
