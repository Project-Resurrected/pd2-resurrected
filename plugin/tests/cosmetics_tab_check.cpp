// The inventory Cosmetics picker view (core-rules/cosmetics/tab_view.h) over rows like the options table's: a locked
// tile shows the grey still and names its unlock rule; Default is always equippable; a missing read equips nothing; an
// unknown choice stays locked; the grid centres one short row and fills longer ones row by row.
#include "cosmetics/tab_view.h"

#include <string_view>
#include <vector>

namespace {
using pd2::cosmetics::Row;
auto R(const char* cat, const char* cmd, uint32_t choice, const char* name, const char* req, const char* preview,
       const char* note = "") -> Row {
	Row r {};
	std::snprintf(r.category, sizeof r.category, "%s", cat);
	std::snprintf(r.command, sizeof r.command, "%s", cmd);
	r.choice = choice;
	std::snprintf(r.name, sizeof r.name, "%s", name);
	std::snprintf(r.note, sizeof r.note, "%s", note);
	std::snprintf(r.requirement, sizeof r.requirement, "%s", req);
	std::snprintf(r.preview, sizeof r.preview, "%s", preview);
	return r;
}
}  // namespace

int main() {
	using namespace pd2::cosmetics;
	using pd2::persistence::AuraChoice;
	using pd2::persistence::PortalChoice;
	const std::vector<Row> rows = {
	    R("portal", "default", 0, "Default", "", "portal_default"),
	    R("portal", "angelic", 2, "Angelic", "Requires 1,000,000 account monster kills", "portal_angelic"),
	    R("aura", "default", 0, "Default", "", "aura_default", "The level 99 aura; none below level 99"),
	    R("aura", "dclone", 4, "Diablo Clone", "Requires a solo Tier 2 Diablo Clone kill", "aura_dclone"),
	    R("aura", "rathma", 6, "Rathma", "Requires a solo Tier 2 Rathma kill", "aura_rathma"),
	    R("aura", "lucion", 8, "Lucion", "Requires a solo Tier 2 Lucion kill", "aura_lucion"),
	    R("aura", "fixture", 999, "Fixture", "Test only", "aura_dclone"),
	};
	if (Count(rows, 0) != 2 || Count(rows, 1) != 5 || Option(rows, 1, 5) != nullptr) return 1;
	const auto fresh = Snapshot {true, AuraChoice {0, 0}, PortalChoice {0, false, false}};
	auto angelic = Cell(rows, fresh, 0, 1);
	if (!angelic.shown || angelic.unlocked || angelic.equipped) return 2;
	if (std::string_view(angelic.tooltip) != "Angelic\nRequires 1,000,000 account monster kills") return 3;
	if (std::string_view(angelic.art) != "PANEL\\pd2r\\cosmetics_preview_portal_angelic_locked") return 4;
	auto def = Cell(rows, fresh, 1, 0);
	if (!def.unlocked || !def.equipped || std::string_view(def.tooltip) != "Default\nThe level 99 aura; none below level 99")
		return 5;
	auto box = Box(rows, fresh, 0);
	if (std::string_view(box.art) != "PANEL\\pd2r\\cosmetics_preview_portal_default" ||
	    std::string_view(box.tooltip) != "Town Portal: Default" || !box.known)
		return 6;

	const auto earned = Snapshot {true, AuraChoice {6, (1 << 4) | (1 << 6) | (1 << 8)}, PortalChoice {2, true, true}};
	angelic = Cell(rows, earned, 0, 1);
	if (!angelic.unlocked || !angelic.equipped || std::string_view(angelic.art) != "PANEL\\pd2r\\cosmetics_preview_portal_angelic")
		return 7;
	if (!Cell(rows, earned, 1, 2).equipped || Cell(rows, earned, 1, 0).equipped) return 8;
	box = Box(rows, earned, 1);
	if (std::string_view(box.art) != "PANEL\\pd2r\\cosmetics_preview_aura_rathma" || std::string_view(box.tooltip) != "Backlight: Rathma")
		return 9;
	// a choice the store never allows stays locked, however many unlock bits are set
	const auto fixture = Cell(rows, earned, 1, 4);
	if (!fixture.shown || fixture.unlocked || std::string_view(fixture.tooltip) != "Fixture\nTest only") return 10;

	for (size_t c = 0; c < std::size(Categories); ++c) {
		if (Box(rows, {}, c).known) return 11;
		for (size_t i = 0; i < Count(rows, c); ++i)
			if (const auto cell = Cell(rows, {}, c, i); cell.unlocked || cell.equipped) return 12;
	}
	const auto odd = Snapshot {true, AuraChoice {5, 0}, {}};
	if (Box(rows, odd, 1).known || std::string_view(Box(rows, odd, 1).tooltip) != "Backlight") return 13;

	// 3 across, 165 wide with 18 between, in a 546 wide view
	constexpr Grid g {.columns = 3, .tileWidth = 165, .tileHeight = 232, .gap = 18, .viewWidth = 546};
	if (g.X(2, 0) != (546 - 348) / 2 || g.X(2, 1) != g.X(2, 0) + 183) return 14;  // two options: one centred pair
	if (g.X(14, 0) != 7 || g.X(14, 3) != 7 || g.X(14, 13) != 190 || g.Y(13) != 1000) return 15;
	if (g.ContentHeight(14) != 5 * 250 - 18 || g.ContentHeight(0) != 0 || g.Rows(12) != 4) return 16;
	return 0;
}
