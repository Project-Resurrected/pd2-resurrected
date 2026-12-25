// What the inventory Cosmetics picker shows: the options of data/global/excel/d2rloader/core-rules/cosmetics.txt (one
// row per option, in table order), the stored portal and aura choice, and where each picker tile sits. Pure, so a
// host check covers it.
#pragma once

#include "chronicle.h"
#include "player_store.h"
#include "../alpha/challenge_facts.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

namespace pd2::cosmetics {

// One table row, as the loader's custom table copies it (Ascii cells end in NUL).
struct Row {
	char category[16];     // "portal", "aura", "footsteps" or "back": the stored choice it sets
	uint32_t choice;       // the stored value; a value the store never allows stays locked
	char name[40];
	char note[64];         // what the preview cannot say; usually empty
	char requirement[64];  // the unlock rule, shown while locked
	char preview[40];      // cosmetics_preview_<preview>, from tools/cosmetics_art.py
	char milestone[44];    // Season Challenges (#3510): the catalog milestone id that unlocks it; empty for the rest
};

struct Category {
	const char* key;
	const char* name;
};
// In Cosmetic's order (chat_commands.h).
inline constexpr Category Categories[] = {{"portal", "Town Portal"}, {"aura", "Backlight"}, {"footsteps", "Footsteps"}, {"back", "Back"}};

struct Snapshot {
	bool valid = false;  // false: no bound character or a failed read; nothing can be equipped
	persistence::AuraChoice aura;
	persistence::PortalChoice portal;
	persistence::FootstepsChoice footsteps;
	persistence::BackChoice back;
	chronicle::Progress progress;  // the UI thread's read of the local player: level and Chronicle completion
	char classLetter = 0;
	bool alpha = false;
};

inline auto InCategory(const Row& r, size_t category) noexcept -> bool {
	return std::strcmp(r.category, Categories[category].key) == 0;
}

// A milestone may share a stored choice with an ordinary option. Only the milestone row is preview-only.
inline auto PreviewOnly(const Snapshot& s, const Row& row) noexcept -> bool {
	return *row.milestone && !s.alpha;
}

// The store choices the confirmed milestones grant (persistence::ChallengeGrants): a reward row whose milestone the
// track lists as unlocked grants its choice when it is one the store can grant (a boss backlight or a portal).
// Any other choice is a placeholder and stays locked whatever the track says, so the owner's rewards drop in as rows.
inline auto Grants(std::span<const Row> rows, const alpha::Milestones& unlocked) noexcept -> uint32_t {
	uint32_t grants = 0;
	for (const auto& r : rows) {
		if (!*r.milestone || !unlocked.contains(std::string_view(r.milestone))) continue;
		if (InCategory(r, 1) && r.choice < 32) grants |= (1u << r.choice) & persistence::AuraGrants;
		else if (InCategory(r, 0) && r.choice == persistence::PortalChoice::Invader) grants |= persistence::InvaderGrant;
	}
	return grants;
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
	return category == 0 ? s.portal.selected : category == 1 ? s.aura.selected : category == 2 ? s.footsteps.selected
	                                                                          : s.back.selected;
}

inline auto Equipped(const Snapshot& s, size_t category, const Row& row) noexcept -> bool {
	return s.valid && !PreviewOnly(s, row) && static_cast<int>(row.choice) == Selected(s, category);
}

// Chronicle options need the category complete (D2R's server checks it again), the level 99 aura level 99; the store
// knows the rest. Follow is no option: the Chronicle sync resolves it.
inline auto Allows(const Snapshot& s, size_t category, const Row& row) noexcept -> bool {
	if (PreviewOnly(s, row)) return false;
	const auto choice = row.choice;
	using persistence::AuraChoice, persistence::PortalChoice;
	const int c = choice > 0xffff ? -1 : static_cast<int>(choice);
	if (!s.valid) return false;
	if (category == 0) return c == PortalChoice::Chronicle ? s.progress.portal : c != PortalChoice::Follow && s.portal.Allows(c);
	if (category == 2) return c == persistence::FootstepsChoice::Chronicle ? s.progress.footsteps : s.footsteps.Allows(c);
	if (category == 3) return s.back.Allows(c);
	if (c == AuraChoice::Chronicle) return s.progress.backlight;
	return c == AuraChoice::MaxLevel ? s.progress.level >= 99 : s.aura.Allows(c);
}

// A chronicle_<name> preview is D2R's own reward animation (PANEL\Chronicle\RewardAnims), its grey still ours; a
// name ending in _ takes the player's class letter, as the stock Chronicle panel does.
inline void Preview(char* out, size_t size, const Row& r, bool locked, char classLetter = 'a') noexcept {
	char name[sizeof(r.preview) + 1];
	const size_t n = std::strlen(r.preview);
	std::snprintf(name, sizeof(name), "%s%c", r.preview, n && r.preview[n - 1] == '_' ? (classLetter ? classLetter : 'a') : '\0');
	if (std::strncmp(name, "chronicle_", 10) == 0 && !locked)
		std::snprintf(out, size, "PANEL\\Chronicle\\RewardAnims\\ChronicleReward_%s", name + 10);
	else
		std::snprintf(out, size, "PANEL\\pd2r\\cosmetics_preview_%s%s", name, locked ? "_locked" : "");
}

// A stationary category tile: the equipped option's preview and names. Unread or unknown, the category's first row's
// preview (Default, None) and the category name only.
struct BoxView {
	char art[72] = "";
	char tooltip[96] = "";
	bool known = false;
};

inline auto Box(std::span<const Row> rows, const Snapshot& s, size_t category) noexcept -> BoxView {
	BoxView view;
	const Row* shown = nullptr;
	for (size_t i = 0; const Row* r = Option(rows, category, i); ++i)
		if (Equipped(s, category, *r)) shown = r;
	view.known = shown != nullptr;
	if (const Row* art = shown ? shown : Option(rows, category, 0)) Preview(view.art, sizeof(view.art), *art, false, s.classLetter);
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
	const char* note = "";
	char tooltip[200] = "";
};

inline auto Cell(std::span<const Row> rows, const Snapshot& s, size_t category, size_t index) noexcept -> CellView {
	CellView view;
	const Row* o = Option(rows, category, index);
	if (!o) return view;
	view.shown = true;
	view.unlocked = Allows(s, category, *o);
	view.equipped = Equipped(s, category, *o);
	const bool locked = PreviewOnly(s, *o) || (s.valid && !view.unlocked);
	Preview(view.art, sizeof(view.art), *o, locked, s.classLetter);
	view.note = PreviewOnly(s, *o) ? "Alpha League only" : o->note;
	std::snprintf(view.tooltip, sizeof(view.tooltip), "%s%s%s%s%s", o->name, *view.note ? "\n" : "", view.note,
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

// What a panel last drew. D2R builds a panel's widgets again for each game, at their layout defaults (cards, labels and
// checks shown), and a widget handle is a path that outlives that, so a panel draws whole on each opening, else only on
// a change of what it shows. Returns true when the panel must be drawn now.
struct DrawCache {
	uint64_t key = ~0ull;
	bool shown = false;
	auto Update(bool visible, uint64_t next) noexcept -> bool {
		const bool opened = visible && !shown;
		shown = visible;
		if (!opened && next == key) return false;
		key = next;
		return true;
	}
};

}  // namespace pd2::cosmetics
