// Verified player presentation (#3540): the lead's neutral fixture, then a throwaway key signs each case so the host's
// real Offer path sees new guest looks, same-name spoofs, expiry, replay, reuse, rejoin, tampering and legacy displays.
// The fixture key is for tests only: no build trusts it.
#include "cosmetics/presentation.h"
#include "cosmetics/choices.h"

#include <cstdio>
#include <string>
#include <tuple>

using namespace pd2::presentation;

namespace {

int failures = 0;
void check(const char* label, bool ok) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}

// The neutral presentation-proof-v1 fixture, verified by the lead.
constexpr Key FixtureKeys[] = {{"fixture-1", "avkEWoYVAP_2gE_irndmeppIQ0D-z5aVsEJXdxs2in0"}};
constexpr Trust FixtureTrust {"test", FixtureKeys, 1};
const std::string Fixture =
	R"({"version":1,"binding":{"game":"Qm9hcmQtZ2FtZS10b2tlbi0x","player":"am9pbi10b2tlbi1leGFtcGxlLTE"},)"
	R"("character":"Example","issued_at":1797789600,"expires_at":1797790200,)"
	R"("looks":["genesis_footsteps","angelic_wings"],"title":"genesis_founder","badge":"member_2",)"
	R"("proof":"fixture-1.n2K0zS_1eTzF7NIsNdnvDKWOPhaXDa9C0BT0D450HTmSg8o6DvB9t91wYc1OkhB9OzhNmLfJGlZoUioLognxBQ"})";
constexpr char FixtureGame[] = "Qm9hcmQtZ2FtZS10b2tlbi0x";
constexpr int64_t Issued = 1797789600, Expires = 1797790200;

auto Replace(std::string text, const std::string& from, const std::string& to) -> std::string {
	const size_t at = text.find(from);
	if (at == std::string::npos) {
		std::printf("FAIL fixture lacks %s\n", from.c_str());
		++failures;
		return text;
	}
	return text.replace(at, from.size(), to);
}

auto Encode(const uint8_t* data, size_t size) -> std::string {
	static constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	std::string out;
	uint32_t acc = 0;
	int bits = 0;
	for (size_t i = 0; i < size; ++i) {
		acc = (acc << 8) | data[i];
		for (bits += 8; bits >= 6; bits -= 6) out += Alphabet[(acc >> (bits - 6)) & 63];
	}
	if (bits) out += Alphabet[(acc << (6 - bits)) & 63];
	return out;
}

// A local signer, written independently of Verify's rebuild: sorted keys, compact.
struct Signer {
	uint8_t secret[64], pub[32];
	std::string pubText;
	Key key;
	Trust trust;
	explicit Signer(uint8_t fill) {
		uint8_t seed[32];
		for (auto& b : seed) b = fill;
		crypto_ed25519_key_pair(secret, pub, seed);
		pubText = Encode(pub, sizeof(pub));
		key = {"local-1", pubText};
		trust = {"test", &key, 1};
	}
	auto Sign(const std::string& game, const std::string& player, const std::string& name, int64_t issued, int64_t expires,
	          const std::string& looks, const char* mode = "test") const -> std::string {
		const std::string body = "{\"badge\":null,\"binding\":{\"game\":\"" + game + "\",\"player\":\"" + player +
		                         "\"},\"character\":\"" + name + "\",\"expires_at\":" + std::to_string(expires) +
		                         ",\"issued_at\":" + std::to_string(issued) + ",\"looks\":[" + looks +
		                         "],\"title\":\"genesis_founder\",\"version\":1}";
		const std::string text = std::string("pd2r-presentation-v1 ") + mode + " local-1\n" + body;
		uint8_t sig[64];
		crypto_ed25519_sign(sig, secret, reinterpret_cast<const uint8_t*>(text.data()), text.size());
		return body.substr(0, body.size() - 1) + ",\"proof\":\"local-1." + Encode(sig, sizeof(sig)) + "\"}";
	}
};

constexpr Slot SlotA {1}, SlotB {2}, SlotA2 {3};
constexpr char Game[] = "game-token-abcdefgh";
constexpr char JoinA[] = "join-token-aaaaaaaa", JoinB[] = "join-token-bbbbbbbb", JoinA2[] = "join-token-a2a2a2a2";
constexpr int64_t Now = 1800000000;

void FixtureCases() {
	Presentation p;
	check("fixture verifies", Verify(Fixture, FixtureTrust, p));
	check("fixture fields", std::string_view(p.character) == "Example" && p.issued == Issued && p.expires == Expires &&
	                        p.Has("genesis_footsteps") && p.Has("angelic_wings") && !p.Has("angelic_footprints") &&
	                        std::string_view(p.title) == "genesis_founder" && std::string_view(p.badge) == "member_2" &&
	                        std::string_view(p.player) == "am9pbi10b2tlbi1leGFtcGxlLTE");
	// another spelling of the same members still rebuilds the signed text
	check("fixture whitespace and order",
	      Verify(" {\"proof\":\"fixture-1.n2K0zS_1eTzF7NIsNdnvDKWOPhaXDa9C0BT0D450HTmSg8o6DvB9t91wYc1OkhB9OzhNmLfJGlZoUioLognxBQ\","
	             "\"badge\" : \"member_2\", \"title\":\"genesis_founder\",\"looks\":[\"genesis_footsteps\",\"angelic_wings\"],"
	             "\"expires_at\":1797790200,\"issued_at\":1797789600,\"character\":\"Example\",\"binding\":{\"player\":"
	             "\"am9pbi10b2tlbi1leGFtcGxlLTE\",\"game\":\"Qm9hcmQtZ2FtZS10b2tlbi0x\"},\"version\":1} ", FixtureTrust, p));
	constexpr Trust Live {"live", FixtureKeys, 1};
	constexpr Trust NoKeys {"test", nullptr, 0};
	check("live mode refuses a test proof", !Verify(Fixture, Live, p));
	check("an unpinned key refuses", !Verify(Fixture, NoKeys, p));
	for (const auto& [label, from, to] : {
	         std::tuple {"added look", R"("angelic_wings"])", R"("angelic_wings","archangels_wake"])"},
	         std::tuple {"other character", R"("Example")", R"("Exampl")"},
	         std::tuple {"later expiry", "1797790200", "1797790201"},
	         std::tuple {"other player token", "am9pbi10b2tlbi1leGFtcGxlLTE", "am9pbi10b2tlbi1leGFtcGxlLTI"},
	         std::tuple {"no title", R"("genesis_founder")", "null"},
	         std::tuple {"unknown member", R"("version":1,)", R"("version":1,"extra":1,)"},
	         std::tuple {"repeated member", R"("version":1,)", R"("version":1,"version":1,)"},
	         std::tuple {"escaped name", R"("Example")", R"("Ex\u0061mple")"},
	         std::tuple {"version 2", R"("version":1,)", R"("version":2,)"},
	         std::tuple {"unknown key id", "fixture-1.", "fixture-2."},
	         std::tuple {"short token", "Qm9hcmQtZ2FtZS10b2tlbi0x", "short"},
	         std::tuple {"padded signature", "ognxBQ\"", "ognxBQ==\""},
	         std::tuple {"bad signature", "n2K0zS_1", "n2K0zS_2"}}) {
		check(label, !Verify(Replace(Fixture, from, to), FixtureTrust, p));
	}
	check("oversized", !Verify(Fixture + std::string(MaxText, ' '), FixtureTrust, p));

	Host host;
	check("fixture game opens", host.Open(FixtureGame, Issued + 3600, Issued));
	check("fixture accepted on its slot", host.Offer(SlotA, "example", Fixture, Issued + 1, FixtureTrust) == Result::Accepted);
	check("fixture shows wings", host.Allows(SlotA, "angelic_wings", Issued + 1) && !host.Allows(SlotB, "angelic_wings", Issued + 1));
}

void HostCases() {
	const Signer s(7);
	const Signer other(9);
	Host host;
	const std::string a1 = s.Sign(Game, JoinA, "Alpha", Now - 10, Now + 500, R"("angelic_footprints")");
	check("no game yet", host.Offer(SlotA, "Alpha", a1, Now, s.trust) == Result::NoGame);
	check("a game over 24h refuses", !host.Open(Game, Now + MaxGame + 1, Now));
	check("a bad game token refuses", !host.Open("short", Now + 100, Now));
	check("game opens", host.Open(Game, Now + MaxGame, Now));

	// a newly equipped guest look appears on the correct player
	check("new guest accepted", host.Offer(SlotA, "Alpha", a1, Now, s.trust) == Result::Accepted);
	check("look on the right slot", host.Allows(SlotA, "angelic_footprints", Now) && !host.Allows(SlotA, "genesis_footsteps", Now));
	check("no look on another slot", !host.Allows(SlotB, "angelic_footprints", Now));
	check("title kept for #3542", host.Shown(SlotA, Now) && std::string_view(host.Shown(SlotA, Now)->title) == "genesis_founder");

	// another key, another mode, another game
	check("untrusted signer", host.Offer(SlotB, "Beta", other.Sign(Game, JoinB, "Beta", Now, Now + 100, ""), Now, s.trust) == Result::Invalid);
	check("live-mode proof in a test build", host.Offer(SlotB, "Beta", s.Sign(Game, JoinB, "Beta", Now, Now + 100, "", "live"), Now, s.trust) == Result::Invalid);
	check("other game", host.Offer(SlotB, "Beta", s.Sign("game-token-zzzzzzzz", JoinB, "Beta", Now, Now + 100, ""), Now, s.trust) == Result::WrongGame);

	// same-name spoof: B claims A's name, or replays A's presentation
	check("forged name", host.Offer(SlotB, "Beta", s.Sign(Game, JoinB, "Alpha", Now, Now + 100, R"("angelic_footprints")"), Now, s.trust) == Result::Forged);
	check("replayed on another slot", host.Offer(SlotB, "Alpha", a1, Now, s.trust) == Result::Reused);
	check("spoof shows nothing", !host.Shown(SlotB, Now));

	// stale and over-long
	check("expired", host.Offer(SlotB, "Beta", s.Sign(Game, JoinB, "Beta", Now - 200, Now, ""), Now, s.trust) == Result::Stale);
	check("not yet issued", host.Offer(SlotB, "Beta", s.Sign(Game, JoinB, "Beta", Now + 5, Now + 100, ""), Now, s.trust) == Result::Stale);
	check("over 600s", host.Offer(SlotB, "Beta", s.Sign(Game, JoinB, "Beta", Now, Now + 601, ""), Now, s.trust) == Result::Stale);
	check("B still unbound after rejections", host.Offer(SlotB, "Beta", s.Sign(Game, JoinB, "Beta", Now, Now + 300, ""), Now, s.trust) == Result::Accepted);

	// refresh: same token, later issue; replay of the old one refuses
	check("replay of the same", host.Offer(SlotA, "Alpha", a1, Now, s.trust) == Result::Replay);
	const std::string a2 = s.Sign(Game, JoinA, "Alpha", Now + 100, Now + 700, R"("angelic_footprints","genesis_footsteps")");
	check("refresh accepted", host.Offer(SlotA, "Alpha", a2, Now + 100, s.trust) == Result::Accepted);
	check("refresh adds a look", host.Allows(SlotA, "genesis_footsteps", Now + 100));
	check("older one after refresh", host.Offer(SlotA, "Alpha", s.Sign(Game, JoinA, "Alpha", Now + 50, Now + 600, ""), Now + 100, s.trust) == Result::Replay);
	check("refresh with another token", host.Offer(SlotA, "Alpha", s.Sign(Game, JoinA2, "Alpha", Now + 101, Now + 600, ""), Now + 101, s.trust) == Result::Reused);

	// expiry turns account looks off without a new message
	check("shown before expiry", host.Allows(SlotA, "genesis_footsteps", Now + 699));
	check("off at expiry", !host.Allows(SlotA, "genesis_footsteps", Now + 700) && !host.Shown(SlotA, Now + 700));

	// leaving keeps the token spent; a rejoin needs a fresh one
	host.Leave(SlotA);
	check("left slot shows nothing", !host.Shown(SlotA, Now + 200));
	const std::string again = s.Sign(Game, JoinA, "Alpha", Now + 200, Now + 700, R"("angelic_footprints")");
	check("rejoin with a spent token", host.Offer(SlotA2, "Alpha", again, Now + 200, s.trust) == Result::Reused);
	check("rejoin on the old slot", host.Offer(SlotA, "Alpha", again, Now + 200, s.trust) == Result::Reused);
	check("rejoin with a fresh token", host.Offer(SlotA2, "Alpha", s.Sign(Game, JoinA2, "Alpha", Now + 200, Now + 700, R"("angelic_footprints")"), Now + 200, s.trust) == Result::Accepted);

	// game end forgets everything; the next game starts clean
	check("game expiry hides looks", !host.Shown(SlotA2, Now + MaxGame));
	host.Close();
	check("closed", !host.Shown(SlotA2, Now + 201) && host.Offer(SlotA2, "Alpha", a2, Now + 201, s.trust) == Result::NoGame);
}

void DisplayCases() {
	using pd2::playtime::CosmeticChoices;
	using pd2::persistence::FootstepsChoice;
	const auto display = [](int footsteps) {
		CosmeticChoices c;
		c.aura = 2;
		c.portal = 1;
		c.footsteps = footsteps;
		char text[sizeof(CosmeticChoices::Message)];
		return std::string(text, c.Display(text));
	};
	const std::string genesis = display(FootstepsChoice::Genesis), angelic = display(FootstepsChoice::Angelic),
	                  plain = display(FootstepsChoice::Chronicle);
	const auto footsteps = [](const std::string& t) { return CosmeticChoices::DisplayedFootsteps(t.data(), static_cast<uint32_t>(t.size())); };
	check("genesis travels", footsteps(genesis) == FootstepsChoice::Genesis);
	check("angelic travels", footsteps(angelic) == FootstepsChoice::Angelic);
	check("ordinary display", footsteps(plain) == -1 && plain.size() == sizeof("aura-display 0 0 0"));
	check("legacy genesis message", footsteps(std::string("aura-display 2 1 0 1", sizeof("aura-display 2 1 0 1"))) == FootstepsChoice::Genesis);
	check("unknown footsteps code", footsteps(std::string("aura-display 2 1 0 9", sizeof("aura-display 2 1 0 9"))) == 0);
	// #3540: Wings travels in a sixth field beside any footsteps; without it the shorter forms are unchanged.
	using pd2::persistence::BackChoice;
	const auto worn = [](int steps, int back) {
		CosmeticChoices c;
		c.aura = 2;
		c.portal = 1;
		c.footsteps = steps;
		c.back = back;
		char text[sizeof(CosmeticChoices::Message)];
		return std::string(text, c.Display(text));
	};
	const auto back = [](const std::string& t) { return CosmeticChoices::DisplayedBack(t.data(), static_cast<uint32_t>(t.size())); };
	const std::string wings = worn(FootstepsChoice::Chronicle, BackChoice::Wings), both = worn(FootstepsChoice::Angelic, BackChoice::Wings);
	check("wings alone", wings == std::string("aura-display 2 1 0 0 1", sizeof(CosmeticChoices::Message)) &&
	                     back(wings) == BackChoice::Wings && footsteps(wings) == -1);
	check("wings beside angelic", back(both) == BackChoice::Wings && footsteps(both) == FootstepsChoice::Angelic);
	check("no wings keeps the shorter forms", worn(FootstepsChoice::Angelic, BackChoice::None) == angelic &&
	      worn(FootstepsChoice::Chronicle, BackChoice::None) == plain && back(angelic) == BackChoice::None &&
	      back(plain) == BackChoice::None);
	check("malformed wings field", back(std::string("aura-display 2 1 0 0 2", sizeof(CosmeticChoices::Message))) == 0 &&
	      back(std::string("aura-display 2 1 0 9 1", sizeof(CosmeticChoices::Message))) == 0);

	// unsigned account looks never show; earned choices are not account looks
	const Signer s(7);
	Host host;
	host.Open(Game, Now + 3600, Now);
	check("legacy guest without proof", !Shows(host, SlotA, FootstepsChoice::Genesis, Now));
	check("ordinary choice untouched", !Shows(host, SlotA, FootstepsChoice::Chronicle, Now));
	host.Offer(SlotA, "Alpha", s.Sign(Game, JoinA, "Alpha", Now, Now + 300, R"("angelic_footprints")"), Now, s.trust);
	check("verified angelic shows", Shows(host, SlotA, FootstepsChoice::Angelic, Now));
	check("unlisted genesis filtered", !Shows(host, SlotA, FootstepsChoice::Genesis, Now));
}

}  // namespace

int main() {
#ifndef PD2R_PRESENTATION_TEST_TRUST
	std::array<uint8_t, 32> pinned {};
	check("release trust is exactly the live key", Pinned.mode == "live" && Pinned.count == 1 && Pinned.keys[0].id == "live-1" &&
	      Pinned.keys[0].key == "mFDgNE0iFc6oIVMIt697NJ7vnrHmzT1KSf89fmkK_kA" && Base64Url(Pinned.keys[0].key, pinned));
#endif
	FixtureCases();
	HostCases();
	DisplayCases();
	if (failures) return 1;
	std::printf("presentation_check: ok\n");
	return 0;
}
