// core-rules: account appearance ownership (#3536), the looks, title and badge the signed-in account owns, read once at start
// from the launcher handoff (docs/features/cosmetic-rewards.md). Character choices stay in the player store; ownership
// only decides whether a stored choice may show or be equipped now, so losing it never rewrites a choice.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace pd2::appearance {

constexpr std::string_view GenesisFootsteps = "genesis_footsteps";
constexpr int64_t Permanent = std::numeric_limits<int64_t>::max();  // JSON `"until": null`

struct Grant {
	char id[48] {};  // empty: none
	int64_t until = Permanent;  // Unix seconds, exclusive
	auto Holds(std::string_view look, int64_t now) const noexcept -> bool {
		return !look.empty() && look == id && now < until;
	}
};

struct Account {
	static constexpr size_t MaxLooks = 64;
	Grant looks[MaxLooks];
	size_t lookCount = 0;
	Grant title, badge;

	static auto Set(Grant& grant, std::string_view id, int64_t until) noexcept -> bool {
		if (id.empty() || id.size() >= sizeof(grant.id)) return false;  // longer than any id this build knows
		grant = {};
		id.copy(grant.id, id.size());
		grant.until = until;
		return true;
	}
	void Add(std::string_view id, int64_t until) noexcept {
		for (size_t i = 0; i < lookCount; ++i)
			if (looks[i].Holds(id, std::numeric_limits<int64_t>::min())) {
				if (until > looks[i].until) looks[i].until = until;
				return;
			}
		if (lookCount < MaxLooks && Set(looks[lookCount], id, until)) ++lookCount;
	}
	auto Owns(std::string_view look, int64_t now) const noexcept -> bool {
		for (size_t i = 0; i < lookCount; ++i)
			if (looks[i].Holds(look, now)) return true;
		return false;
	}
};

namespace detail {

// Just enough JSON for the handoff: strict syntax, unknown members skipped.
struct Json {
	std::string_view s;
	size_t i = 0;

	void Ws() noexcept {
		while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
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
	// shortcut: a string with an escape reads as empty (no known key or id has one), escapes are not decoded.
	auto String(std::string_view& out) noexcept -> bool {
		if (!Eat('"')) return false;
		const size_t start = i;
		bool escaped = false;
		for (; i < s.size() && s[i] != '"'; ++i) {
			if (static_cast<unsigned char>(s[i]) < 0x20) return false;
			if (s[i] == '\\') {
				escaped = true;
				if (++i >= s.size()) return false;
			}
		}
		if (i >= s.size()) return false;
		out = escaped ? std::string_view {} : s.substr(start, i - start);
		++i;
		return true;
	}
	auto Integer(int64_t& out) noexcept -> bool {
		Ws();
		size_t j = i;
		const bool negative = j < s.size() && s[j] == '-';
		if (negative) ++j;
		if (j >= s.size() || s[j] < '0' || s[j] > '9') return false;
		int64_t value = 0;
		for (; j < s.size() && s[j] >= '0' && s[j] <= '9'; ++j) {
			const int digit = s[j] - '0';
			if (value > (std::numeric_limits<int64_t>::max() - digit) / 10) return false;
			value = value * 10 + digit;
		}
		if (j < s.size() && (s[j] == '.' || s[j] == 'e' || s[j] == 'E')) return false;
		i = j;
		out = negative ? -value : value;
		return true;
	}
	template <class F> auto Members(F&& member) noexcept -> bool {
		if (!Eat('{')) return false;
		if (Eat('}')) return true;
		do {
			std::string_view key;
			if (!String(key) || !Eat(':') || !member(key)) return false;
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
	auto Skip(int depth = 0) noexcept -> bool {
		Ws();
		if (i >= s.size() || depth > 16) return false;
		std::string_view text;
		switch (s[i]) {
		case '"': return String(text);
		case '{': return Members([&](std::string_view) { return Skip(depth + 1); });
		case '[': return Elements([&] { return Skip(depth + 1); });
		case 't': return Word("true");
		case 'f': return Word("false");
		case 'n': return Word("null");
		default: {
			const size_t start = i;
			while (i < s.size() && std::string_view("+-.eE0123456789").find(s[i]) != std::string_view::npos) ++i;
			return i > start;
		}
		}
	}
	auto End() noexcept -> bool {
		Ws();
		return i == s.size();
	}
	// {"id": "...", "until": null | seconds}; both members required
	auto Entry(std::string_view& id, int64_t& until) noexcept -> bool {
		bool hasId = false, hasUntil = false;
		return Members([&](std::string_view key) {
			if (key == "id") return hasId = String(id);
			if (key == "until") return hasUntil = Word("null") ? (until = Permanent, true) : Integer(until);
			return Skip();
		}) && hasId && hasUntil;
	}
};

}  // namespace detail

// The launcher handoff body. Absent, empty or `null` (signed out) and any malformed body own nothing. The legacy
// `"genesis_footsteps": true` stays a permanent grant. The `appearance` block counts only as version 1 and only when
// `now` lies in [issued_at, valid_until); its unknown ids cost a slot but match nothing.
inline auto Parse(std::string_view body, int64_t now) noexcept -> Account {
	struct Entry {
		std::string_view id;
		int64_t until;
	};
	Entry looks[Account::MaxLooks];
	size_t lookCount = 0;
	Entry title {}, badge {};
	bool genesis = false, block = false;
	int64_t version = 0, issued = 0, valid = 0;
	detail::Json j {body};
	const auto entry = [&](Entry& e) { return j.Word("null") || j.Entry(e.id, e.until); };
	const auto readBlock = [&] {
		if (j.Word("null")) return true;
		block = true;
		return j.Members([&](std::string_view key) {
			if (key == "version") return j.Integer(version);
			if (key == "issued_at") return j.Integer(issued);
			if (key == "valid_until") return j.Integer(valid);
			if (key == "title") return entry(title);
			if (key == "badge") return entry(badge);
			if (key == "looks") return j.Elements([&] {
				Entry e {};
				if (!j.Entry(e.id, e.until)) return false;
				if (lookCount < Account::MaxLooks) looks[lookCount++] = e;
				return true;
			});
			return j.Skip();
		});
	};
	const bool ok = j.Members([&](std::string_view key) {
		if (key == "genesis_footsteps") {
			genesis = j.Word("true");
			return genesis || j.Word("false");
		}
		if (key == "appearance") return readBlock();
		return j.Skip();
	}) && j.End();
	Account account;
	if (!ok) return account;
	if (genesis) account.Add(GenesisFootsteps, Permanent);
	if (block && version == 1 && issued <= now && now < valid) {
		for (size_t n = 0; n < lookCount; ++n) account.Add(looks[n].id, looks[n].until);
		Account::Set(account.title, title.id, title.until);
		Account::Set(account.badge, badge.id, badge.until);
	}
	return account;
}

// The account this process reads; null until the handoff is read (owns nothing).
inline std::atomic<const Account*> Current {nullptr};
inline auto Owns(std::string_view look, int64_t now) noexcept -> bool {
	const Account* account = Current.load();
	return account && account->Owns(look, now);
}

}  // namespace pd2::appearance
