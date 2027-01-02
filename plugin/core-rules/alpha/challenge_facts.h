#pragma once

// Alpha League Season Challenges facts (#3507; spec docs/features/season-challenges/README.md, reference reader
// tools/season_catalog.py). Pure helpers only: the facts file, the confirmed-track file, the kill registry, the
// cross-mode merge and the goal evaluator.

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>

namespace pd2::alpha {

struct KillFact {
	const char* key;
	uint32_t row;
	int16_t levels[2];
	int8_t difficulty;  // -1 any, 2 hell
};
// Every kill fact of the registry; catalog-only edits that use these keys need no plugin change.
inline constexpr KillFact KillFacts[] = {
#include "challenge_keys.inc"
};

constexpr char FactsHeader[] = "pd2r-challenge-facts 1";
constexpr char TrackHeader[] = "pd2r-challenge-track 1";
constexpr char TrackFile[] = "pd2r-challenges-track.txt";
constexpr size_t FactsCap = 16 * 1024;
constexpr char LevelKey[] = "level";

using Facts = std::map<std::string, uint64_t, std::less<>>;
struct FactsDoc {
	std::string season;
	std::string mode;
	Facts facts;
};

inline auto FactsFile(bool hardcore) noexcept -> const char* {
	return hardcore ? "pd2r-challenges-hardcore.txt" : "pd2r-challenges-softcore.txt";
}

// The fact a monster death in `level` on `difficulty` (0-2) earns, or nullptr.
constexpr auto KillKey(uint32_t row, int32_t level, int32_t difficulty) noexcept -> const char* {
	for (const auto& fact : KillFacts) {
		if (fact.row == row && (fact.levels[0] == level || fact.levels[1] == level) &&
		    (fact.difficulty < 0 || fact.difficulty == difficulty)) return fact.key;
	}
	return nullptr;
}

// KillKey for a death, `mapEvent` when the monster has state `mapevent` (259). Outer Void bosses carry it
// (native_unique.cpp EmpowerBoss) and count; anywhere else it marks a map-event boss (Dark Wanderer), which never does.
constexpr auto ChallengeKill(uint32_t row, int32_t level, int32_t difficulty, bool mapEvent) noexcept -> const char* {
	constexpr int32_t OuterVoid = 201;
	return mapEvent && level != OuterVoid ? nullptr : KillKey(row, level, difficulty);
}

// Lower-case id, up to 40 (season_catalog.py ID): also a file name part.
inline auto ValidSeason(std::string_view s) noexcept -> bool {
	const auto ok = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
	return !s.empty() && s.size() <= 40 && ok(s[0]) && std::ranges::all_of(s, [&](char c) { return ok(c) || c == '-'; });
}

// season_catalog.py KEY: `level` or `<family>:<value>`.
inline auto ValidKey(std::string_view key) noexcept -> bool {
	if (key == LevelKey) return true;
	const auto colon = key.find(':');
	if (colon == 0 || colon == std::string_view::npos || colon + 1 == key.size()) return false;
	const auto head = key.substr(0, colon), tail = key.substr(colon + 1);
	return std::ranges::all_of(head, [](char c) { return c >= 'a' && c <= 'z'; }) &&
	       std::ranges::all_of(tail, [](char c) {
		       return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '@' || c == ':' || c == '_' || c == '-';
	       });
}

namespace detail {
inline auto NextLine(std::string_view& text, std::string_view& line) noexcept -> bool {
	if (text.empty()) return false;
	const auto end = text.find('\n');
	line = text.substr(0, end);
	text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);
	return true;
}
inline auto Field(std::string_view line, std::string_view name, std::string_view& value) noexcept -> bool {
	if (line.size() <= name.size() + 1 || line.substr(0, name.size()) != name || line[name.size()] != ' ') return false;
	value = line.substr(name.size() + 1);
	return true;
}
}  // namespace detail

// As read_facts(): false on anything malformed, over the cap or of another version.
inline auto ReadFacts(std::string_view text, FactsDoc& out) -> bool {
	using namespace detail;
	std::string_view line, season, mode;
	if (text.size() > FactsCap || !NextLine(text, line) || line != FactsHeader || !NextLine(text, line) ||
	    !Field(line, "season", season) || !ValidSeason(season) || !NextLine(text, line) || !Field(line, "mode", mode) ||
	    (mode != "softcore" && mode != "hardcore")) return false;
	FactsDoc doc {std::string(season), std::string(mode), {}};
	while (NextLine(text, line)) {
		const auto space = line.find(' ');
		if (space == std::string_view::npos) return false;
		const auto key = line.substr(0, space), value = line.substr(space + 1);
		if (!ValidKey(key) || value.empty() || value.size() > 18 ||
		    !std::ranges::all_of(value, [](char c) { return c >= '0' && c <= '9'; }) || doc.facts.contains(key))
			return false;
		doc.facts.emplace(key, std::stoull(std::string(value)));
	}
	out = std::move(doc);
	return true;
}

// As write_facts(): keys sorted, LF ends. Empty when over the cap.
inline auto WriteFacts(const FactsDoc& doc) -> std::string {
	std::string text = std::string(FactsHeader) + "\nseason " + doc.season + "\nmode " + doc.mode + "\n";
	for (const auto& [key, value] : doc.facts) text += key + " " + std::to_string(value) + "\n";
	return text.size() <= FactsCap ? text : std::string {};
}

// The season the confirmed-track file names while it is open; empty when closed, missing or malformed.
inline auto OpenSeason(std::string_view track) -> std::string {
	using namespace detail;
	std::string_view line, season, state;
	if (track.size() > FactsCap || !NextLine(track, line) || line != TrackHeader) return {};
	while (NextLine(track, line)) {
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		std::string_view value;
		if (Field(line, "season", value)) season = value;
		else if (Field(line, "state", value)) state = value;
	}
	return state == "open" && ValidSeason(season) ? std::string(season) : std::string {};
}

// The milestones the confirmed-track file lists as `unlocked`, open or closed (a closed season keeps its rewards); empty
// when missing or malformed. Only the launcher writes this file, from what the league service accepted, so the game's
// own pending facts never unlock a reward (#3510).
using Milestones = std::set<std::string, std::less<>>;
inline auto UnlockedMilestones(std::string_view track) -> Milestones {
	using namespace detail;
	std::string_view line, season;
	Milestones unlocked;
	if (track.size() > FactsCap || !NextLine(track, line) || line != TrackHeader) return {};
	while (NextLine(track, line)) {
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		std::string_view value;
		if (Field(line, "season", value)) season = value;
		else if (Field(line, "milestone", value) && value.ends_with(" unlocked"))
			unlocked.emplace(value.substr(0, value.size() - (sizeof(" unlocked") - 1)));
	}
	return ValidSeason(season) ? unlocked : Milestones {};
}

// Counts only grow: each key takes the larger of the two.
inline void Grow(Facts& held, const Facts& file) {
	for (const auto& [key, value] : file) {
		auto& mine = held[key];
		mine = std::max(mine, value);
	}
}

// One earned fact: `level` keeps the highest, every other key adds. False when the facts stay as they were.
inline auto Earn(Facts& facts, std::string_view key, uint64_t value) -> bool {
	auto it = facts.find(key);
	const bool fresh = it == facts.end();
	if (fresh) it = facts.emplace(std::string(key), 0).first;
	const uint64_t before = it->second;
	it->second = key == LevelKey ? std::max(before, value) : before + value;
	return fresh || it->second != before;
}

// Moves earned facts: each leaves `from` once it is in `into`, so none is lost or added twice.
inline void MoveEarned(Facts& from, Facts& into) {
	while (!from.empty()) {
		Earn(into, from.begin()->first, from.begin()->second);
		from.erase(from.begin());
	}
}

// Cross-mode merge (merge_modes()): counts add, `level` takes the highest.
inline auto MergeModes(const Facts& softcore, const Facts& hardcore) -> Facts {
	Facts merged = softcore;
	for (const auto& [key, value] : hardcore) Earn(merged, key, value);
	return merged;
}

enum class GoalKind { Reach, Total, Each };

// progress(): reach is the highest, total the sum, each how many facts are at least 1 (a named entry counts once).
inline auto GoalValue(GoalKind kind, std::span<const std::string_view> keys, const Facts& merged) -> uint64_t {
	uint64_t value = 0;
	for (const auto key : keys) {
		const auto it = merged.find(key);
		const uint64_t count = it == merged.end() ? 0 : it->second;
		value = kind == GoalKind::Reach ? std::max(value, count) : kind == GoalKind::Total ? value + count : value + (count > 0);
	}
	return value;
}

}  // namespace pd2::alpha
