#pragma once

// Alpha League Season Challenges panel (#3495; spec docs/features/season-challenges/README.md). Pure helpers only: the
// pinned catalog reader, the confirmed-track reader, the confirmed-vs-pending view, whole-challenge completion and the
// panel's list entries. Every size comes from the catalog; nothing here knows how many objectives or milestones a season has.

#include "challenge_facts.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pd2::alpha {

constexpr char CatalogFile[] = "pd2r-challenges-catalog.json";
constexpr size_t CatalogCap = 256 * 1024;
constexpr size_t InstructionMax = 72;  // characters: one line of the panel (season_catalog.py INSTRUCTION_MAX)
constexpr int64_t RemindSeconds = 24 * 60 * 60;  // the Save & Exit reminder shows this close to the track's `end`

struct Objective {
	std::string id, label;
	std::string instruction;  // optional authored how-to; empty: the panel words it from the facts
	GoalKind kind = GoalKind::Total;
	std::vector<std::string> facts;
	uint64_t target = 0;
};
struct Milestone {
	std::string id, label;
	uint64_t objectives = 0;
};
struct Catalog {
	std::string season, title;
	uint64_t revision = 0;
	std::vector<Objective> objectives;
	std::vector<Milestone> milestones;
};

namespace json {
// Just enough JSON for the pinned catalog (season_catalog.py canonical()): objects, arrays, strings, whole numbers.
struct Value {
	enum Type { Null, Bool, Number, String, Array, Object } type = Null;
	bool whole = false;  // a Number that is a non-negative integer, in `n`
	uint64_t n = 0;
	std::string s;
	std::vector<Value> items;
	std::vector<std::pair<std::string, Value>> fields;
	auto Get(std::string_view key) const -> const Value* {
		for (const auto& [k, v] : fields)
			if (k == key) return &v;
		return nullptr;
	}
};

class Parser {
public:
	explicit Parser(std::string_view text) : t_(text) {}
	auto Parse(Value& out) -> bool { return Read(out, 0) && (Space(), i_ == t_.size()); }

private:
	std::string_view t_;
	size_t i_ = 0;
	void Space() {
		while (i_ < t_.size() && (t_[i_] == ' ' || t_[i_] == '\n' || t_[i_] == '\r' || t_[i_] == '\t')) ++i_;
	}
	auto Eat(char c) -> bool {
		Space();
		if (i_ < t_.size() && t_[i_] == c) return ++i_, true;
		return false;
	}
	auto Word(std::string_view w) -> bool {
		if (t_.substr(i_, w.size()) != w) return false;
		i_ += w.size();
		return true;
	}
	auto Hex4(uint32_t& out) -> bool {
		if (i_ + 4 > t_.size()) return false;
		out = 0;
		for (int k = 0; k < 4; ++k) {
			const char c = t_[i_++];
			const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
			if (d < 0) return false;
			out = out << 4 | static_cast<uint32_t>(d);
		}
		return true;
	}
	static void Utf8(std::string& s, uint32_t cp) {
		if (cp < 0x80) s += static_cast<char>(cp);
		else if (cp < 0x800) s += {static_cast<char>(0xc0 | cp >> 6), static_cast<char>(0x80 | (cp & 0x3f))};
		else if (cp < 0x10000)
			s += {static_cast<char>(0xe0 | cp >> 12), static_cast<char>(0x80 | (cp >> 6 & 0x3f)), static_cast<char>(0x80 | (cp & 0x3f))};
		else
			s += {static_cast<char>(0xf0 | cp >> 18), static_cast<char>(0x80 | (cp >> 12 & 0x3f)),
			      static_cast<char>(0x80 | (cp >> 6 & 0x3f)), static_cast<char>(0x80 | (cp & 0x3f))};
	}
	auto Str(std::string& s) -> bool {
		if (!Eat('"')) return false;
		while (i_ < t_.size()) {
			const char c = t_[i_++];
			if (c == '"') return true;
			if (static_cast<unsigned char>(c) < 0x20) return false;
			if (c != '\\') {
				s += c;
				continue;
			}
			if (i_ >= t_.size()) return false;
			switch (const char e = t_[i_++]) {
			case '"': case '\\': case '/': s += e; break;
			case 'b': s += '\b'; break;
			case 'f': s += '\f'; break;
			case 'n': s += '\n'; break;
			case 'r': s += '\r'; break;
			case 't': s += '\t'; break;
			case 'u': {
				uint32_t cp = 0, low = 0;
				if (!Hex4(cp)) return false;
				if (cp >= 0xd800 && cp < 0xdc00) {
					if (!Word("\\u") || !Hex4(low) || low < 0xdc00 || low >= 0xe000) return false;
					cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
				} else if (cp >= 0xdc00 && cp < 0xe000) {
					return false;
				}
				Utf8(s, cp);
				break;
			}
			default: return false;
			}
		}
		return false;
	}
	auto Read(Value& v, int depth) -> bool {
		if (depth > 16) return false;
		Space();
		if (i_ >= t_.size()) return false;
		const char c = t_[i_];
		if (c == '{') {
			++i_;
			v.type = Value::Object;
			if (Eat('}')) return true;
			do {
				std::string key;
				Value item;
				if (!Str(key) || !Eat(':') || !Read(item, depth + 1)) return false;
				v.fields.emplace_back(std::move(key), std::move(item));
			} while (Eat(','));
			return Eat('}');
		}
		if (c == '[') {
			++i_;
			v.type = Value::Array;
			if (Eat(']')) return true;
			do {
				v.items.emplace_back();
				if (!Read(v.items.back(), depth + 1)) return false;
			} while (Eat(','));
			return Eat(']');
		}
		if (c == '"') return v.type = Value::String, Str(v.s);
		if (Word("true")) return v.type = Value::Bool, v.n = 1, true;
		if (Word("false")) return v.type = Value::Bool, true;
		if (Word("null")) return true;
		const size_t start = i_;
		if (t_[i_] == '-') ++i_;
		const size_t digits = i_;
		while (i_ < t_.size() && t_[i_] >= '0' && t_[i_] <= '9') ++i_;
		if (i_ == digits) return false;
		v.type = Value::Number;
		v.whole = t_[start] != '-' && i_ - digits <= 18;
		if (i_ < t_.size() && (t_[i_] == '.' || t_[i_] == 'e' || t_[i_] == 'E')) {
			v.whole = false;
			while (i_ < t_.size() && std::string_view("0123456789.eE+-").find(t_[i_]) != std::string_view::npos) ++i_;
		}
		if (v.whole)
			for (size_t k = digits; k < i_; ++k) v.n = v.n * 10 + static_cast<uint64_t>(t_[k] - '0');
		return true;
	}
};
}  // namespace json

// The launcher's pinned catalog (season_catalog.py pin: every `group:` already resolved). False on anything the panel
// cannot show safely; unknown fields (`merge`, `reward`) are ignored.
inline auto ReadCatalog(std::string_view text, Catalog& out) -> bool {
	using json::Value;
	Value root;
	if (text.size() > CatalogCap || !json::Parser(text).Parse(root) || root.type != Value::Object) return false;
	const auto whole = [](const Value* v, uint64_t min) { return v && v->type == Value::Number && v->whole && v->n >= min; };
	const auto* schema = root.Get("schema");
	const auto* season = root.Get("season");
	const auto* revision = root.Get("revision");
	const auto* title = root.Get("title");
	const auto* objectives = root.Get("objectives");
	const auto* milestones = root.Get("milestones");
	if (!whole(schema, 1) || schema->n != 1 || !season || season->type != Value::String || !ValidSeason(season->s) ||
	    !whole(revision, 1) || (title && title->type != Value::String && title->type != Value::Null) || !objectives ||
	    objectives->type != Value::Array || objectives->items.empty() ||
	    (milestones && milestones->type != Value::Array && milestones->type != Value::Null))
		return false;
	Catalog c {season->s, title && title->type == Value::String ? title->s : std::string {}, revision->n, {}, {}};
	std::set<std::string, std::less<>> ids;
	const auto label = [](const Value* v, size_t max) { return v && v->type == Value::String && !v->s.empty() && v->s.size() <= max; };
	for (const auto& o : objectives->items) {
		const auto* id = o.Get("id");
		const auto* name = o.Get("label");
		const auto* goal = o.Get("goal");
		const auto* kind = goal ? goal->Get("kind") : nullptr;
		const auto* facts = goal ? goal->Get("facts") : nullptr;
		const auto* target = goal ? goal->Get("target") : nullptr;
		const auto* instruction = o.Get("instruction");
		if (!id || id->type != Value::String || !ValidSeason(id->s) || !ids.insert(id->s).second || !label(name, 80 * 4) ||
		    !kind || kind->type != Value::String || !facts || facts->type != Value::Array || facts->items.empty() ||
		    !whole(target, 1))
			return false;
		// one line of at most InstructionMax characters (UTF-8 lead bytes; a continuation byte is 10xxxxxx)
		if (instruction && (instruction->type != Value::String || instruction->s.find_first_not_of(' ') == std::string::npos ||
		                    std::ranges::count_if(instruction->s, [](char ch) { return (ch & 0xC0) != 0x80; }) >
		                        static_cast<std::ptrdiff_t>(InstructionMax) ||
		                    std::ranges::any_of(instruction->s, [](char ch) { return static_cast<unsigned char>(ch) < 0x20; })))
			return false;
		Objective obj {id->s, name->s, instruction ? instruction->s : std::string {}, GoalKind::Total, {}, target->n};
		if (kind->s == "reach") obj.kind = GoalKind::Reach;
		else if (kind->s == "each") obj.kind = GoalKind::Each;
		else if (kind->s != "total") return false;
		std::set<std::string, std::less<>> seen;
		for (const auto& f : facts->items) {
			if (f.type != Value::String || !ValidKey(f.s) || !seen.insert(f.s).second) return false;
			obj.facts.push_back(f.s);
		}
		if ((obj.kind == GoalKind::Reach && obj.facts.size() != 1) || (obj.kind == GoalKind::Each && obj.target > obj.facts.size()))
			return false;
		c.objectives.push_back(std::move(obj));
	}
	uint64_t last = 0;
	for (const auto& m : milestones && milestones->type == Value::Array ? milestones->items : std::vector<Value> {}) {
		const auto* id = m.Get("id");
		const auto* name = m.Get("label");
		const auto* at = m.Get("objectives");
		if (!id || id->type != Value::String || !ValidSeason(id->s) || !ids.insert(id->s).second || !label(name, 80 * 4) ||
		    !whole(at, last + 1) || at->n > c.objectives.size())
			return false;
		last = at->n;
		c.milestones.push_back({id->s, name->s, at->n});
	}
	out = std::move(c);
	return true;
}

struct TrackObjective {
	std::string id;
	uint64_t value = 0, target = 0;
	bool done = false;
};
// pd2r-challenges-track.txt, written by the launcher after the league service accepts a save.
struct Track {
	std::string season;
	uint64_t revision = 0;
	bool open = false;
	int64_t end = 0;  // the season's hard cutoff, Unix seconds; 0 when the file names none
	std::vector<TrackObjective> objectives;
	std::set<std::string, std::less<>> unlocked;
};

// False when the header, season or state is missing or malformed; unknown lines are ignored, as OpenSeason does.
inline auto ReadTrack(std::string_view text, Track& out) -> bool {
	using namespace detail;
	const auto number = [](std::string_view s, uint64_t& n) {
		if (s.empty() || s.size() > 18 || !std::ranges::all_of(s, [](char c) { return c >= '0' && c <= '9'; })) return false;
		n = 0;
		for (const char c : s) n = n * 10 + static_cast<uint64_t>(c - '0');
		return true;
	};
	std::string_view line;
	if (text.size() > FactsCap || !NextLine(text, line) || (line.ends_with('\r') ? line.substr(0, line.size() - 1) : line) != TrackHeader)
		return false;
	Track t;
	bool state = false;
	while (NextLine(text, line)) {
		if (line.ends_with('\r')) line.remove_suffix(1);
		std::string_view v;
		uint64_t n = 0;
		if (Field(line, "season", v)) {
			t.season = v;
		} else if (Field(line, "revision", v)) {
			if (!number(v, t.revision)) return false;
		} else if (Field(line, "state", v)) {
			if (v != "open" && v != "closed") return false;
			t.open = v == "open";
			state = true;
		} else if (Field(line, "end", v)) {
			if (!number(v, n)) return false;
			t.end = static_cast<int64_t>(n);
		} else if (Field(line, "objective", v)) {
			// <id> <value> <target> [done]
			TrackObjective o;
			const auto a = v.find(' '), b = a == v.npos ? v.npos : v.find(' ', a + 1), d = b == v.npos ? v.npos : v.find(' ', b + 1);
			if (b == v.npos || !number(v.substr(a + 1, b - a - 1), o.value) ||
			    !number(v.substr(b + 1, d == v.npos ? v.npos : d - b - 1), o.target) || (d != v.npos && v.substr(d + 1) != "done"))
				return false;
			o.id = v.substr(0, a);
			o.done = d != v.npos;
			t.objectives.push_back(std::move(o));
		} else if (Field(line, "milestone", v)) {
			const auto a = v.find(' ');
			if (a == v.npos || (v.substr(a + 1) != "unlocked" && v.substr(a + 1) != "locked")) return false;
			if (v.substr(a + 1) == "unlocked") t.unlocked.emplace(v.substr(0, a));
		}
	}
	if (!state || !ValidSeason(t.season)) return false;
	out = std::move(t);
	return true;
}

struct ObjectiveView {
	uint64_t confirmed = 0;  // the league service's value (0 without a matching track)
	uint64_t value = 0;      // what the panel shows: the larger of confirmed and local, at most the target
	bool confirmedDone = false;
	bool done = false;
	auto Pending() const -> bool { return value > confirmed || (done && !confirmedDone); }
};
struct MilestoneView {
	bool confirmed = false;
	bool unlocked = false;
};
struct View {
	enum class State { Open, Reminder, Closed } state = State::Open;
	bool confirmed = false;  // a track of this catalog's season and revision
	int64_t left = 0;        // seconds to the cutoff while State::Reminder
	size_t done = 0, confirmedDone = 0;
	std::vector<ObjectiveView> objectives;
	std::vector<MilestoneView> milestones;
};

// The panel's numbers. `merged` holds both modes' facts (MergeModes); `track` may be null (offline, not yet confirmed).
// After the cutoff (state closed, or `end` passed) the track is read-only: only confirmed values count.
inline auto Evaluate(const Catalog& catalog, const Track* track, const Facts& merged, int64_t now) -> View {
	View v;
	const bool season = track && track->season == catalog.season;
	v.confirmed = season && track->revision == catalog.revision;
	const bool closed = season && (!track->open || (track->end > 0 && now >= track->end));
	v.state = closed ? View::State::Closed
	        : season && track->end > 0 && track->end - now <= RemindSeconds ? View::State::Reminder : View::State::Open;
	if (v.state == View::State::Reminder) v.left = track->end - now;
	for (const auto& o : catalog.objectives) {
		ObjectiveView ov;
		if (v.confirmed) {
			for (const auto& row : track->objectives) {
				if (row.id != o.id) continue;
				ov.confirmed = std::min(row.value, o.target);
				ov.confirmedDone = row.done || row.value >= o.target;
			}
		}
		std::vector<std::string_view> keys(o.facts.begin(), o.facts.end());
		const uint64_t local = closed ? 0 : std::min(GoalValue(o.kind, keys, merged), o.target);
		ov.value = std::max(local, ov.confirmed);
		ov.done = ov.confirmedDone || ov.value >= o.target;
		v.done += ov.done;
		v.confirmedDone += ov.confirmedDone;
		v.objectives.push_back(ov);
	}
	for (const auto& m : catalog.milestones)
		v.milestones.push_back({v.confirmed && track->unlocked.contains(m.id), v.done >= m.objectives});
	return v;
}

// Whole challenges done in `view` that `seen` does not hold yet; adds them. Only a whole challenge counts: a kill or a
// step inside one changes a value, never `done`, so it never shows a notice.
inline auto NewlyDone(const Catalog& catalog, const View& view, std::set<std::string, std::less<>>& seen) -> std::vector<size_t> {
	std::vector<size_t> out;
	for (size_t i = 0; i < catalog.objectives.size() && i < view.objectives.size(); ++i)
		if (view.objectives[i].done && seen.insert(catalog.objectives[i].id).second) out.push_back(i);
	return out;
}

// How each fact key is earned, in words the game localizes: monsters' and the first level's name string keys
// (season_catalog.py keys). `level` has no row: its objective says the level to reach.
struct How {
	const char* key;
	const char* monsters;  // monstats NameStr keys, '|' between
	const char* level;     // levels.txt LevelName key
	bool hell;
	const char* encounter;  // a clear's one-line name as a grouped target (season_catalog.py ENCOUNTERS); "" for the rest
};
inline constexpr How HowTable[] = {
#include "challenge_how.inc"
};

// Looks a game string key up (the plugin: LocalizationService, colour codes removed; the check: a fake).
using Lookup = std::function<std::string(std::string_view key)>;

// One fact in plain words: "Kill Waheed The Traitor in The Fall of Caldeum on Hell"; a `clear:` key is one solo
// encounter of all its monsters. As a target of a grouped objective (`target`) it drops "Kill " and " on Hell", which
// the group's first line says once. An unknown key shows as itself.
inline auto FactHow(std::string_view key, const Lookup& lookup, bool target = false) -> std::string {
	for (const auto& h : HowTable) {
		if (key != h.key) continue;
		if (target && *h.encounter) return h.encounter;  // an Uber target: the encounter, not its bosses or place
		std::vector<std::string> names;
		for (std::string_view rest = h.monsters; !rest.empty();) {
			const auto bar = rest.find('|');
			auto name = lookup(rest.substr(0, bar));
			if (std::find(names.begin(), names.end(), name) == names.end()) names.push_back(std::move(name));
			rest = bar == rest.npos ? std::string_view {} : rest.substr(bar + 1);
		}
		std::string text = target ? "" : "Kill ";
		for (size_t i = 0; i < names.size(); ++i)
			text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
		text += key.starts_with("clear:") ? " alone in " : " in ";
		text += lookup(h.level);
		if (h.hell && !target) text += " on Hell";
		return text;
	}
	return std::string(key);
}

inline auto HellOnly(std::string_view key) -> bool {
	for (const auto& h : HowTable)
		if (key == h.key) return h.hell;
	return false;
}

// One challenge row. Collapsed: the label, "value / target" and the check when confirmed done, else no mark (a
// pending row shows by its blue count, never the check). Expanded (`expandable` rows only): `details`, short lines for a narrow panel: the plain-language
// goal, then for a grouped objective (more than one fact) one indented line per target with this PC's progress on it.
struct Row {
	enum class Mark { Confirmed, Pending, Open } mark = Mark::Open;
	std::string label, count;
	bool pendingCount = false;  // the shown value is above the confirmed one: drawn blue
	// Only an `each` goal with more than one target opens (the map tiers, each Uber): its how-to, then each target's
	// name, green once that target is confirmed done. Every other row stays a single line.
	bool expandable = false;
	std::vector<std::string> details;
	std::vector<bool> confirmed;  // per detail line: a target confirmed done (drawn green)
};

inline auto Rows(const Catalog& catalog, const View& view, const Facts& merged, const Lookup& lookup) -> std::vector<Row> {
	std::vector<Row> out;
	const bool closed = view.state == View::State::Closed;
	for (size_t i = 0; i < catalog.objectives.size() && i < view.objectives.size(); ++i) {
		const auto& o = catalog.objectives[i];
		const auto& ov = view.objectives[i];
		Row row;
		row.label = o.label;
		row.count = std::to_string(ov.value) + " / " + std::to_string(o.target);
		row.mark = ov.confirmedDone ? Row::Mark::Confirmed : ov.done ? Row::Mark::Pending : Row::Mark::Open;
		row.pendingCount = ov.Pending();
		const auto n = std::to_string(o.target);
		if (o.kind == GoalKind::Reach) {
			row.details = {"Reach character level " + n + " in either mode"};
		} else if (o.facts.size() == 1) {
			row.details = {FactHow(o.facts[0], lookup), o.target == 1 ? "Once, in either mode" : n + " times, both modes added"};
		} else {
			const bool hell = std::ranges::all_of(o.facts, [](const std::string& f) { return HellOnly(f); });
			const std::string where = hell ? " on Hell" : "";
			// an each goal opens straight onto its targets (#3520: no lead-in); a total keeps its worded goal
			row.expandable = o.kind == GoalKind::Each;
			if (!row.expandable) row.details = {"Kill any of these" + where + ", " + n + " times, both modes added:"};
			row.confirmed.resize(row.details.size());
			// the track confirms objectives, not targets: one is confirmed when its objective is confirmed done and it
			// is done here, or when that objective needs every target
			const bool all = ov.confirmedDone && o.target == o.facts.size();
			for (const auto& f : o.facts) {
				auto line = "   " + FactHow(f, lookup, true);
				const auto it = merged.find(f);
				const uint64_t value = it == merged.end() ? 0 : it->second;
				// a total's targets show their counts (not shown: a total never opens); after the cutoff only
				// confirmed values count
				if (o.kind == GoalKind::Total && !closed) line += ": " + std::to_string(value);
				row.confirmed.push_back(o.kind == GoalKind::Each && (all || (value && ov.confirmedDone)));
				row.details.push_back(std::move(line));
			}
		}
		// an authored instruction replaces the worded first line; how often and each target stay. A row that opens
		// shows only its targets, so it keeps them.
		if (!o.instruction.empty() && !row.expandable) row.details[0] = o.instruction;
		row.confirmed.resize(row.details.size());
		out.push_back(std::move(row));
	}
	return out;
}

// The compact milestone line beside the totals: how many are unlocked (confirmed only), pending apart, and the next one.
// A game string as plain text: the panel styles its own colour. D2R hands strings over with its colour code as U+E07E
// and the code character (the string files' ÿc and the code turn into that), and the panel's font has no glyph for
// any private-use character: one of them makes the whole box fall back to another font and print "*4" (#3520).
// Drops U+E07E or ÿc with the code character after it, and any other private-use character.
inline auto PlainText(std::string_view text) -> std::string {
	std::string out;
	for (size_t i = 0; i < text.size();) {
		const auto c = static_cast<unsigned char>(text[i]);
		const size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
		const auto ch = text.substr(i, n);
		const bool code = ch == "\xEE\x81\xBE" || (ch == "\xC3\xBF" && text.substr(i + n, 1) == "c");
		const bool privateUse = n == 3 && (c == 0xEE || (c == 0xEF && static_cast<unsigned char>(text[i + 1]) < 0xA4));
		if (!code && !privateUse) {
			out.append(ch);
			i += n;
			continue;
		}
		i += n + (ch == "\xC3\xBF");  // the lead, and ÿc's c
		if (code && i < text.size()) {  // the code character
			const auto d = static_cast<unsigned char>(text[i]);
			i += d < 0x80 ? 1 : d >= 0xF0 ? 4 : d >= 0xE0 ? 3 : d >= 0xC0 ? 2 : 1;
		}
	}
	return out;
}

// Detail lines longer than `chars` broken at spaces, each piece keeping the line's indent: the panel's text boxes do not
// wrap, and the plugin sizes a row by its line count. shortcut: counts UTF-8 lead bytes, not glyph widths; Exocet at
// the panel's size runs about 9 px a character, so the plugin's limit leaves a margin.
inline auto Wrap(const std::vector<std::string>& lines, size_t chars) -> std::vector<std::string> {
	const auto width = [](std::string_view s) {
		return static_cast<size_t>(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; }));
	};
	std::vector<std::string> out;
	for (const auto& line : lines) {
		const auto indent = std::min(line.find_first_not_of(' '), line.size());
		std::string rest = line;
		while (width(rest) > chars) {
			size_t cut = std::string::npos;  // the last space that keeps the piece within `chars`
			for (auto at = rest.find(' ', indent); at != std::string::npos && width(std::string_view(rest).substr(0, at)) <= chars;
			     at = rest.find(' ', at + 1))
				cut = at;
			if (cut == std::string::npos) cut = rest.find(' ', indent);  // a word past the limit: whole on its own line
			if (cut == std::string::npos) break;
			out.push_back(rest.substr(0, cut));
			rest = std::string(indent, ' ') + rest.substr(cut + 1);
		}
		out.push_back(std::move(rest));
	}
	return out;
}

// The pause row's PanelManager:OpenPanel:core-rules/SeasonChallenges is also the message the loader's own openPanel
// sends, back through the same listener: run `open` only for the outer one and false for the nested one, so D2R opens
// the layout instead of the listener opening it again until the stack overflows (#3520).
template <class Open>
auto OpenOnce(bool& opening, Open&& open) -> bool {
	if (opening) return false;
	opening = true;
	open();
	opening = false;
	return true;
}

// The status line under the bar: only the cutoff reminder or the read-only closed season, else empty.
inline auto StatusText(const View& view) -> std::string {
	if (view.state == View::State::Closed) return "The season is over. This track is read-only.";
	if (view.state == View::State::Reminder) {
		char text[120];
		const auto hours = std::max<int64_t>(1, (view.left + 3599) / 3600);
		std::snprintf(text, sizeof(text), "The season ends in %lld hour%s. Save & Exit to confirm your progress.",
		              static_cast<long long>(hours), hours == 1 ? "" : "s");
		return text;
	}
	return {};  // routine, offline included: no banner; pending values show blue on their rows
}

}  // namespace pd2::alpha
