// Account appearance handoff (#3536): the agreed fixtures, expiry, malformed bodies and signed-out.
#include "account_appearance.h"

#include <cstdio>

using namespace pd2::appearance;

namespace {

int failures = 0;
void check(const char* label, bool ok) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}

constexpr char V1[] =
	R"({"genesis_footsteps":true,"appearance":{"version":1,"revision":12,"issued_at":1797789600,"valid_until":1797790500,)"
	R"("looks":[{"id":"genesis_footsteps","until":null},{"id":"angelic_footprints","until":null},)"
	R"({"id":"angelic_wings","until":null},{"id":"archangels_wake","until":null}],)"
	R"("title":{"id":"genesis_founder","until":null},"badge":{"id":"member_2","until":1800381600}}})";
constexpr int64_t Issued = 1797789600, Valid = 1797790500, BadgeEnd = 1800381600;

auto Empty(const Account& a) -> bool { return a.lookCount == 0 && !a.title.id[0] && !a.badge.id[0]; }

}  // namespace

int main() {
	// signed out: no handoff at all, or the JSON null
	check("absent", Empty(Parse("", Issued)));
	check("null", Empty(Parse("null", Issued)) && Empty(Parse(" null \n", Issued)));

	const Account legacy = Parse(R"({"genesis_footsteps":true})", Issued);
	check("legacy grants Genesis permanently", legacy.lookCount == 1 && legacy.Owns(GenesisFootsteps, Permanent - 1));
	check("legacy false owns nothing", Empty(Parse(R"({"genesis_footsteps":false})", Issued)));

	const Account v1 = Parse(V1, Issued);
	check("v1 looks", v1.lookCount == 4 && v1.Owns(GenesisFootsteps, Issued) && v1.Owns("angelic_footprints", Issued) &&
	                      v1.Owns("angelic_wings", Issued) && v1.Owns("archangels_wake", Issued));
	check("v1 title and badge", v1.title.Holds("genesis_founder", Issued) && v1.badge.Holds("member_2", Issued));
	check("until is exclusive", v1.badge.Holds("member_2", BadgeEnd - 1) && !v1.badge.Holds("member_2", BadgeEnd));
	check("permanent outlives the window", v1.Owns("angelic_wings", BadgeEnd * 10));
	check("unknown or empty ids match nothing", !v1.Owns("not_a_look", Issued) && !v1.Owns("", Issued));

	// the window is [issued_at, valid_until): outside it only the legacy flag counts
	check("valid_until - 1 accepted", Parse(V1, Valid - 1).lookCount == 4);
	for (const int64_t now : {Issued - 1, Valid}) {
		const Account stale = Parse(V1, now);
		check("stale block keeps only the legacy flag",
		      stale.lookCount == 1 && stale.Owns(GenesisFootsteps, now) && !stale.Owns("angelic_wings", now) &&
		      !stale.title.id[0] && !stale.badge.id[0]);
	}
	const char* future = R"({"appearance":{"version":2,"issued_at":0,"valid_until":9999999999,"looks":[{"id":"angelic_wings","until":null}]}})";
	check("an unknown version owns nothing", Empty(Parse(future, 5)));

	const Account expiring = Parse(
		R"({"appearance":{"version":1,"issued_at":10,"valid_until":20,"looks":[{"id":"angelic_wings","until":15},)"
		R"({"id":"some_future_look","until":null,"extra":[1,{"a":"b"}]}],"title":null,"badge":null,"future":{"x":-1.5e3}}})",
		12);
	check("expiry, unknown ids and members", expiring.lookCount == 2 && expiring.Owns("angelic_wings", 14) &&
	                                           !expiring.Owns("angelic_wings", 15) && expiring.Owns("some_future_look", 99) &&
	                                           !expiring.title.id[0] && !expiring.badge.id[0]);
	check("a duplicate keeps the later end",
	      Parse(R"({"genesis_footsteps":true,"appearance":{"version":1,"issued_at":0,"valid_until":9,)"
	            R"("looks":[{"id":"genesis_footsteps","until":3}]}})", 1).Owns(GenesisFootsteps, 100));
	check("an id too long to store is skipped",
	      Parse(R"({"appearance":{"version":1,"issued_at":0,"valid_until":9,"looks":[{"id":")"
	            R"(aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","until":null}]}})", 1).lookCount == 0);

	// malformed bodies own nothing, the legacy flag included
	for (const char* bad : {
		     R"({"genesis_footsteps":true)",
		     R"({"genesis_footsteps":"true"})",
		     R"({"genesis_footsteps":1})",
		     R"({"genesis_footsteps":true} trailing)",
		     R"([{"genesis_footsteps":true}])",
		     R"({"genesis_footsteps":true,})",
		     R"({"genesis_footsteps":true,"appearance":[]})",
		     R"({"genesis_footsteps":true,"appearance":{"version":"1"}})",
		     R"({"genesis_footsteps":true,"appearance":{"version":1,"issued_at":1.5}})",
		     R"({"genesis_footsteps":true,"appearance":{"version":1,"looks":[{"id":"angelic_wings"}]}})",
		     R"({"genesis_footsteps":true,"appearance":{"version":1,"looks":[{"until":null}]}})",
		     R"({"genesis_footsteps":true,"appearance":{"version":1,"looks":[{"id":7,"until":null}]}})",
		     R"({"genesis_footsteps":true,"appearance":{"version":1,"issued_at":99999999999999999999}})",
		     R"({"genesis_footsteps":true,"x":"unterminated})",
		     R"({"genesis_footsteps":true,"x":[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]})",
		 })
		check(bad, Empty(Parse(bad, Issued)));

	// the process-wide account: none read yet owns nothing
	check("no account", !Owns(GenesisFootsteps, Issued));
	Current = &v1;
	check("current account", Owns("archangels_wake", Issued));
	Current = nullptr;
	return failures == 0 ? 0 : 1;
}
