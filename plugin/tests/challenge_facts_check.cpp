// Host self-check of core-rules/alpha/challenge_facts.h (#3507).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target challenge_facts_check
#include "alpha/challenge_facts.h"

#include <cstdio>
#include <cstring>

int main() {
	using namespace pd2::alpha;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	const auto is = [](const char* key, const char* want) { return key && std::strcmp(key, want) == 0; };

	check("tier boss on its map", is(KillKey(910, 185, 2), "kill:910"));
	check("Outer Void copy is its own key", is(KillKey(910, 201, 2), "kill:910@201"));
	check("second River of Blood boss and Kyovashad", is(KillKey(770, 176, 2), "kill:770") && is(KillKey(1209, 219, 2), "kill:1209"));
	check("Djinns and Na-Krul", is(KillKey(1212, 215, 2), "kill:1212") && is(KillKey(1212, 217, 2), "kill:1212") &&
	                                is(KillKey(1213, 216, 2), "kill:1213") && is(KillKey(1211, 218, 2), "kill:1211"));
	check("Hell Baal needs Hell", is(KillKey(544, 132, 2), "kill:544@hell") && !KillKey(544, 132, 1) && !KillKey(544, 132, 0));
	check("map-event Baal outside the Worldstone Chamber", !KillKey(544, 185, 2));
	check("Tomb Event boss and a boss off its map", !KillKey(1258, 220, 2) && !KillKey(910, 186, 2));
	check("not an Outer Void boss: griswoldmap", !KillKey(770, 201, 2));
	check("Outer Void bosses carry `mapevent` and still count", is(ChallengeKill(910, 201, 2, true), "kill:910@201"));
	check("a `mapevent` boss on a tier map never counts", !ChallengeKill(910, 185, 2, true) && is(ChallengeKill(910, 185, 2, false), "kill:910"));

	FactsDoc doc;
	const char text[] = "pd2r-challenge-facts 1\nseason alpha-s1\nmode softcore\nclear:dclone 6\nkill:544@hell 1\nkill:910 3\nlevel 85\n";
	check("reads the spec example", ReadFacts(text, doc) && doc.season == "alpha-s1" && doc.mode == "softcore" &&
	                                    doc.facts.size() == 4 && doc.facts["kill:910"] == 3 && doc.facts["level"] == 85);
	check("writes it back byte for byte", WriteFacts(doc) == text);
	FactsDoc bad;
	bool refused = true;
	for (const char* t : {"pd2r-challenge-facts 2\nseason s\nmode softcore\n", "pd2r-challenge-facts 1\nseason s\nmode both\n",
	                      "pd2r-challenge-facts 1\nmode softcore\nseason s\n", "pd2r-challenge-facts 1\nseason s\nmode softcore\nlevel -1\n",
	                      "pd2r-challenge-facts 1\nseason s\nmode softcore\nlevel 1\nlevel 2\n",
	                      "pd2r-challenge-facts 1\nseason s\nmode softcore\nKill:1 1\n", ""}) {
		refused = refused && !ReadFacts(t, bad);
	}
	check("malformed files are refused", refused);
	check("oversized file is refused", !ReadFacts(std::string(text) + std::string(FactsCap, 'x'), bad));

	check("open season", OpenSeason("pd2r-challenge-track 1\nseason alpha-s1\nrevision 2\nstate open\n") == "alpha-s1");
	check("closed, missing or unsafe season writes nothing",
	      OpenSeason("pd2r-challenge-track 1\nseason alpha-s1\nstate closed\n").empty() && OpenSeason("").empty() &&
	          OpenSeason("pd2r-challenge-track 1\nseason ..\\x\nstate open\n").empty() &&
	          OpenSeason("pd2r-challenge-track 2\nseason alpha-s1\nstate open\n").empty());

	// #3510: only the confirmed track's `unlocked` milestones unlock a reward, open or closed. A locked milestone, the
	// game's own facts file (pending progress), another version or an unsafe season unlock nothing.
	const auto unlocked = UnlockedMilestones(
	    "pd2r-challenge-track 1\nseason alpha-s1\nstate closed\nobjective reach-80 85 80 done\n"
	    "milestone milestone-3 unlocked\nmilestone milestone-6 locked\nmilestone first-clear unlocked\n");
	check("confirmed milestones unlock", unlocked == Milestones {"first-clear", "milestone-3"});
	check("pending or malformed tracks unlock nothing",
	      UnlockedMilestones(text).empty() && UnlockedMilestones("").empty() &&
	          UnlockedMilestones("pd2r-challenge-track 2\nseason alpha-s1\nmilestone milestone-3 unlocked\n").empty() &&
	          UnlockedMilestones("pd2r-challenge-track 1\nseason ..\\x\nmilestone milestone-3 unlocked\n").empty() &&
	          UnlockedMilestones("pd2r-challenge-track 1\nmilestone milestone-3 unlocked\n").empty());

	// Counts never decrease: restart (empty held), crash recovery (file ahead) and a missing file (held ahead).
	Facts held;
	Grow(held, doc.facts);
	Earn(held, "kill:910", 1);
	Earn(held, "level", 80);
	check("restart starts from the file and adds", held["kill:910"] == 4 && held["level"] == 85);
	Grow(held, {});
	check("a missing file loses nothing", held["kill:910"] == 4 && held["clear:dclone"] == 6);
	Grow(held, {{"kill:910", 9}, {"corrupt:map", 2}});
	check("the larger wins and unknown keys are kept", held["kill:910"] == 9 && held["corrupt:map"] == 2);

	// #3581: a file that could not be read. The facts go back beside newer ones and join the file's totals once.
	Facts earned {{"kill:910", 2}, {"level", 80}}, waiting {{"kill:910", 1}, {"level", 70}}, total;
	MoveEarned(earned, waiting);
	check("put back beside newer facts", earned.empty() && waiting == Facts {{"kill:910", 3}, {"level", 80}});
	Grow(total, {{"kill:910", 5}, {"level", 85}});
	MoveEarned(waiting, total);
	MoveEarned(waiting, total);
	check("added to the file's totals once", waiting.empty() && total == Facts {{"kill:910", 8}, {"level", 85}});

	const Facts soft {{"level", 85}, {"kill:544@hell", 1}, {"kill:910", 3}, {"clear:dclone", 6}};
	const Facts hard {{"level", 72}, {"kill:910", 2}, {"clear:dclone", 4}, {"kill:878", 1}};
	const auto merged = MergeModes(soft, hard);
	check("counts add, level takes the highest",
	      merged.at("clear:dclone") == 10 && merged.at("kill:910") == 5 && merged.at("level") == 85);
	const std::string_view tier[] = {"kill:910", "kill:878", "kill:896"};
	const std::string_view dclone[] = {"clear:dclone"};
	const std::string_view level[] = {LevelKey};
	check("named entries count once", GoalValue(GoalKind::Each, tier, merged) == 2);
	check("totals add", GoalValue(GoalKind::Total, tier, merged) == 6 && GoalValue(GoalKind::Total, dclone, merged) == 10);
	check("reach takes the highest", GoalValue(GoalKind::Reach, level, merged) == 85);
	return fail == 0 ? 0 : 1;
}
