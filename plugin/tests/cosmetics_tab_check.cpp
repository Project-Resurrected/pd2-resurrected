// The inventory Cosmetics picker view (core-rules/cosmetics/tab_view.h) over the shipped options' rows, and the
// Chronicle sync (core-rules/cosmetics/chronicle.h): None is always equippable and never locked; a character with no
// unlocks has nothing equipped but None, and the level 99 aura is earned by level only; D2R's own Chronicle options
// need their category complete and show the stock animation for the player's class; a missing read equips nothing; an
// unknown choice stays locked; the grid centres one short row and fills longer ones row by row. The sync follows the
// bound character, takes changes made in the stock Chronicle panel, and never asks for a state the host owns. A panel
// draws whole on each opening, so a game's rebuilt panel never keeps its layout defaults (#3439).
#include "cosmetics/tab_view.h"

#include <string_view>
#include <vector>

namespace {
using pd2::cosmetics::Row;
auto R(const char* cat, uint32_t choice, const char* name, const char* req, const char* preview, const char* note = "",
       const char* milestone = "") -> Row {
	Row r {};
	std::snprintf(r.category, sizeof r.category, "%s", cat);
	r.choice = choice;
	std::snprintf(r.name, sizeof r.name, "%s", name);
	std::snprintf(r.note, sizeof r.note, "%s", note);
	std::snprintf(r.requirement, sizeof r.requirement, "%s", req);
	std::snprintf(r.preview, sizeof r.preview, "%s", preview);
	std::snprintf(r.milestone, sizeof r.milestone, "%s", milestone);
	return r;
}

auto ChronicleSync() -> int {
	using namespace pd2::chronicle;
	Mirror m;
	// A character never chosen takes what the profile shows now, once, then waits for the save to load.
	Input in {.choice = 1, .stored = false, .native = 2, .off = 1, .unlocked = true, .setting = 1};
	if (Decide(m, in, 0).adopt != 2 || Decide(m, in, 100).adopt != -1) return 101;
	in.choice = 2;
	in.stored = true;
	auto step = Decide(m, in, 200);  // loaded: the setting already matches, the state is asked for
	if (step.adopt != -1 || step.setting != -1 || step.send != 1) return 102;
	if (Decide(m, in, 300).send != -1) return 103;  // no resend before ResendMs
	in.stateOn = true;
	if (const auto s = Decide(m, in, 5000); s.send != -1 || s.setting != -1) return 104;
	// The player picks a PD2R backlight: the profile turns the Chronicle reward off and the state is removed.
	in.choice = 6;
	step = Decide(m, in, 6000);
	if (step.setting != 0 || step.send != 0) return 105;
	in.setting = 0;
	in.stateOn = false;
	if (const auto s = Decide(m, in, 9000); s.setting != -1 || s.send != -1 || s.adopt != -1) return 106;
	// The setting is ticked outside the tab (the stock panel): the stored choice wins, nothing is adopted.
	in.setting = 1;
	in.stateOn = true;
	if (const auto s = Decide(m, in, 10000); s.adopt != -1 || s.setting != 0 || s.send != 0) return 107;
	in.setting = 0;
	in.stateOn = false;
	if (const auto s = Decide(m, in, 12500); s.send != -1 || s.setting != -1 || s.adopt != -1) return 108;
	in.choice = 2;
	if (const auto s = Decide(m, in, 13000); s.setting != 1 || s.send != 1 || s.adopt != -1) return 109;
	// None: the setting and the state go off. Nothing here writes an unlock.
	in.setting = 1;
	in.stateOn = true;
	in.choice = 1;
	if (const auto s = Decide(m, in, 16000); s.setting != 0 || s.send != 0) return 110;
	// Locked: nothing is ever asked for, whatever the choice.
	Mirror locked;
	Input l {.choice = 2, .stored = true, .native = 2, .off = 1, .unlocked = false, .setting = 0};
	if (const auto s = Decide(locked, l, 0); s.send != -1 || s.setting != -1) return 111;
	// Black Invader: the host owns the portal state, so the client never removes it.
	Mirror portal;
	Input p {.choice = 4, .stored = true, .native = 1, .off = 3, .hostOwned = true, .unlocked = true, .setting = 0, .stateOn = true};
	if (const auto s = Decide(portal, p, 0); s.send != -1 || s.setting != -1) return 112;
	// A refused first save: the stored choice wins once the wait ends.
	Mirror refused;
	Input r {.choice = 1, .stored = false, .native = 2, .off = 1, .unlocked = true, .setting = 1};
	if (Decide(refused, r, 0).adopt != 2) return 113;
	r.stored = true;  // the save of 2 was refused: 1 is stored
	if (Decide(refused, r, 100).setting != -1) return 114;  // still waiting for the adopted choice
	if (Decide(refused, r, 100 + RetryMs).setting != 0) return 115;
	return 0;
}
// Season Challenges rewards (#3510): Standard previews are locked; a confirmed milestone grants its row's choice through
// the store's unlock (persistence::ChallengeGrants); a placeholder stays locked even when unlocked; any number of
// milestones and any ids work, so the owner's picks drop in as table rows.
auto ChallengeRewards() -> int {
	using namespace pd2::cosmetics;
	using namespace pd2::persistence;
	std::vector<Row> rows = {
	    R("portal", 3, "Default", "", "portal_default"),
	    R("portal", 1, "Chronicle Portal", "Chronicle: create all possible runewords", "portal_chronicle"),
	    R("aura", 1, "None", "", "none", "No backlight"),
	    R("aura", 6, "Rathma", "Requires a solo Tier 2 Rathma kill", "aura_rathma"),
	    R("aura", 6, "Season Reward 3", "Milestone 3", "aura_rathma", "", "milestone-3"),
	    R("aura", 65535, "Season Reward 6", "Milestone 6: reward not chosen yet", "milestone", "", "milestone-6"),
	    R("aura", 8, "Season Reward 9", "Milestone 9", "aura_lucion", "", "milestone-9"),
	    R("aura", 4, "Season Reward 12", "Milestone 12", "aura_dclone", "", "milestone-12"),
	    R("portal", 2, "Season Reward 15", "Milestone 15", "portal_angelic", "", "first-clear"),  // the retired Angelic (#3537)
	    R("footsteps", 1, "None", "", "none", "No footsteps"),
	};
	// Even when ordinary options with the same choices are owned and worn, reward rows stay locked.
	Snapshot standard {true, AuraChoice {6, static_cast<int>(AuraGrants), true}, PortalChoice {PortalChoice::Chronicle}, {}};
	if (Count(rows, 1) != 6 || !Cell(rows, standard, 1, 1).equipped || !Cell(rows, standard, 0, 1).equipped ||
	    std::string_view(Box(rows, standard, 1).tooltip) != "Backlight: Rathma") return 201;
	for (size_t category : {0, 1}) {
		for (size_t i = 2; i < Count(rows, category); ++i) {
			const auto cell = Cell(rows, standard, category, i);
			if (!cell.shown || cell.unlocked || cell.equipped || Allows(standard, category, *Option(rows, category, i)) ||
			    std::string_view(cell.note) != "Alpha League only") return 202;
		}
	}
	const auto& alpha = rows;
	const Row capstone[] = {R("portal", 4, "Black Invader Portal", "Complete all six Season Challenges", "portal_invader", "", "milestone-6")};
	if (Grants(capstone, {}) || Grants(capstone, {"milestone-3"}) || Grants(capstone, {"milestone-6"}) != InvaderGrant) return 208;
	Snapshot candidate {true, {}, PortalChoice {}, {}};
	if (Cell(capstone, candidate, 0, 0).unlocked) return 209;
	candidate.portal.invader = true;
	const auto preview = Cell(capstone, candidate, 0, 0);
	if (!preview.shown || preview.unlocked || Allows(candidate, 0, capstone[0]) ||
	    std::string_view(preview.art) != "PANEL\\pd2r\\cosmetics_preview_portal_invader_locked" ||
	    std::string_view(preview.tooltip) != "Black Invader Portal\nAlpha League only\nComplete all six Season Challenges") return 211;
	candidate.alpha = true;
	if (!Cell(capstone, candidate, 0, 0).unlocked || candidate.portal.Allows(PortalChoice::Retired)) return 210;
	// #3541: Archangel's Wake is an account look, in either mode: locked until owned, never a grant, equipped as stored
	const Row wake[] = {R("portal", 5, "Archangel's Wake", "Account appearance reward", "portal_wake")};
	Snapshot looks {true, {}, PortalChoice {}, {}};
	if (Grants(wake, {"milestone-6"}) || Cell(wake, looks, 0, 0).unlocked || Allows(looks, 0, wake[0])) return 212;
	// a milestone on such a row unlocks none of the account looks (#3602)
	const Row reserved[] = {R("portal", PortalChoice::Wake, "x", "", "x", "", "milestone-6"), R("footsteps", FootstepsChoice::Genesis, "x", "", "x", "", "milestone-6"),
	                        R("footsteps", FootstepsChoice::Angelic, "x", "", "x", "", "milestone-6"), R("back", BackChoice::Wings, "x", "", "x", "", "milestone-6")};
	looks.alpha = true;
	if (Grants(reserved, {"milestone-6"}) || Allows(looks, 0, reserved[0]) || Allows(looks, 2, reserved[1]) || Allows(looks, 2, reserved[2]) ||
	    Allows(looks, 3, reserved[3])) return 215;
	looks.alpha = false;
	looks.portal = {PortalChoice::Wake, false, true};
	if (!Cell(wake, looks, 0, 0).unlocked || !Cell(wake, looks, 0, 0).equipped || !Allows(looks, 0, wake[0])) return 213;
	// as with Black Invader, the host owns the Wake's state, so the client never asks for or removes it
	pd2::chronicle::Mirror wakeMirror;
	pd2::chronicle::Input w {.choice = 5, .stored = true, .native = 1, .off = 3, .hostOwned = true, .unlocked = true, .setting = 0, .stateOn = true};
	if (const auto s = pd2::chronicle::Decide(wakeMirror, w, 0); s.send != -1 || s.setting != -1) return 214;
	if (Grants(alpha, {}) != 0) return 203;
	// Confirmed milestone-3, milestone-6 (a placeholder) and first-clear (the retired Angelic: no grant); -9 and -12 locked.
	const uint32_t grants = Grants(alpha, {"milestone-3", "milestone-6", "first-clear"});
	if (grants != (1u << 6)) return 204;
	// The store folds the grants into its unlocks (player_store.cpp), so the picker and the write agree.
	Snapshot s {true, AuraChoice {AuraChoice::None, static_cast<int>(grants & AuraGrants), true},
	            PortalChoice {PortalChoice::Blue}, {}};
	s.alpha = true;
	if (!Cell(alpha, s, 1, 2).unlocked || Cell(alpha, s, 1, 3).unlocked || Cell(alpha, s, 1, 4).unlocked ||
	    Cell(alpha, s, 1, 5).unlocked || Cell(alpha, s, 0, 2).unlocked) return 205;
	if (std::string_view(Cell(alpha, s, 1, 3).art) != "PANEL\\pd2r\\cosmetics_preview_milestone_locked" ||
	    std::string_view(Cell(alpha, s, 1, 3).tooltip) != "Season Reward 6\nMilestone 6: reward not chosen yet") return 206;
	// More milestones than the provisional four: each unlocked one grants.
	if (Grants(alpha, {"milestone-3", "milestone-9", "milestone-12"}) != AuraGrants) return 207;
	return 0;
}
}  // namespace

int main() {
	using namespace pd2::cosmetics;
	using pd2::persistence::AuraChoice;
	using pd2::persistence::PortalChoice;
	using pd2::persistence::FootstepsChoice;
	using pd2::persistence::BackChoice;
	const std::vector<Row> rows = {
	    R("portal", 3, "Default", "", "portal_default"),
	    R("portal", 1, "Chronicle Portal", "Chronicle: create all possible runewords", "portal_chronicle"),
	    R("aura", 1, "None", "", "none", "No backlight"),
	    R("aura", 2, "Chronicle Backlight", "Chronicle: identify all Unique items", "aura_chronicle"),
	    R("aura", 0, "Level 99", "Requires character level 99", "aura_default"),
	    R("aura", 4, "Diablo Clone", "Requires a solo Tier 2 Diablo Clone kill", "aura_dclone"),
	    R("aura", 6, "Rathma", "Requires a solo Tier 2 Rathma kill", "aura_rathma"),
	    R("aura", 8, "Lucion", "Requires a solo Tier 2 Lucion kill", "aura_lucion"),
	    R("aura", 999, "Unknown", "Never allowed", "aura_dclone"),
	    R("footsteps", 1, "None", "", "none", "No footsteps"),
	    R("footsteps", 2, "Chronicle Footsteps", "Chronicle: identify all Set items", "chronicle_footsteps_"),
	    R("footsteps", 3, "Genesis Footsteps", "Save a character in Genesis", "footsteps_silver"),
	    R("footsteps", 4, "Angelic Footprints", "Account appearance reward", "footsteps_angelic"),
	    R("back", 1, "None", "", "none", "No wings"),
	    R("back", 2, "Angelic Wings", "Account appearance reward", "back_wings"),
	};
	if (Count(rows, 0) != 2 || Count(rows, 1) != 7 || Count(rows, 2) != 4 || Count(rows, 3) != 2 || Option(rows, 1, 7) != nullptr) return 1;
	// No unlocks, level 99, a character never chosen: None is equipped; only the level-earned aura is open.
	Snapshot bare {true, AuraChoice {}, PortalChoice {}, FootstepsChoice {}, BackChoice {}, {true, 99, false, false}, 'p'};
	const auto none = Cell(rows, bare, 1, 0);
	if (!none.unlocked || !none.equipped || std::string_view(none.tooltip) != "None\nNo backlight" ||
	    std::string_view(none.art) != "PANEL\\pd2r\\cosmetics_preview_none") return 2;
	for (size_t i = 1; i < 6; ++i)
		if (Cell(rows, bare, 1, i).equipped || Cell(rows, bare, 1, i).unlocked != (i == 2)) return 3;
	const auto chronicle = Cell(rows, bare, 1, 1);
	if (std::string_view(chronicle.art) != "PANEL\\pd2r\\cosmetics_preview_aura_chronicle_locked" ||
	    std::string_view(chronicle.tooltip) != "Chronicle Backlight\nChronicle: identify all Unique items") return 4;
	if (!Box(rows, bare, 1).known || std::string_view(Box(rows, bare, 1).tooltip) != "Backlight: None") return 5;
	if (Box(rows, bare, 0).known || std::string_view(Box(rows, bare, 0).art) != "PANEL\\pd2r\\cosmetics_preview_portal_default")
		return 6;  // Follow: unresolved until the Chronicle sync records Chronicle or Default
	// Level 99 is earned by level, Chronicle options by Chronicle completion.
	bare.progress.level = 98;
	if (Cell(rows, bare, 1, 2).unlocked) return 7;
	bare.progress = {true, 99, true, true};
	if (!Cell(rows, bare, 1, 2).unlocked || !Cell(rows, bare, 1, 1).unlocked || !Cell(rows, bare, 0, 1).unlocked) return 8;
	// the backlight and portal show their effect alone, as the other options do
	if (std::string_view(Cell(rows, bare, 1, 1).art) != "PANEL\\pd2r\\cosmetics_preview_aura_chronicle" ||
	    std::string_view(Cell(rows, bare, 0, 1).art) != "PANEL\\pd2r\\cosmetics_preview_portal_chronicle") return 9;
	if (Option(rows, 0, 2)) return 10;  // the retired Angelic Portal (#3537) is no option
	// Footsteps: None always, the Chronicle footsteps only with the Sets category complete, each class its own art.
	if (!Cell(rows, bare, 2, 0).equipped || Cell(rows, bare, 2, 1).unlocked ||
	    std::string_view(Cell(rows, bare, 2, 1).art) != "PANEL\\pd2r\\cosmetics_preview_chronicle_footsteps_p_locked" ||
	    std::string_view(Cell(rows, bare, 2, 1).tooltip) != "Chronicle Footsteps\nChronicle: identify all Set items" ||
	    std::string_view(Box(rows, bare, 2).tooltip) != "Footsteps: None") return 20;
	if (Cell(rows, bare, 2, 2).unlocked ||
	    std::string_view(Cell(rows, bare, 2, 2).tooltip) != "Genesis Footsteps\nSave a character in Genesis") return 22;
	bare.footsteps = {FootstepsChoice::Genesis, true, true};
	if (!Cell(rows, bare, 2, 2).unlocked || !Cell(rows, bare, 2, 2).equipped || Cell(rows, bare, 2, 1).unlocked ||
	    std::string_view(Box(rows, bare, 2).tooltip) != "Footsteps: Genesis Footsteps") return 23;
	if (Cell(rows, bare, 2, 3).unlocked) return 27;  // Genesis never opens Angelic
	bare.footsteps = {FootstepsChoice::Angelic, true, false, true};
	if (!Cell(rows, bare, 2, 3).unlocked || !Cell(rows, bare, 2, 3).equipped || Cell(rows, bare, 2, 2).unlocked ||
	    std::string_view(Cell(rows, bare, 2, 3).art) != "PANEL\\pd2r\\cosmetics_preview_footsteps_angelic" ||
	    std::string_view(Box(rows, bare, 2).tooltip) != "Footsteps: Angelic Footprints") return 28;
	bare.progress.footsteps = true;
	bare.footsteps = {FootstepsChoice::Chronicle, true};
	if (!Cell(rows, bare, 2, 1).unlocked || !Cell(rows, bare, 2, 1).equipped || Cell(rows, bare, 2, 0).equipped ||
	    std::string_view(Box(rows, bare, 2).art) != "PANEL\\Chronicle\\RewardAnims\\ChronicleReward_footsteps_p" ||
	    Cell(rows, bare, 1, 1).equipped) return 21;  // one category's choice never touches another's
	// Back (#3539): None by default; Wings only while the account owns angelic_wings, beside the chosen backlight
	if (!Cell(rows, bare, 3, 0).equipped || Cell(rows, bare, 3, 1).unlocked ||
	    std::string_view(Cell(rows, bare, 3, 1).art) != "PANEL\\pd2r\\cosmetics_preview_back_wings_locked" ||
	    std::string_view(Box(rows, bare, 3).tooltip) != "Back: None") return 29;
	bare.aura = AuraChoice {AuraChoice::Chronicle, 0, true};
	bare.back = {BackChoice::Wings, true};
	if (!Cell(rows, bare, 3, 1).unlocked || !Cell(rows, bare, 3, 1).equipped || !Cell(rows, bare, 1, 1).equipped ||
	    std::string_view(Box(rows, bare, 3).tooltip) != "Back: Angelic Wings" ||
	    std::string_view(Box(rows, bare, 1).tooltip) != "Backlight: Chronicle Backlight") return 30;
	bare.back.wings = false;  // lapsed: the stored choice reads None in the store, and Wings locks again here
	if (Cell(rows, bare, 3, 1).unlocked) return 31;

	const auto earned = Snapshot {true, AuraChoice {6, (1 << 4) | (1 << 6) | (1 << 8), true}, PortalChoice {PortalChoice::Invader, true}, {}};
	// an old table row for the retired Angelic Portal stays locked and unequipped, whatever else is unlocked
	const Row angelic[] = {R("portal", 2, "Angelic", "Requires 1,000,000 account monster kills", "portal_angelic")};
	if (Allows(earned, 0, angelic[0]) || Cell(angelic, earned, 0, 0).unlocked || Cell(angelic, earned, 0, 0).equipped) return 11;
	if (!Cell(rows, earned, 1, 4).equipped || Cell(rows, earned, 1, 0).equipped) return 12;
	if (std::string_view(Box(rows, earned, 1).tooltip) != "Backlight: Rathma") return 13;
	// a choice the store never allows stays locked, however many unlock bits are set
	if (const auto unknown = Cell(rows, earned, 1, 6); !unknown.shown || unknown.unlocked) return 14;

	for (size_t c = 0; c < std::size(Categories); ++c) {
		if (Box(rows, {}, c).known) return 15;
		for (size_t i = 0; i < Count(rows, c); ++i)
			if (const auto cell = Cell(rows, {}, c, i); cell.unlocked || cell.equipped) return 16;
	}

	// 3 across, 165 wide with 18 between, in a 546 wide view
	constexpr Grid g {.columns = 3, .tileWidth = 165, .tileHeight = 232, .gap = 18, .viewWidth = 546};
	if (g.X(2, 0) != (546 - 348) / 2 || g.X(2, 1) != g.X(2, 0) + 183) return 17;  // two options: one centred pair
	if (g.X(14, 0) != 7 || g.X(14, 3) != 7 || g.X(14, 13) != 190 || g.Y(13) != 1000) return 18;
	if (g.ContentHeight(7) != 3 * 250 - 18 || g.ContentHeight(0) != 0 || g.Rows(12) != 4) return 19;

	// #3439: game 1 draws on open and only on a change; game 2 rebuilds the panel at its defaults with the same key, so
	// the next opening draws it again, as does each one after it.
	pd2::cosmetics::DrawCache cache;
	if (!cache.Update(false, 7) || cache.Update(false, 7)) return 20;  // closed: draws once, then waits for a change
	if (!cache.Update(true, 7) || cache.Update(true, 7) || !cache.Update(true, 8)) return 21;  // game 1 opens
	if (cache.Update(false, 8) || cache.Update(false, 8)) return 22;  // closed between games, the view unchanged
	if (!cache.Update(true, 8) || cache.Update(true, 8)) return 23;   // game 2: the same view draws on opening
	if (cache.Update(false, 8) || !cache.Update(true, 8)) return 24;  // game 3 too
	if (const int r = ChallengeRewards()) return r;
	pd2::chronicle::Trail trail;
	if (trail.Step(1, 10, 10, 0) || !trail.Step(2, 10, 10, 1) || trail.Step(2, 11, 10, 100) ||
	    trail.Step(2, 10, 10, 260) || !trail.Step(3, 12, 10, 300) || trail.Step(7, 12, 10, 310) ||
	    !trail.Step(6, 13, 10, 400)) return 25;
	// A late join sees both wearers. Reordering and removing the first leaves the other timer intact.
	pd2::chronicle::Trails joined, remaining, rejoined;
	if (!joined.Sample({}, 7, 3, 10, 20, 100) || !joined.Sample({}, 9, 3, 20, 10, 100) ||
	    remaining.Sample(joined, 9, 3, 21, 10, 120) || remaining.count != 1 ||
	    !rejoined.Sample(remaining, 7, 3, 10, 20, 140) || !rejoined.Sample(remaining, 9, 3, 21, 10, 300)) return 26;
	// Only a print this client drew is stepped: not another unit, not a reused address or id, not an old entry.
	pd2::chronicle::Prints prints;
	const int units[2] {};
	prints.Add(&units[0], 5, 1000);
	if (!prints.Has(&units[0], 5, 1000) || !prints.Has(&units[0], 5, 3999) || prints.Has(&units[0], 5, 4000) ||
	    prints.Has(&units[1], 5, 1000) || prints.Has(&units[0], 6, 1000) || prints.Has(nullptr, 0, 0)) return 40;
	// 16 walkers, one print each per 160 ms: the first is still known through its whole life.
	uint32_t id = 6;
	for (uint64_t now = 1000; now < 4000; now += 160)
		for (int walker = now == 1000; walker < 16; ++walker) {
			if (!prints.Has(&units[0], 5, now)) return 41;
			prints.Add(&units[1], id++, now);
		}
	return ChronicleSync();
}
