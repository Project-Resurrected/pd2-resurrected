// Host self-check of core-rules/alpha/challenge_panel.h (#3495): catalog and track readers, confirmed vs pending,
// whole-challenge completion, cutoff reminder and read-only state, offline, and catalogs of any size.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target challenge_panel_check
#include "alpha/challenge_panel.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {
// season_catalog.py canonical() of a pinned revision: resolved facts, `merge` and `reward` included.
constexpr char Pinned[] = R"({
 "milestones": [
  {"id": "milestone-2", "label": "Two objectives", "objectives": 2, "reward": null}
 ],
 "objectives": [
  {"goal": {"facts": ["level"], "kind": "reach", "merge": {"level": "max"}, "target": 80},
   "id": "reach-80", "label": "Reach level 80"},
  {"goal": {"facts": ["kill:544@hell"], "kind": "each", "merge": {"kill:544@hell": "sum"}, "target": 1},
   "id": "hell-baal", "label": "Kill Hell Baal"},
  {"goal": {"facts": ["clear:dclone"], "kind": "total", "merge": {"clear:dclone": "sum"}, "target": 10},
   "id": "solo-dclone-10", "label": "Clear Diablo Clone solo 10 times \u00e9\ud83d\ude00"}
 ],
 "revision": 2,
 "schema": 1,
 "season": "alpha-s1",
 "title": "Alpha Season 1"
}
)";

// season_catalog.py pin of test_season_catalog.py PANEL_PIN, byte for byte (that test checks): titles with their own
// authored instructions, and one objective without one.
constexpr char PinnedInstruction[] = R"({
 "milestones": [],
 "objectives": [
  {
   "goal": {
    "facts": [
     "clear:dclone"
    ],
    "kind": "total",
    "merge": {
     "clear:dclone": "sum"
    },
    "target": 10
   },
   "id": "solo-dclone-10",
   "instruction": "Kill Diablo Clone alone in the Pandemonium Fortress",
   "label": "Clear dclone solo 10 times"
  },
  {
   "goal": {
    "facts": [
     "kill:910",
     "kill:878"
    ],
    "kind": "each",
    "merge": {
     "kill:878": "sum",
     "kill:910": "sum"
    },
    "target": 2
   },
   "id": "tier1-bosses",
   "instruction": "Kill each Tier 1 map boss once on Hell",
   "label": "Kill every Tier 1 map boss"
  },
  {
   "goal": {
    "facts": [
     "kill:544@hell"
    ],
    "kind": "each",
    "merge": {
     "kill:544@hell": "sum"
    },
    "target": 1
   },
   "id": "hell-baal",
   "label": "Kill Hell Baal"
  }
 ],
 "revision": 3,
 "schema": 1,
 "season": "alpha-s1",
 "title": "Alpha Season 1"
}
)";

// A catalog of `objectives` total goals on kill:<i> (target 2) and a milestone at each of `milestones`.
auto Sized(size_t objectives, const std::vector<int>& milestones) -> std::string {
	std::string text = R"({"schema": 1, "season": "alpha-s9", "revision": 1, "objectives": [)";
	for (size_t i = 0; i < objectives; ++i) {
		text += (i ? "," : "") + std::string(R"({"id": "o)") + std::to_string(i) + R"(", "label": "Objective )" +
		        std::to_string(i) + R"(", "goal": {"kind": "total", "facts": ["kill:)" + std::to_string(i) + R"("], "target": 2}})";
	}
	text += R"(], "milestones": [)";
	bool first = true;
	for (const int at : milestones) {
		text += (first ? "" : ",") + std::string(R"({"id": "m)") + std::to_string(at) + R"(", "label": "M", "objectives": )" +
		        std::to_string(at) + "}";
		first = false;
	}
	return text + "]}";
}
// The game's string lookup, faked: the key in brackets, so a check sees which key each name came from.
auto Echo(std::string_view key) -> std::string { return "[" + std::string(key) + "]"; }
}  // namespace

int main() {
	using namespace pd2::alpha;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	Catalog c;
	check("reads a pinned catalog", ReadCatalog(Pinned, c) && c.season == "alpha-s1" && c.revision == 2 &&
	                                    c.title == "Alpha Season 1" && c.objectives.size() == 3 && c.milestones.size() == 1);
	check("goal kinds, targets and facts", c.objectives[0].kind == GoalKind::Reach && c.objectives[0].target == 80 &&
	                                           c.objectives[1].kind == GoalKind::Each && c.objectives[2].facts[0] == "clear:dclone");
	check("\\u escapes and surrogate pairs become UTF-8", c.objectives[2].label.ends_with("times \xC3\xA9\xF0\x9F\x98\x80"));

	// Any size: the panel never assumes the epic's 12 objectives and 4 milestones.
	const std::pair<size_t, std::vector<int>> sizes[] = {{1, {}}, {5, {1, 5}}, {12, {3, 6, 9, 12}}, {40, {10, 20, 30, 39, 40}}};
	for (const auto& [n, ms] : sizes) {
		Catalog sized;
		const bool ok = ReadCatalog(Sized(n, ms), sized) && sized.objectives.size() == n && sized.milestones.size() == ms.size();
		Facts facts;
		for (size_t i = 0; i < n; i += 2) facts["kill:" + std::to_string(i)] = 2;
		const auto v = Evaluate(sized, nullptr, facts, 0);
		const auto rows = Rows(sized, v, facts, Echo);
		check(("catalog of " + std::to_string(n) + " objectives").c_str(),
		      ok && v.objectives.size() == n && v.done == (n + 1) / 2 && rows.size() == n);
	}

	Catalog bad;
	bool refused = true;
	for (const std::string t : {std::string("{}"), std::string(R"({"schema": 2, "season": "s", "revision": 1, "objectives": []})"),
	                            Sized(0, {}), Sized(2, {3}), Sized(3, {2, 2}), std::string(Pinned).substr(0, 200),
	                            std::string(Pinned) + "x",
	                            std::string(R"({"schema": 1, "season": "s", "revision": 1, "objectives": [{"id": "a", "label": "A", "goal": {"kind": "each", "facts": ["level"], "target": 2}}]})"),
	                            std::string(R"({"schema": 1, "season": "s", "revision": 1, "objectives": [{"id": "a", "label": "A", "goal": {"kind": "reach", "facts": ["level", "kill:1"], "target": 2}}]})"),
	                            std::string(R"({"schema": 1, "season": "s", "revision": 1, "objectives": [{"id": "a", "label": "A", "goal": {"kind": "total", "facts": ["kill:1", "kill:1"], "target": 2}}]})"),
	                            std::string(R"({"schema": 1, "season": "s", "revision": 1, "objectives": [{"id": "a", "label": "A", "goal": {"kind": "total", "facts": ["kill:1"], "target": -2}}]})"),
	                            std::string(R"({"schema": 1, "season": "s", "revision": 1, "objectives": [{"id": "a", "label": "A", "goal": {"kind": "total", "facts": ["kill:1"], "target": 2}}, {"id": "a", "label": "B", "goal": {"kind": "total", "facts": ["kill:2"], "target": 2}}]})")}) {
		refused = refused && !ReadCatalog(t, bad);
	}
	check("malformed, oversized-target and inconsistent catalogs are refused", refused);
	check("deeply nested JSON is refused", !ReadCatalog(std::string(100, '[') + std::string(100, ']'), bad));

	const char trackText[] = "pd2r-challenge-track 1\nseason alpha-s1\nrevision 2\ncatalog-sha256 ab\nstate open\nend 1000000\n"
	                         "objective reach-80 80 80 done\nobjective hell-baal 0 1\nobjective solo-dclone-10 4 10\n"
	                         "milestone milestone-2 locked\nfuture-line ignored\n";
	Track t;
	check("reads the track file", ReadTrack(trackText, t) && t.season == "alpha-s1" && t.revision == 2 && t.open &&
	                                  t.end == 1000000 && t.objectives.size() == 3 && t.objectives[0].done && t.unlocked.empty());
	check("the track keeps OpenSeason's reading", OpenSeason(trackText) == "alpha-s1");
	Track badTrack;
	check("a track without state, or a broken objective line, is refused",
	      !ReadTrack("pd2r-challenge-track 1\nseason alpha-s1\n", badTrack) &&
	          !ReadTrack("pd2r-challenge-track 1\nseason alpha-s1\nstate open\nobjective x 1\n", badTrack) &&
	          !ReadTrack("pd2r-challenge-track 2\nseason alpha-s1\nstate open\n", badTrack));

	// Confirmed vs pending: this PC killed Hell Baal and cleared Diablo Clone twice more since the last confirmation.
	Facts local {{"level", 80}, {"kill:544@hell", 1}, {"clear:dclone", 6}};
	const int64_t early = 1000000 - 3 * 24 * 3600;
	auto v = Evaluate(c, &t, local, early);
	check("confirmed values come from the track", v.confirmed && v.objectives[0].confirmedDone && !v.objectives[0].Pending() &&
	                                                  v.objectives[2].confirmed == 4);
	check("local progress above it is pending", v.objectives[2].value == 6 && v.objectives[2].Pending() && !v.objectives[2].done);
	check("a challenge done here but not confirmed is pending", v.objectives[1].done && !v.objectives[1].confirmedDone &&
	                                                                v.objectives[1].Pending());
	check("totals and a pending milestone", v.done == 2 && v.confirmedDone == 1 && v.milestones[0].unlocked && !v.milestones[0].confirmed);
	const auto rows = Rows(c, v, local, Echo);
	check("marks: confirmed (the check), pending (never the check), open (a blank slot)", rows[0].mark == Row::Mark::Confirmed &&
	                                                                  rows[1].mark == Row::Mark::Pending &&
	                                                                  rows[2].mark == Row::Mark::Open);
	check("X / Y, blue while above the confirmed value", rows[0].count == "80 / 80" && !rows[0].pendingCount &&
	                                                         rows[2].count == "6 / 10" && rows[2].pendingCount);
	check("a single-fact objective: a plain how-to and how often, no target list",
	      rows[1].details == std::vector<std::string> {"Kill [Baal Crab] in [The Worldstone Chamber] on Hell", "Once, in either mode"} &&
	          rows[2].details == std::vector<std::string> {"Kill [uberdiablonew] alone in [The Pandemonium Fortress]",
	                                                       "10 times, both modes added"} &&
	          rows[0].details == std::vector<std::string> {"Reach character level 80 in either mode"});
	check("a confirmed open season: no status line", StatusText(v).empty());
	check("the game's colour code (U+E07E and the code) never reaches the text (#3520 qa: \"*4Waheed\")",
	      PlainText("\xEE\x81\xBE" "4Waheed The Traitor") == "Waheed The Traitor" &&
	          PlainText("\xC3\xBF" "c4Waheed\xEE\x81\xBE" ";") == "Waheed" &&
	          PlainText("a\xEE\x80\x80" "b\xEF\xA3\xBF" "c") == "abc");
	check("plain text keeps letters, accents and symbols", PlainText("\xC3\x86rendil \xC3\xA9 (x) 1/2") == "\xC3\x86rendil \xC3\xA9 (x) 1/2" &&
	                                                         PlainText("\xC3\xBF" "x") == "\xC3\xBF" "x" && PlainText("") .empty());
	check("details wrap at spaces, keeping a target's indent",
	      Wrap({"Kill each of these once on Hell", "   Lord De Seis in Chaos Sanctuary: not yet", "short"}, 20) ==
	          std::vector<std::string> {"Kill each of these", "once on Hell", "   Lord De Seis in", "   Chaos Sanctuary:",
	                                    "   not yet", "short"});
	check("a word longer than the limit stays whole", Wrap({"Uberdiablonewlongname x"}, 10) ==
	                                                      std::vector<std::string> {"Uberdiablonewlongname", "x"});
	const std::string pending72(72, 'a');
	check("an authored instruction at its 72-character bound wraps to two lines at 56",
	      Wrap({std::string(40, 'b') + " " + std::string(31, 'c')}, 56).size() == 2 && Wrap({pending72}, 56).size() == 1);
	check("not close to the cutoff: no reminder", v.state == View::State::Open);

	// Offline: no track, the panel still shows every local value as pending.
	v = Evaluate(c, nullptr, local, early);
	check("offline: nothing confirmed, local shows pending", !v.confirmed && v.confirmedDone == 0 && v.done == 2 &&
	                                                           v.objectives[0].Pending() && v.objectives[2].value == 6);
	check("offline: no banner, pending shows on the rows", StatusText(v).empty());
	Track other = t;
	other.revision = 3;
	check("a track of another revision confirms nothing", !Evaluate(c, &other, local, early).confirmed);

	// Completion: one notice per whole challenge; kills and steps inside a challenge never notice.
	std::set<std::string, std::less<>> seen;
	NewlyDone(c, Evaluate(c, &t, {{"level", 70}}, early), seen);  // the baseline: reach-80 is confirmed done
	Facts more {{"level", 70}, {"clear:dclone", 9}};
	check("a kill inside a challenge is no completion", NewlyDone(c, Evaluate(c, &t, more, early), seen).empty());
	more["clear:dclone"] = 10;
	const auto done = NewlyDone(c, Evaluate(c, &t, more, early), seen);
	check("the whole challenge completing is one notice", done.size() == 1 && done[0] == 2);
	more["clear:dclone"] = 11;
	check("and never again", NewlyDone(c, Evaluate(c, &t, more, early), seen).empty());

	// Close to the cutoff: a reminder. At or after it, or once closed: read-only, local progress no longer counts.
	v = Evaluate(c, &t, local, 1000000 - 5 * 3600 + 10);
	check("reminder within a day of the cutoff", v.state == View::State::Reminder &&
	                                                 StatusText(v) == "The season ends in 5 hours. Save & Exit to confirm your progress.");
	v = Evaluate(c, &t, local, 1000000);
	check("frozen at the cutoff: confirmed only", v.state == View::State::Closed && v.done == 1 && !v.objectives[2].Pending() &&
	                                                  v.objectives[2].value == 4 && StatusText(v).find("read-only") != std::string::npos);
	Track closed = t;
	closed.open = false;
	check("a closed track is read-only before `end`", Evaluate(c, &closed, local, early).state == View::State::Closed);
	Track noEnd = t;
	noEnd.end = 0;
	check("no `end` line: never a reminder", Evaluate(c, &noEnd, local, 999999).state == View::State::Open);

	// Grouped objectives list each target with this PC's progress; a clear names its monsters once each.
	Catalog g;
	check("reads a grouped catalog", ReadCatalog(R"({"schema": 1, "season": "alpha-s1", "revision": 1, "milestones": [], "objectives": [
	    {"id": "t1", "label": "Tier 1", "goal": {"kind": "each", "facts": ["kill:910", "kill:878"], "target": 2}},
	    {"id": "ub", "label": "Ubers", "goal": {"kind": "total", "facts": ["clear:rathma", "clear:ubertristram"], "target": 3}}]})", g));
	const Facts gf {{"kill:910", 1}, {"clear:rathma", 2}};
	auto gr = Rows(g, Evaluate(g, nullptr, gf, 0), gf, Echo);
	using B = std::vector<bool>;
	check("each: the goal (Hell said once), then every target with an icon, no done or not yet words",
	      gr[0].details == std::vector<std::string> {"Kill each of these once on Hell, in either mode:",
	                                                 "   [act2hireTraitorBoss] in [Fall of Caldeum]",
	                                                 "   [IceBoss] in [Ice Map]"} &&
	          gr[0].confirmed == B {false, false, false});
	check("only an each goal with several targets opens", gr[0].expandable && !gr[1].expandable && !rows[0].expandable &&
	                                                         !rows[1].expandable && !rows[2].expandable);
	check("a target done only on this PC is never shown confirmed (green)", !gr[0].confirmed[1]);
	check("total: every target with its count and no icon; a clear's monsters joined",
	      gr[1].details == std::vector<std::string> {"Kill any of these, 3 times, both modes added:",
	                                                 "   [Rathma] and [Mendeln] alone in [RathmaMap2]: 2",
	                                                 "   [UberMephisto], [UberDiablo] and [Baal Crab] alone in [Tristram]: 0"} &&
	          gr[1].confirmed == B(3));
	Track gt {.season = "alpha-s1", .revision = 1, .open = true, .objectives = {{"t1", 2, 2, true}}};
	const auto gc = Rows(g, Evaluate(g, &gt, gf, 0), gf, Echo);
	check("an objective confirmed done that needs every target: each target confirmed", gc[0].mark == Row::Mark::Confirmed &&
	                                                                                    gc[0].confirmed == B {false, true, true});
	const auto same = [](std::string_view k) { return std::string(k == "Mendeln" ? "Rathma" : k); };
	check("one name shown once", FactHow("clear:rathma", same) == "Kill Rathma alone in RathmaMap2");
	Track gone {.season = "alpha-s1", .revision = 1, .open = false};
	gr = Rows(g, Evaluate(g, &gone, gf, 0), gf, Echo);
	check("after the cutoff a target shows no local progress", gr[0].details[1] == "   [act2hireTraitorBoss] in [Fall of Caldeum]" &&
	                                                               gr[0].confirmed == B(3));
	check("an unknown key shows as itself", FactHow("kill:99999", Echo) == "kill:99999");

	// Pin to parse: an authored instruction survives the pin, stays apart from its title, and leads the details.
	Catalog pi;
	check("a pinned catalog with instructions parses", ReadCatalog(PinnedInstruction, pi) && pi.revision == 3 &&
	                                                       pi.objectives.size() == 3);
	check("the title and its instruction stay distinct",
	      pi.objectives[0].label == "Clear dclone solo 10 times" &&
	          pi.objectives[0].instruction == "Kill Diablo Clone alone in the Pandemonium Fortress" &&
	          pi.objectives[2].instruction.empty());
	const Facts pf {{"kill:910", 1}};
	const auto pr = Rows(pi, Evaluate(pi, nullptr, pf, 0), pf, Echo);
	check("the instruction leads; how often and each target stay",
	      pr[0].label == "Clear dclone solo 10 times" &&
	          pr[0].details == std::vector<std::string> {"Kill Diablo Clone alone in the Pandemonium Fortress",
	                                                     "10 times, both modes added"} &&
	          pr[1].details == std::vector<std::string> {"Kill each Tier 1 map boss once on Hell",
	                                                     "   [act2hireTraitorBoss] in [Fall of Caldeum]",
	                                                     "   [IceBoss] in [Ice Map]"});
	check("an old catalog without one keeps the worded fallback",
	      pr[2].details[0] == "Kill [Baal Crab] in [The Worldstone Chamber] on Hell");
	check("pending is never presented as confirmed", pr[1].mark == Row::Mark::Open && pr[1].pendingCount &&
	                                                     !Evaluate(pi, nullptr, pf, 0).objectives[1].confirmedDone);
	std::string tooLong(PinnedInstruction);
	tooLong.replace(tooLong.find("Kill Diablo Clone"), 0, std::string(InstructionMax, 'x'));
	std::string twoLines(PinnedInstruction);
	twoLines.replace(twoLines.find("Kill Diablo Clone"), 0, "\\n");
	check("an over-long or two-line instruction is refused", !ReadCatalog(tooLong, bad) && !ReadCatalog(twoLines, bad));

	// #3520: openPanel sends the row's own message back through the listener; the nested one must pass, not reopen.
	bool opening = false;
	int opens = 0;
	bool nested = true;
	const auto row = [&](const auto& self) -> bool {
		return OpenOnce(opening, [&] {
			if (++opens < 100) nested = self(self);  // the loader's re-sent OpenPanel
		});
	};
	check("the row opens once; openPanel's own message passes through", row(row) && opens == 1 && !nested && !opening);
	check("a later click opens again", row(row) && opens == 2);

	return fail == 0 ? 0 : 1;
}
