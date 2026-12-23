// core-rules: account appearance ownership (#3536), the looks, title and badge the signed-in account owns, read once at
// start from the launcher handoff (docs/features/cosmetic-rewards.md). Character choices stay in the player store;
// ownership only decides whether a stored choice may show or be equipped now, so losing it never rewrites a choice.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <mutex>
#include <shared_mutex>
#include <string_view>

namespace pd2::appearance {

constexpr std::string_view GenesisFootsteps = "genesis_footsteps";
constexpr std::string_view ArchangelsWake = "archangels_wake";
constexpr std::string_view AngelicFootprints = "angelic_footprints";
constexpr std::string_view AngelicWings = "angelic_wings";
// The looks this build can show. Other well-formed ids in a handoff are ignored.
constexpr std::string_view Looks[] = {GenesisFootsteps, AngelicFootprints, AngelicWings, ArchangelsWake};
constexpr int64_t Permanent = std::numeric_limits<int64_t>::max();  // `"until": null`
constexpr int64_t Missing = std::numeric_limits<int64_t>::min();     // not owned
constexpr size_t MaxIdSize = 32;
constexpr size_t MaxLooks = 256;  // more entries than this make the block invalid

// [a-z][a-z0-9_]{0,31}
constexpr auto ValidId(std::string_view id) noexcept -> bool {
	if (id.empty() || id.size() > MaxIdSize || id[0] < 'a' || id[0] > 'z') return false;
	for (const char c : id)
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
	return true;
}

// What a title id reads as before a name in chat; empty for an id this build does not know.
constexpr auto TitleText(std::string_view id) noexcept -> std::string_view {
	return id == "genesis_founder" ? "[Genesis Founder] " : std::string_view();
}

struct Grant {
	char id[MaxIdSize + 1] {};  // empty: none
	int64_t until = Missing;    // exclusive
};

struct Account {
	bool legacy = false;  // legacy Genesis grant: permanent, no window
	int64_t issued = 0, valid = 0;  // the v1 window [issued, valid); empty when there is no v1 block
	int64_t looks[std::size(Looks)] {Missing, Missing, Missing, Missing};
	Grant title, badge;

	auto Current(int64_t now) const noexcept -> bool { return issued <= now && now < valid; }
	auto Owns(std::string_view look, int64_t now) const noexcept -> bool {
		if (legacy) return look == GenesisFootsteps;
		if (!Current(now)) return false;
		for (size_t i = 0; i < std::size(Looks); ++i)
			if (look == Looks[i]) return now < looks[i];
		return false;
	}
	// The title or badge id while it holds, else empty.
	auto Shown(const Grant& g, int64_t now) const noexcept -> std::string_view {
		return !legacy && Current(now) && now < g.until ? std::string_view(g.id) : std::string_view();
	}
};

namespace detail {

// RFC 8259 syntax, strictly. Strings are validated but not decoded: a known key or id never needs an escape.
struct Json {
	std::string_view s;
	size_t i = 0;

	static constexpr auto Digit(char c) noexcept -> bool { return c >= '0' && c <= '9'; }
	auto At(size_t j) const noexcept -> char { return j < s.size() ? s[j] : '\0'; }
	void Ws() noexcept {
		while (At(i) == ' ' || At(i) == '\t' || At(i) == '\n' || At(i) == '\r') ++i;
	}
	auto Eat(char c) noexcept -> bool {
		Ws();
		if (i >= s.size() || s[i] != c) return false;
		++i;
		return true;
	}
	auto Word(std::string_view w) noexcept -> bool {
		Ws();
		if (s.substr(i, w.size()) != w) return false;
		i += w.size();
		return true;
	}
	// out is the raw text; escaped tells whether it holds an escape
	auto String(std::string_view& out, bool& escaped) noexcept -> bool {
		if (!Eat('"')) return false;
		const size_t start = i;
		escaped = false;
		for (; i < s.size() && s[i] != '"'; ++i) {
			if (static_cast<unsigned char>(s[i]) < 0x20) return false;
			if (s[i] != '\\') continue;
			escaped = true;
			const char e = At(++i);
			if (e == 'u') {
				for (int n = 0; n < 4; ++n) {
					const char h = At(++i);
					if (!Digit(h) && !(h >= 'a' && h <= 'f') && !(h >= 'A' && h <= 'F')) return false;
				}
			} else if (std::string_view("\"\\/bfnrt").find(e) == std::string_view::npos || !e) {
				return false;
			}
		}
		if (i >= s.size()) return false;
		out = s.substr(start, i - start);
		++i;
		return true;
	}
	auto Number() noexcept -> bool {
		Ws();
		if (At(i) == '-') ++i;
		if (At(i) == '0') ++i;
		else if (Digit(At(i))) while (Digit(At(i))) ++i;
		else return false;
		if (At(i) == '.') {
			if (!Digit(At(++i))) return false;
			while (Digit(At(i))) ++i;
		}
		if (At(i) == 'e' || At(i) == 'E') {
			if (At(i + 1) == '+' || At(i + 1) == '-') ++i;
			if (!Digit(At(++i))) return false;
			while (Digit(At(i))) ++i;
		}
		return true;
	}
	// a nonnegative JSON integer: no sign, fraction, exponent or leading zero
	auto Unsigned(int64_t& out) noexcept -> bool {
		Ws();
		size_t j = i;
		if (!Digit(At(j)) || (At(j) == '0' && Digit(At(j + 1)))) return false;
		int64_t value = 0;
		for (; Digit(At(j)); ++j) {
			const int digit = At(j) - '0';
			if (value > (std::numeric_limits<int64_t>::max() - digit) / 10) return false;
			value = value * 10 + digit;
		}
		if (At(j) == '.' || At(j) == 'e' || At(j) == 'E') return false;
		i = j;
		out = value;
		return true;
	}
	// member(key, escaped) reads the value
	template <class F> auto Members(F&& member) noexcept -> bool {
		if (!Eat('{')) return false;
		if (Eat('}')) return true;
		do {
			std::string_view key;
			bool escaped = false;
			if (!String(key, escaped) || !Eat(':') || !member(key, escaped)) return false;
		} while (Eat(','));
		return Eat('}');
	}
	template <class F> auto Elements(F&& element) noexcept -> bool {
		if (!Eat('[')) return false;
		if (Eat(']')) return true;
		do {
			if (!element()) return false;
		} while (Eat(','));
		return Eat(']');
	}
	auto Value(int depth = 0) noexcept -> bool {
		Ws();
		if (depth > 32) return false;
		std::string_view text;
		bool escaped = false;
		switch (At(i)) {
		case '"': return String(text, escaped);
		case '{': return Members([&](std::string_view, bool) { return Value(depth + 1); });
		case '[': return Elements([&] { return Value(depth + 1); });
		case 't': return Word("true");
		case 'f': return Word("false");
		case 'n': return Word("null");
		default: return Number();
		}
	}
	auto End() noexcept -> bool {
		Ws();
		return i == s.size();
	}
};

// Each known member once, none escaped; others are skipped.
template <size_t N> struct Seen {
	const std::string_view (&keys)[N];
	bool seen[N] {};
	// -1: skip it; -2: invalid (escaped or repeated)
	auto Find(std::string_view key, bool escaped) noexcept -> int {
		if (escaped) return -2;
		for (size_t n = 0; n < N; ++n)
			if (key == keys[n]) return seen[n] ? -2 : (seen[n] = true, static_cast<int>(n));
		return -1;
	}
	auto All() const noexcept -> bool {
		for (const bool b : seen)
			if (!b) return false;
		return true;
	}
};

// {"id": "<id>", "until": null | seconds}: both required, other members skipped
inline auto Entry(Json& j, std::string_view& id, int64_t& until) noexcept -> bool {
	static constexpr std::string_view Keys[] = {"id", "until"};
	Seen<2> seen {Keys};
	return j.Members([&](std::string_view key, bool escaped) {
		bool idEscaped = false;
		switch (seen.Find(key, escaped)) {
		case 0: return j.String(id, idEscaped) && !idEscaped && ValidId(id);
		case 1: return j.Word("null") ? (until = Permanent, true) : j.Unsigned(until);
		case -1: return j.Value();
		default: return false;
		}
	}) && seen.All();
}

// The v1 block; false leaves account untouched.
inline auto Block(std::string_view text, bool genesisFlag, Account& account) noexcept -> bool {
	static constexpr std::string_view Keys[] = {"version", "revision", "issued_at", "valid_until", "looks", "title", "badge"};
	Seen<7> seen {Keys};
	int64_t version = 0, revision = 0, issued = 0, valid = 0;  // revision: required, for the launcher
	std::string_view ids[MaxLooks];
	int64_t untils[MaxLooks];
	size_t count = 0;
	std::string_view titleId, badgeId;
	int64_t titleUntil = Missing, badgeUntil = Missing;
	Json block {text};
	const auto optionalEntry = [&](std::string_view& id, int64_t& until) {
		return block.Word("null") || Entry(block, id, until);
	};
	const bool ok = block.Members([&](std::string_view key, bool escaped) {
		switch (seen.Find(key, escaped)) {
		case 0: return block.Unsigned(version);
		case 1: return block.Unsigned(revision);
		case 2: return block.Unsigned(issued);
		case 3: return block.Unsigned(valid);
		case 4: return block.Elements([&] {
			if (count == MaxLooks || !Entry(block, ids[count], untils[count])) return false;
			for (size_t n = 0; n < count; ++n)
				if (ids[n] == ids[count]) return false;
			++count;
			return true;
		});
		case 5: return optionalEntry(titleId, titleUntil);
		case 6: return optionalEntry(badgeId, badgeUntil);
		case -1: return block.Value();
		default: return false;
		}
	}) && block.End() && seen.All();
	if (!ok || version != 1 || valid <= issued) return false;
	Account v1;
	v1.issued = issued;
	v1.valid = valid;
	for (size_t n = 0; n < count; ++n)
		for (size_t k = 0; k < std::size(Looks); ++k)
			if (ids[n] == Looks[k]) v1.looks[k] = untils[n];
	if (genesisFlag != (v1.looks[0] == Permanent)) return false;  // the legacy bool must agree with the look
	const auto set = [](Grant& g, std::string_view id, int64_t until) {
		if (id.empty()) return;
		id.copy(g.id, id.size());
		g.until = until;
	};
	set(v1.title, titleId, titleUntil);
	set(v1.badge, badgeId, badgeUntil);
	account = v1;
	return true;
}

}  // namespace detail

// The launcher handoff body: see docs/features/cosmetic-rewards.md. Malformed JSON, a non-object, `null` or an empty
// body own nothing. A valid version 1 block owns its looks only inside its window (Account::Owns checks every read);
// a stale one owns nothing at all. With no valid version 1 block, only `"genesis_footsteps": true` counts (legacy).
inline auto Parse(std::string_view body) noexcept -> Account {
	static constexpr std::string_view Keys[] = {"genesis_footsteps", "appearance"};
	detail::Seen<2> seen {Keys};
	detail::Json j {body};
	int genesis = -1;  // -1: absent or not a bool
	std::string_view block;
	const bool ok = j.Members([&](std::string_view key, bool escaped) {
		const int known = seen.Find(key, escaped);
		if (known == -2) return false;
		j.Ws();
		const size_t start = j.i;
		if (!j.Value()) return false;
		const std::string_view value = body.substr(start, j.i - start);
		if (known == 0) genesis = value == "true" ? 1 : value == "false" ? 0 : -1;
		if (known == 1) block = value;
		return true;
	}) && j.End();
	Account account;
	if (!ok) return account;
	if (!block.empty() && genesis >= 0 && detail::Block(block, genesis == 1, account)) return account;
	account.legacy = genesis == 1;
	return account;
}

// The handoff as the process received it: body is null when PD2R_ACCOUNT_APPEARANCE is absent. Only then does the
// standalone legacy flag (PD2R_GENESIS_FOOTSTEPS=1) count; it never overrides a body, even null, empty or stale.
inline auto Load(const std::string_view* body, bool legacyFlag) noexcept -> Account {
	if (body) return Parse(*body);
	Account account;
	account.legacy = legacyFlag;
	return account;
}

// The account this process reads (#3536, #3540). Readers copy the small snapshot under a shared lock and use their
// copy, so a publication never changes an account a reader holds. No allocation or I/O happens under the lock.
// Revision counts publications, so a cached choice can be read again when rights change.
inline std::atomic<uint64_t> Revision {0};
namespace detail {
struct Snapshot {
	std::shared_mutex lock;
	Account account;
	bool loaded = false;  // false until the launch handoff is read: owns nothing
};
inline auto Shared() noexcept -> Snapshot& {
	static Snapshot snapshot;
	return snapshot;
}
}  // namespace detail
inline void Publish(const Account& account) noexcept {
	auto& shared = detail::Shared();
	{
		std::unique_lock lock(shared.lock);
		shared.account = account;
		shared.loaded = true;
	}
	Revision.fetch_add(1);
}
inline void Unpublish() noexcept {  // back to "not read yet"
	auto& shared = detail::Shared();
	{
		std::unique_lock lock(shared.lock);
		shared.account = {};
		shared.loaded = false;
	}
	Revision.fetch_add(1);
}
// false (and out owns nothing) until a snapshot is published
inline auto Read(Account& out) noexcept -> bool {
	auto& shared = detail::Shared();
	std::shared_lock lock(shared.lock);
	out = shared.account;
	return shared.loaded;
}
// Network callbacks must leave the line plain rather than wait for the account refresh.
inline auto TryRead(Account& out) noexcept -> bool {
	auto& shared = detail::Shared();
	std::shared_lock lock(shared.lock, std::try_to_lock);
	if (!lock || !shared.loaded) return false;
	out = shared.account;
	return true;
}
inline auto Owns(std::string_view look, int64_t now) noexcept -> bool {
	Account account;
	return Read(account) && account.Owns(look, now);
}

}  // namespace pd2::appearance
