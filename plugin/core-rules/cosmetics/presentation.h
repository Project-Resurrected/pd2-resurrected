// core-rules: verified player presentation (#3540). A guest's account looks reach peers only through a presentation
// the account service signed for this game, this join and this character (docs/features/cosmetic-rewards.md).
// The host checks the proof against trust roots pinned in this build, binds its join token to the real connected
// slot, and shows only the looks it allows while it holds. Pure state: no game, network or pipe here.
#pragma once

#include "account_appearance.h"
#include "player_store.h"
#include "monocypher-ed25519.h"  // Monocypher 4.0.2, pinned in plugin/CMakeLists.txt

#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace pd2::presentation {

using Slot = std::array<uint8_t, 16>;  // the host's admission ticket of one connected guest
constexpr size_t MaxText = 1024;       // wire bound of one presentation
constexpr size_t MaxToken = 64, MinToken = 16;
constexpr size_t MaxName = 15;          // D2R character names
constexpr int64_t MaxLifetime = 600;    // seconds one presentation may hold
constexpr int64_t MaxGame = 24 * 3600;  // seconds one game token may hold
constexpr size_t MaxSlots = 16, MaxSpent = 64;
constexpr size_t MaxListed = 16;        // look ids one presentation may list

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

// The roots this build trusts: live mode only. The live service's public key is pinned here once it is published;
// until then no presentation verifies and every guest's account looks stay off. Test keys live in the checks only.
inline constexpr Trust Pinned {"live", nullptr, 0};

// [A-Za-z0-9_-]{16,64}
constexpr auto ValidToken(std::string_view t) noexcept -> bool {
	if (t.size() < MinToken || t.size() > MaxToken) return false;
	for (const char c : t)
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
	return true;
}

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

struct Presentation {
	char game[MaxToken + 1] {}, player[MaxToken + 1] {}, character[MaxName + 1] {};
	int64_t issued = 0, expires = 0;
	uint32_t looks = 0;  // bit k: appearance::Looks[k]; ids this build does not know are kept out
	char title[appearance::MaxIdSize + 1] {}, badge[appearance::MaxIdSize + 1] {};  // empty: none (#3542 draws them)

	auto Holds(int64_t now) const noexcept -> bool { return issued <= now && now < expires; }
	auto Has(std::string_view look) const noexcept -> bool {
		for (size_t k = 0; k < std::size(appearance::Looks); ++k)
			if (look == appearance::Looks[k]) return (looks >> k) & 1;
		return false;
	}
};

namespace detail {

// A string a signer writes without escapes: printable ASCII except `"` and `\`.
inline auto Plain(std::string_view s, size_t max) noexcept -> bool {
	if (s.empty() || s.size() > max) return false;
	for (const char c : s)
		if (c < 0x20 || c > 0x7e || c == '"' || c == '\\') return false;
	return true;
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

}  // namespace detail

// Parse one presentation and check its proof against trust. Every member exactly once, nothing else, no escapes;
// the signed text is rebuilt from the parsed fields, so any other spelling of the same values fails the proof.
// Returns false and leaves out alone unless the proof holds. Times and binding are the caller's checks.
inline auto Verify(std::string_view text, const Trust& trust, Presentation& out) noexcept -> bool {
	using appearance::detail::Json;
	using appearance::detail::Seen;
	if (text.size() > MaxText || trust.mode.empty()) return false;
	static constexpr std::string_view Keys[] = {"version", "binding", "character", "issued_at", "expires_at", "looks",
	                                            "title", "badge", "proof"};
	Seen<9> seen {Keys};
	Json j {text};
	int64_t version = 0, issued = 0, expires = 0;
	std::string_view game, player, character, title, badge, proof, listed[MaxListed];
	size_t count = 0;
	const auto plain = [&](std::string_view& s, size_t max) {
		bool escaped = false;
		return j.String(s, escaped) && !escaped && detail::Plain(s, max);
	};
	const auto optionalId = [&](std::string_view& s) {
		return j.Word("null") || (plain(s, appearance::MaxIdSize) && appearance::ValidId(s));
	};
	const bool ok = j.Members([&](std::string_view key, bool escaped) {
		switch (seen.Find(key, escaped)) {
		case 0: return j.Unsigned(version);
		case 1: {
			static constexpr std::string_view Binding[] = {"game", "player"};
			Seen<2> inner {Binding};
			return j.Members([&](std::string_view k, bool e) {
				switch (inner.Find(k, e)) {
				case 0: return plain(game, MaxToken) && ValidToken(game);
				case 1: return plain(player, MaxToken) && ValidToken(player);
				default: return false;
				}
			}) && inner.All();
		}
		case 2: return plain(character, MaxName);
		case 3: return j.Unsigned(issued);
		case 4: return j.Unsigned(expires);
		case 5: return j.Elements([&] {
			if (count == MaxListed || !plain(listed[count], appearance::MaxIdSize) || !appearance::ValidId(listed[count])) return false;
			for (size_t n = 0; n < count; ++n)
				if (listed[n] == listed[count]) return false;
			return ++count, true;
		});
		case 6: return optionalId(title);
		case 7: return optionalId(badge);
		case 8: return plain(proof, 200);
		default: return false;  // unknown members are not signed: refuse them
		}
	}) && j.End() && seen.All();
	if (!ok || version != 1) return false;

	const size_t dot = proof.find('.');
	if (dot == std::string_view::npos) return false;
	const std::string_view keyId = proof.substr(0, dot);
	const Key* key = nullptr;
	for (size_t k = 0; k < trust.count; ++k)
		if (trust.keys[k].id == keyId) key = &trust.keys[k];
	std::array<uint8_t, 32> pub {};
	std::array<uint8_t, 64> sig {};
	if (!key || !Base64Url(key->key, pub) || !Base64Url(proof.substr(dot + 1), sig)) return false;

	char signed_[MaxText + 128];
	detail::Writer w {signed_, sizeof(signed_)};
	w.Raw("pd2r-presentation-v1 "), w.Raw(trust.mode), w.Raw(" "), w.Raw(keyId), w.Raw("\n");
	w.Raw("{\"badge\":"), w.Opt(badge);
	w.Raw(",\"binding\":{\"game\":"), w.Str(game), w.Raw(",\"player\":"), w.Str(player), w.Raw("}");
	w.Raw(",\"character\":"), w.Str(character);
	w.Raw(",\"expires_at\":"), w.Num(expires);
	w.Raw(",\"issued_at\":"), w.Num(issued);
	w.Raw(",\"looks\":[");
	for (size_t n = 0; n < count; ++n) {
		if (n) w.Raw(",");
		w.Str(listed[n]);
	}
	w.Raw("],\"title\":"), w.Opt(title);
	w.Raw(",\"version\":1}");
	if (!w.Ok() ||
	    crypto_ed25519_check(sig.data(), pub.data(), reinterpret_cast<const uint8_t*>(signed_), w.n) != 0)
		return false;

	Presentation p;
	game.copy(p.game, game.size());
	player.copy(p.player, player.size());
	character.copy(p.character, character.size());
	title.copy(p.title, title.size());
	badge.copy(p.badge, badge.size());
	p.issued = issued;
	p.expires = expires;
	for (size_t n = 0; n < count; ++n)
		for (size_t k = 0; k < std::size(appearance::Looks); ++k)
			if (listed[n] == appearance::Looks[k]) p.looks |= 1u << k;
	out = p;
	return true;
}

// D2R names compare case-insensitively.
inline auto SameName(std::string_view a, std::string_view b) noexcept -> bool {
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
		if (lower(a[i]) != lower(b[i])) return false;
	}
	return true;
}

enum class Result { Accepted, NoGame, Invalid, WrongGame, Forged, Stale, Replay, Reused, Full };

// The host's view of one game. A join token binds to the first slot that presents it and stays spent until the game
// ends, so neither another slot nor the same character after leaving can use it again.
class Host {
public:
	// The game token the host's companion issued. A game holds at most MaxGame seconds.
	auto Open(std::string_view game, int64_t expiresAt, int64_t now) noexcept -> bool {
		*this = {};
		if (!ValidToken(game) || expiresAt <= now || expiresAt - now > MaxGame) return false;
		game.copy(game_, game.size());
		expires_ = expiresAt;
		return true;
	}
	void Close() noexcept { *this = {}; }
	auto Game(int64_t now) const noexcept -> std::string_view { return game_[0] && now < expires_ ? game_ : ""; }

	// slot: the real connected sender; name: the character name the game gives that slot.
	auto Offer(const Slot& slot, std::string_view name, std::string_view text, int64_t now, const Trust& trust) noexcept
	    -> Result {
		if (Game(now).empty()) return Result::NoGame;
		Presentation p;
		if (!Verify(text, trust, p)) return Result::Invalid;
		if (std::string_view(p.game) != game_) return Result::WrongGame;
		if (!SameName(p.character, name)) return Result::Forged;
		if (!p.Holds(now) || p.expires - p.issued > MaxLifetime) return Result::Stale;
		Entry* entry = Find(slot);
		if (entry) {
			if (std::string_view(entry->shown.player) != p.player) return Result::Reused;
			if (p.issued <= entry->shown.issued) return Result::Replay;
			entry->shown = p;
			return Result::Accepted;
		}
		for (size_t i = 0; i < spentCount_; ++i)
			if (std::string_view(spent_[i].data()) == p.player) return Result::Reused;
		Entry* free = nullptr;
		for (auto& e : entries_)
			if (!e.used) { free = &e; break; }
		if (!free || spentCount_ == MaxSpent) return Result::Full;
		std::memcpy(spent_[spentCount_++].data(), p.player, sizeof(p.player));
		*free = {true, slot, p};
		return Result::Accepted;
	}

	// The slot left: its token stays spent.
	void Leave(const Slot& slot) noexcept {
		if (Entry* e = Find(slot)) *e = {};
	}

	// The accepted presentation while it and the game hold, else null: an expired one shows no account look.
	auto Shown(const Slot& slot, int64_t now) const noexcept -> const Presentation* {
		const Entry* e = Find(entries_, slot);
		return e && !Game(now).empty() && e->shown.Holds(now) ? &e->shown : nullptr;
	}
	auto Allows(const Slot& slot, std::string_view look, int64_t now) const noexcept -> bool {
		const Presentation* p = Shown(slot, now);
		return p && p->Has(look);
	}

private:
	struct Entry {
		bool used = false;
		Slot slot {};
		Presentation shown;
	};
	template <class Entries> static auto Find(Entries& entries, const Slot& slot) noexcept -> decltype(&entries[0]) {
		for (auto& e : entries)
			if (e.used && e.slot == slot) return &e;
		return nullptr;
	}
	auto Find(const Slot& slot) noexcept -> Entry* { return Find(entries_, slot); }
	char game_[MaxToken + 1] {};
	int64_t expires_ = 0;
	std::array<Entry, MaxSlots> entries_ {};
	std::array<std::array<char, MaxToken + 1>, MaxSpent> spent_ {};
	size_t spentCount_ = 0;
};

// The account look a footsteps choice needs; empty for an ordinary choice, which this check never gates.
constexpr auto FootstepsLook(int choice) noexcept -> std::string_view {
	using persistence::FootstepsChoice;
	return choice == FootstepsChoice::Genesis ? appearance::GenesisFootsteps
	     : choice == FootstepsChoice::Angelic ? appearance::AngelicFootprints : std::string_view();
}
// Whether a guest's account footsteps choice shows now: only with a held presentation that lists it.
inline auto Shows(const Host& host, const Slot& slot, int footsteps, int64_t now) noexcept -> bool {
	const auto look = FootstepsLook(footsteps);
	return !look.empty() && host.Allows(slot, look, now);
}

}  // namespace pd2::presentation
