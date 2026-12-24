// The signed account grant (#3602): the service's own fixture, then a throwaway key signs each case for tampering, limits,
// domains and clocks, and one real Windows device key round trip under a temporary name. No build trusts these keys.
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <ncrypt.h>

#include "account_appearance.h"
#include "cosmetics/presentation.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>

using namespace resurrected;
using namespace pd2::appearance;
using pd2::presentation::Pinned;

namespace {

int failures = 0;
void check(const char* label, bool ok) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}

auto AnyDevice(const DeviceKey&) noexcept -> bool { return true; }
auto NoDevice(const DeviceKey&) noexcept -> bool { return false; }

// The service's neutral grant-proof-v1 fixture, byte for byte what it signs and sends.
constexpr Key FixtureKeys[] = {{"fixture-1", "avkEWoYVAP_2gE_irndmeppIQ0D-z5aVsEJXdxs2in0"}};
constexpr Trust FixtureTrust {"test", FixtureKeys, 1};
constexpr char FixtureDevice[] = "88owpYltb0p_LZNY0nhDbK51iuRbWJwrfokWx_q1nF93mIQa_23INeuUMA-e8p0wdItSQDCc7UZCRGVqkV0rcA";
const std::string Fixture =
	R"({"version":1,"device":"88owpYltb0p_LZNY0nhDbK51iuRbWJwrfokWx_q1nF93mIQa_23INeuUMA-e8p0wdItSQDCc7UZCRGVqkV0rcA",)"
	R"("revision":12,"issued_at":1797789600,"looks":[{"id":"genesis_footsteps","until":null},)"
	R"({"id":"angelic_wings","until":1800381600}],"title":{"id":"genesis_founder","until":null},)"
	R"("badge":{"id":"member_2","until":1800381600},)"
	R"("proof":"fixture-1.R31KZd0oXnqsvYclz4tVlPeUFoXu20IYQVyONSnrFVFBKlF1vaJ9FISGc_5sliT0NpaUDaha2FtEyVUSZTQ9Bw"})";
constexpr int64_t Issued = 1797789600, End = 1800381600;

// The same service key signs a presentation; its proof is no grant.
const std::string Presented =
	R"({"version":1,"binding":{"game":"Qm9hcmQtZ2FtZS10b2tlbi0x","player":"am9pbi10b2tlbi1leGFtcGxlLTE"},)"
	R"("character":"Example","issued_at":1797789600,"expires_at":1797790200,)"
	R"("looks":["genesis_footsteps","angelic_wings"],"title":"genesis_founder","badge":"member_2",)"
	R"("proof":"fixture-1.n2K0zS_1eTzF7NIsNdnvDKWOPhaXDa9C0BT0D450HTmSg8o6DvB9t91wYc1OkhB9OzhNmLfJGlZoUioLognxBQ"})";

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

struct Signer {
	uint8_t secret[64] {}, pub[32] {};
	std::string pubText;
	Key key;
	Trust trust;
	Signer() {
		uint8_t seed[32];
		for (auto& b : seed) b = 7;
		crypto_ed25519_key_pair(secret, pub, seed);
		pubText = Encode(pub, sizeof(pub));
		key = {"check-1", pubText};
		trust = {"test", &key, 1};
	}
	// body: the compact sorted text without its proof
	auto Sign(const std::string& body, const char* line = "resurrected-grant-v1 test check-1\n", const char* id = "check-1") const -> std::string {
		const std::string text = line + body;
		uint8_t sig[64];
		crypto_ed25519_sign(sig, secret, reinterpret_cast<const uint8_t*>(text.data()), text.size());
		return body.substr(0, body.size() - 1) + ",\"proof\":\"" + id + "." + Encode(sig, sizeof(sig)) + "\"}";
	}
	static auto Body(const std::string& looks, const std::string& device = FixtureDevice) -> std::string {
		return "{\"badge\":null,\"device\":\"" + device + "\",\"issued_at\":1000,\"looks\":[" + looks + "],\"revision\":3,\"title\":null,\"version\":1}";
	}
};
const Signer signer;

auto Verified(const std::string& text, const Trust& trust = signer.trust) -> bool {
	Account a;
	return VerifyGrant(text, trust, AnyDevice, a) == GrantResult::Verified;
}
// Refused before the device is asked, and out stays as it was.
auto Refused(const std::string& text, const Trust& trust) -> bool {
	Account a;
	a.revision = 99;
	const DeviceProof never = [](const DeviceKey&) noexcept -> bool {
		++failures;
		std::printf("FAIL the device was asked for an unproven grant\n");
		return true;
	};
	return VerifyGrant(text, trust, never, a) == GrantResult::Invalid && a.revision == 99 && !a.Owns(GenesisFootsteps, Issued);
}

void FixtureCases() {
	Account a;
	check("the service's fixture verifies", VerifyGrant(Fixture, FixtureTrust, AnyDevice, a) == GrantResult::Verified);
	check("its revision and issue", a.revision == 12 && a.issued == Issued);
	check("only its looks", a.Owns(GenesisFootsteps, Issued) && a.Owns(AngelicWings, Issued) && !a.Owns(AngelicFootprints, Issued) &&
	                            !a.Owns(ArchangelsWake, Issued) && !a.Owns("not_a_look", Issued));
	check("its title and badge", a.Shown(a.title, Issued) == "genesis_founder" && a.Shown(a.badge, Issued) == "member_2");
	for (const int64_t now : {int64_t {0}, Issued - 86400 * 365, End, End * 2})
		check("a permanent entry holds whatever the clock says",
		      a.Owns(GenesisFootsteps, now) && a.Shown(a.title, now) == "genesis_founder" && !a.Owns(AngelicWings, now) &&
		          a.Shown(a.badge, now).empty());
	check("a timed entry holds from the issue less the skew to its end",
	      !a.Owns(AngelicWings, Issued - 301) && a.Owns(AngelicWings, Issued - 300) && a.Owns(AngelicWings, End - 1) &&
	          !a.Shown(a.badge, End - 1).empty() && a.Shown(a.badge, Issued - 301).empty());
	check("another spelling of the same values", Verified(Replace(Fixture, R"({"version":1,)", "{ \"version\" : 1 ,\n"), FixtureTrust));

	Account other;
	other.revision = 99;
	check("a grant copied to another device", VerifyGrant(Fixture, FixtureTrust, NoDevice, other) == GrantResult::OtherDevice &&
	                                              other.revision == 99 && !other.Owns(GenesisFootsteps, Issued));
	check("a real device check refuses it too: this device never held that key",
	      VerifyGrant(Fixture, FixtureTrust, ProveDevice, other) == GrantResult::OtherDevice);

	for (const auto& [from, to] : std::initializer_list<std::pair<std::string, std::string>> {
		     {R"("version":1)", R"("version":2)"},
		     {"88owp", "98owp"},
		     {R"("revision":12)", R"("revision":13)"},
		     {R"("issued_at":1797789600)", R"("issued_at":1797789601)"},
		     {R"("id":"genesis_footsteps")", R"("id":"angelic_footprints")"},
		     {R"("angelic_wings","until":1800381600)", R"("angelic_wings","until":null)"},
		     {R"("angelic_wings","until":1800381600)", R"("angelic_wings","until":1900000000)"},
		     {R"({"id":"genesis_footsteps","until":null},)", ""},
		     {R"({"id":"genesis_footsteps","until":null})", R"({"id":"archangels_wake","until":null},{"id":"genesis_footsteps","until":null})"},
		     {R"("title":{"id":"genesis_founder","until":null})", R"("title":null)"},
		     {"genesis_founder", "genesis_flounder"},
		     {R"("id":"member_2")", R"("id":"member_3")"},
		     {R"("member_2","until":1800381600)", R"("member_2","until":null)"},
		     {"fixture-1.R31K", "fixture-1.S31K"},
		     {"fixture-1.", "fixture-2."},
		     {"fixture-1.", "fixture-1"},
		     {R"(Q9Bw")", R"(Q9Bw==")"},
		     {R"(Q9Bw")", R"(Q9Bx")"},
		     // the exact shape: every member once, nothing else, no escapes
		     {R"({"version":1,)", "{"},
		     {R"("revision":12,)", ""},
		     {R"("revision":12)", R"("revision":12,"revision":12)"},
		     {R"("revision":12)", R"("revision":12,"valid_until":1900000000)"},
		     {R"("revision":12)", R"("revision":12.0)"},
		     {R"("genesis_footsteps","until":null)", R"("genesis_footsteps","until":null,"note":1)"},
		     {R"("genesis_footsteps","until":null)", R"("genesis_footsteps")"},
		     {"genesis_footsteps", R"(genesis\u005ffootsteps)"},
		     {R"("looks")", R"("look\u0073")"},
		 })
		check(("tampered: " + to).c_str(), Refused(Replace(Fixture, from, to), FixtureTrust));
	for (size_t n = 0; n < Fixture.size(); n += 7) check("truncated", Refused(Fixture.substr(0, n), FixtureTrust));
	check("text after the grant", Refused(Fixture + "x", FixtureTrust));
	for (const char* body : {
		     "", "null", "true", R"({"error":"unavailable"})", R"({"genesis_footsteps":true})",
		     R"({"genesis_footsteps":true,"appearance":{"version":1,"revision":12,"issued_at":1797789600,"valid_until":1797790500,)"
		     R"("looks":[{"id":"genesis_footsteps","until":null}],"title":null,"badge":null}})",
		 })
		check("an unsigned body is no grant", Refused(body, FixtureTrust));
	check("a presentation's proof is no grant", Refused(Presented, FixtureTrust));

	constexpr Trust live {"live", FixtureKeys, 1};
	constexpr Key renamed[] = {{"fixture-2", FixtureKeys[0].key}};
	check("another mode", Refused(Fixture, live));
	check("an unknown key id", Refused(Fixture, {"test", renamed, 1}));
	check("this build's own roots refuse the fixture", Refused(Fixture, Pinned));
	check("no trust, no grant", Refused(Fixture, {}));
}

void SignedCases() {
	check("signed", Verified(signer.Sign(Signer::Body(""))));
	const std::string wings = Signer::Body(R"({"id":"angelic_wings","until":null})");
	check("a grant signed as a presentation", Refused(signer.Sign(wings, "pd2r-presentation-v1 test check-1\n"), signer.trust));
	check("a grant signed under another first word", Refused(signer.Sign(wings, "pd2r-grant-v1 test check-1\n"), signer.trust));
	check("a grant signed for another mode", Refused(signer.Sign(wings, "resurrected-grant-v1 live check-1\n"), signer.trust));
	check("another signer under a known key id", Refused(signer.Sign(wings, "resurrected-grant-v1 test fixture-1\n", "fixture-1"), FixtureTrust));

	const auto many = [](int count) {
		std::string looks;
		for (int n = 0; n < count; ++n) looks += (n ? ",{\"id\":\"future_look_" : "{\"id\":\"future_look_") + std::to_string(n) + "\",\"until\":null}";
		return signer.Sign(Signer::Body(looks));
	};
	check("16 looks, ids this build does not know ignored", Verified(many(16)));
	check("17 looks", Refused(many(17), signer.trust));
	check("a look twice", Refused(signer.Sign(Signer::Body(R"({"id":"angelic_wings","until":5},{"id":"angelic_wings","until":null})")), signer.trust));
	check("an invalid id", Refused(signer.Sign(Signer::Body(R"({"id":"Angelic","until":null})")), signer.trust));
	check("a device that is not 64 bytes", Refused(signer.Sign(Signer::Body("", std::string(FixtureDevice).substr(1))), signer.trust));
	const std::string text = signer.Sign(wings);
	check("2048 bytes at most", Verified(text + std::string(MaxGrant - text.size(), ' ')) &&
	                                Refused(text + std::string(MaxGrant + 1 - text.size(), ' '), signer.trust));
}

// The one real key: made here under a unique name, deleted here. The production check never makes one.
std::wstring g_keyName;
void DeviceCase() {
	g_keyName = L"PD2R check " + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
	const DeviceProof prove = [](const DeviceKey& pub) noexcept -> bool { return ProveDevice(pub, g_keyName.c_str()); };
	DeviceKey pub {};
	check("no key: no proof", !prove(pub));
	NCRYPT_PROV_HANDLE provider = 0;
	NCRYPT_KEY_HANDLE key = 0, absent = 0;
	check("provider", NCryptOpenStorageProvider(&provider, MS_KEY_STORAGE_PROVIDER, 0) == ERROR_SUCCESS);
	check("the check itself makes no key", NCryptOpenKey(provider, &absent, g_keyName.c_str(), 0, NCRYPT_SILENT_FLAG) != ERROR_SUCCESS);
	// the fixture's own device key: its private scalar is the SHA-256 of this text
	uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + 96] {};
	const BCRYPT_ECCKEY_BLOB header {BCRYPT_ECDSA_PRIVATE_P256_MAGIC, 32};
	char seed[] = "pd2r device fixture, test only";
	std::memcpy(blob, &header, sizeof(header));
	check("fixture device", Base64Url(FixtureDevice, pub));
	std::memcpy(blob + sizeof(header), pub.data(), pub.size());
	const bool made = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<uint8_t*>(seed), sizeof(seed) - 1,
	                             blob + sizeof(header) + 64, 32) == 0 &&
	                  NCryptCreatePersistedKey(provider, &key, BCRYPT_ECDSA_P256_ALGORITHM, g_keyName.c_str(), 0, 0) == ERROR_SUCCESS &&
	                  NCryptSetProperty(key, BCRYPT_ECCPRIVATE_BLOB, blob, sizeof(blob), NCRYPT_SILENT_FLAG) == ERROR_SUCCESS &&
	                  NCryptFinalizeKey(key, NCRYPT_SILENT_FLAG) == ERROR_SUCCESS;
	check("temporary device key", made);
	if (made) {
		Account a;
		check("the service's fixture verifies on its own device", VerifyGrant(Fixture, FixtureTrust, prove, a) == GrantResult::Verified &&
		                                                              a.Owns(AngelicWings, Issued));
		DeviceKey swapped = pub;  // no point of the curve
		std::swap(swapped[0], swapped[63]);
		check("a device that is no key", !prove(swapped));
		// a valid key, P-256's base point
		const std::string other = signer.Sign(Signer::Body("", "axfR8uEsQkf4vOblY6RA8ncDfYEt6zOg9KE5RdiYwpZP40Li_hp_m47n60p8D54WK84zV2sxXs7LtkBoN79R9Q"));
		check("another device's grant", VerifyGrant(other, signer.trust, prove, a) == GrantResult::OtherDevice && a.Owns(AngelicWings, Issued));
		const auto start = std::chrono::steady_clock::now();
		for (int n = 0; n < 50; ++n) check("repeated proof", prove(pub));
		std::printf("device proof: %.2f ms each\n",
		            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 50);
		check("deleted", NCryptDeleteKey(key, NCRYPT_SILENT_FLAG) == ERROR_SUCCESS);  // frees the handle
		check("a deleted key proves nothing", !prove(pub));
	} else if (key) {
		NCryptDeleteKey(key, NCRYPT_SILENT_FLAG);
	}
	if (provider) NCryptFreeObject(provider);
}

}  // namespace

int main() {
	FixtureCases();
	SignedCases();
	DeviceCase();
	std::printf("account_grant_check: %d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}
