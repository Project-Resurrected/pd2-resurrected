// core-rules, core-ui: the signed account grant (#3602), what an account owns in every Resurrected mod, checked without a
// connection. Any mod can take this header unchanged: it needs only the standard library and Monocypher 4.0.2, and
// knows no game state and no look ids. Its inputs are the public keys the build trusts and the device check; a mod asks
// Grant::Owns for the ids it can draw. core-ui uses only the JSON reader.
// Format: docs/features/cosmetic-rewards.md#account-grant.
#pragma once

#include "monocypher-ed25519.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <string_view>

namespace resurrected {

constexpr size_t MaxGrant = 2048;  // bytes of one grant
constexpr size_t MaxLooks = 16;
constexpr size_t MaxIdSize = 32;
constexpr int64_t ClockSkew = 300;  // a timed entry holds this long before its grant was issued
constexpr int64_t Permanent = std::numeric_limits<int64_t>::max();  // `"until": null`
constexpr int64_t Missing = std::numeric_limits<int64_t>::min();     // no entry

// [a-z][a-z0-9_]{0,31}
constexpr auto ValidId(std::string_view id) noexcept -> bool {
	if (id.empty() || id.size() > MaxIdSize || id[0] < 'a' || id[0] > 'z') return false;
	for (const char c : id)
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
	return true;
}

struct Entry {
	char id[MaxIdSize + 1] {};  // empty: none
	int64_t until = Missing;    // exclusive
};

struct Grant {
	int64_t revision = -1;  // -1: no grant
	int64_t issued = 0;
	Entry looks[MaxLooks] {};
	Entry title, badge;

	// A permanent entry holds whatever the clock says; a timed one from the issue (less the skew) to its own end.
	auto Holds(int64_t until, int64_t now) const noexcept -> bool {
		return until == Permanent || (issued - ClockSkew <= now && now < until);
	}
	auto Owns(std::string_view look, int64_t now) const noexcept -> bool {
		for (const Entry& e : looks)
			if (look == e.id) return Holds(e.until, now);
		return false;
	}
	// The title or badge id while it holds, else empty.
	auto Shown(const Entry& e, int64_t now) const noexcept -> std::string_view {
		return Holds(e.until, now) ? std::string_view(e.id) : std::string_view();
	}
};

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

// The public keys a build trusts. Never taken from a peer; mode is part of the signed text.
struct Key {
	std::string_view id;
	std::string_view key;  // base64url, unpadded, 32 bytes
};
struct Trust {
	std::string_view mode;  // "live" or "test"
	const Key* keys = nullptr;
	size_t count = 0;
};

// Unpadded base64url into exactly out.size() bytes; false on any other length, padding or stray bits.
template <size_t N> auto Base64Url(std::string_view in, std::array<uint8_t, N>& out) noexcept -> bool {
	if (in.size() != (N * 4 + 2) / 3) return false;
	uint32_t acc = 0;
	int bits = 0;
	size_t n = 0;
	for (const char c : in) {
		int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
		      : c == '-' ? 62 : c == '_' ? 63 : -1;
		if (v < 0) return false;
		acc = (acc << 6) | static_cast<uint32_t>(v);
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out[n++] = static_cast<uint8_t>(acc >> bits);
		}
	}
	return n == N && (acc & ((1u << bits) - 1)) == 0;
}

// A string a signer writes without escapes: printable ASCII except `"` and `\`.
inline auto Plain(std::string_view s, size_t max) noexcept -> bool {
	if (s.empty() || s.size() > max) return false;
	for (const char c : s)
		if (c < 0x20 || c > 0x7e || c == '"' || c == '\\') return false;
	return true;
}

// A JSON string a signer writes: plain, and never escaped.
inline auto PlainString(Json& j, std::string_view& s, size_t max) noexcept -> bool {
	bool escaped = false;
	return j.String(s, escaped) && !escaped && Plain(s, max);
}

struct Writer {
	char* out;
	size_t cap, n = 0;
	void Raw(std::string_view s) noexcept {
		if (n + s.size() > cap) n = cap + 1;  // overflow: the caller rejects
		else std::memcpy(out + n, s.data(), s.size()), n += s.size();
	}
	void Str(std::string_view s) noexcept { Raw("\""), Raw(s), Raw("\""); }
	void Num(int64_t v) noexcept {
		char digits[24];
		size_t k = sizeof(digits);
		do digits[--k] = static_cast<char>('0' + v % 10), v /= 10; while (v);
		Raw({digits + k, sizeof(digits) - k});
	}
	void Opt(std::string_view s) noexcept { s.empty() ? Raw("null") : Str(s); }
	auto Ok() const noexcept -> bool { return n <= cap; }
};

// Whether proof, "<key_id>.<signature>", signs what body writes after the line "<domain> <mode> <key_id>" under a
// pinned key. The domain keeps one kind of signed text from standing in for another.
template <class Body>
auto Signed(std::string_view proof, const Trust& trust, std::string_view domain, Body&& body) noexcept -> bool {
	const size_t dot = proof.find('.');
	if (dot == std::string_view::npos || trust.mode.empty()) return false;
	const std::string_view keyId = proof.substr(0, dot);
	const Key* key = nullptr;
	for (size_t k = 0; k < trust.count; ++k)
		if (trust.keys[k].id == keyId) key = &trust.keys[k];
	std::array<uint8_t, 32> pub {};
	std::array<uint8_t, 64> sig {};
	if (!key || !Base64Url(key->key, pub) || !Base64Url(proof.substr(dot + 1), sig)) return false;
	char text[MaxGrant + 128];
	Writer w {text, sizeof(text)};
	w.Raw(domain), w.Raw(" "), w.Raw(trust.mode), w.Raw(" "), w.Raw(keyId), w.Raw("\n");
	body(w);
	return w.Ok() && crypto_ed25519_check(sig.data(), pub.data(), reinterpret_cast<const uint8_t*>(text), w.n) == 0;
}

using DeviceKey = std::array<uint8_t, 64>;  // X || Y of an ECDSA P-256 public key
using DeviceProof = bool (*)(const DeviceKey&) noexcept;  // whether this device holds the private half

// The launcher made this key for the current Windows user, not exportable. ProveDevice only opens it: it signs fresh
// random bytes and checks the signature under pub. No key, or another one: false. It blocks, for about 4 ms the first
// time in a process and 1 ms after.
constexpr wchar_t DeviceKeyName[] = L"Project Resurrected account device";
auto ProveDevice(const DeviceKey& pub, const wchar_t* keyName) noexcept -> bool;
inline auto ProveDevice(const DeviceKey& pub) noexcept -> bool { return ProveDevice(pub, DeviceKeyName); }

enum class GrantResult { Verified, Invalid, OtherDevice };

// Checks the exact text, then the proof under trust, then that this device holds the key the grant names. out changes
// only when the result is Verified. Whether an entry holds now is Grant::Holds, asked on every read.
inline auto VerifyGrant(std::string_view text, const Trust& trust, DeviceProof device, Grant& out) noexcept
    -> GrantResult {
	if (text.size() > MaxGrant) return GrantResult::Invalid;
	struct Item {
		std::string_view id;  // empty: null
		int64_t until = Missing;
	};
	static constexpr std::string_view Keys[] = {"version", "device", "revision", "issued_at", "looks", "title", "badge", "proof"};
	Seen<8> seen {Keys};
	Json j {text};
	int64_t version = 0, revision = 0, issued = 0;
	std::string_view deviceText, proof;
	Item looks[MaxLooks], title, badge;
	size_t count = 0;
	const auto entry = [&](Item& e) {
		static constexpr std::string_view Members[] = {"id", "until"};
		Seen<2> inner {Members};
		return j.Members([&](std::string_view key, bool escaped) {
			switch (inner.Find(key, escaped)) {
			case 0: return PlainString(j, e.id, MaxIdSize) && ValidId(e.id);
			case 1: return j.Word("null") ? (e.until = Permanent, true) : j.Unsigned(e.until);
			default: return false;
			}
		}) && inner.All();
	};
	const bool ok = j.Members([&](std::string_view key, bool escaped) {
		switch (seen.Find(key, escaped)) {
		case 0: return j.Unsigned(version);
		case 1: return PlainString(j, deviceText, 86);
		case 2: return j.Unsigned(revision);
		case 3: return j.Unsigned(issued);
		case 4: return j.Elements([&] {
			if (count == MaxLooks || !entry(looks[count])) return false;
			for (size_t n = 0; n < count; ++n)
				if (looks[n].id == looks[count].id) return false;
			return ++count, true;
		});
		case 5: return j.Word("null") || entry(title);
		case 6: return j.Word("null") || entry(badge);
		case 7: return PlainString(j, proof, 200);
		default: return false;  // unknown members are not signed: refuse them
		}
	}) && j.End() && seen.All();
	DeviceKey key {};
	if (!ok || version != 1 || !Base64Url(deviceText, key)) return GrantResult::Invalid;
	if (!Signed(proof, trust, "resurrected-grant-v1", [&](Writer& w) {
		const auto write = [&](const Item& e) {
			if (e.id.empty()) return w.Raw("null");
			w.Raw("{\"id\":"), w.Str(e.id), w.Raw(",\"until\":");
			e.until == Permanent ? w.Raw("null") : w.Num(e.until);
			w.Raw("}");
		};
		w.Raw("{\"badge\":"), write(badge);
		w.Raw(",\"device\":"), w.Str(deviceText);
		w.Raw(",\"issued_at\":"), w.Num(issued);
		w.Raw(",\"looks\":[");
		for (size_t n = 0; n < count; ++n) {
			if (n) w.Raw(",");
			write(looks[n]);
		}
		w.Raw("],\"revision\":"), w.Num(revision);
		w.Raw(",\"title\":"), write(title);
		w.Raw(",\"version\":1}");
	    })) return GrantResult::Invalid;
	if (!device(key)) return GrantResult::OtherDevice;

	Grant grant;
	grant.revision = revision;
	grant.issued = issued;
	const auto set = [](Entry& to, const Item& e) {
		e.id.copy(to.id, sizeof(to.id) - 1);
		to.until = e.until;
	};
	for (size_t n = 0; n < count; ++n) set(grant.looks[n], looks[n]);
	set(grant.title, title);
	set(grant.badge, badge);
	out = grant;
	return GrantResult::Verified;
}

}  // namespace resurrected
