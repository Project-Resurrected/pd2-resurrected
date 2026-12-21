// Account appearance handoff (#3536): the agreed fixtures, the window, expiry, precedence, malformed and signed out.
#include "account_appearance.h"

#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>

using namespace pd2::appearance;

namespace {

int failures = 0;
void check(const char* label, bool ok) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}

constexpr int64_t Issued = 1797789600, Valid = 1797790500, BadgeEnd = 1800381600;
const std::string V1 =
	R"({"genesis_footsteps":true,"appearance":{"version":1,"revision":12,"issued_at":1797789600,"valid_until":1797790500,)"
	R"("looks":[{"id":"genesis_footsteps","until":null},{"id":"angelic_footprints","until":null},)"
	R"({"id":"angelic_wings","until":null},{"id":"archangels_wake","until":null}],)"
	R"("title":{"id":"genesis_founder","until":null},"badge":{"id":"member_2","until":1800381600}}})";

auto Replace(std::string text, const std::string& from, const std::string& to) -> std::string {
	const size_t at = text.find(from);
	if (at == std::string::npos) {
		std::printf("FAIL fixture lacks %s\n", from.c_str());
		++failures;
		return text;
	}
	return text.replace(at, from.size(), to);
}

auto OwnsNothing(const Account& a, int64_t now) -> bool {
	for (const auto look : Looks)
		if (a.Owns(look, now)) return false;
	return a.Shown(a.title, now).empty() && a.Shown(a.badge, now).empty();
}
auto OnlyLegacy(const Account& a) -> bool {
	return a.legacy && a.valid == 0 && a.Owns(GenesisFootsteps, Issued) && a.Owns(GenesisFootsteps, Permanent - 1) &&
	       !a.Owns("angelic_wings", Issued) && a.Shown(a.title, Issued).empty();
}

}  // namespace

int main() {
	// signed out and the handoff precedence: the old flag counts only without a body
	check("signed out", OwnsNothing(Parse("null"), Issued) && OwnsNothing(Parse(" null \n"), Issued));
	const std::string_view empty, nullBody = "null", stale = V1;
	check("no handoff, no flag", OwnsNothing(Load(nullptr, false), Issued));
	check("standalone legacy launcher flag", OnlyLegacy(Load(nullptr, true)));
	check("an explicit null, empty or stale body overrides the flag",
	      OwnsNothing(Load(&nullBody, true), Issued) && OwnsNothing(Load(&empty, true), Issued) &&
	      OwnsNothing(Load(&stale, true), Valid));

	// legacy body
	check("legacy true", OnlyLegacy(Parse(R"({"genesis_footsteps":true})")));
	check("legacy false or ill-typed", OwnsNothing(Parse(R"({"genesis_footsteps":false})"), Issued) &&
	                                       OwnsNothing(Parse(R"({"genesis_footsteps":"true"})"), Issued) &&
	                                       OwnsNothing(Parse(R"({"genesis_footsteps":1})"), Issued) &&
	                                       OwnsNothing(Parse(R"({})"), Issued));

	// v1 inside its window
	const Account v1 = Parse(V1);
	check("v1 is not legacy", !v1.legacy && v1.issued == Issued && v1.valid == Valid);
	check("v1 looks", v1.Owns(GenesisFootsteps, Issued) && v1.Owns("angelic_footprints", Issued) &&
	                      v1.Owns("angelic_wings", Valid - 1) && v1.Owns("archangels_wake", Issued));
	check("v1 title and badge", v1.Shown(v1.title, Issued) == "genesis_founder" && v1.Shown(v1.badge, Issued) == "member_2");
	check("unknown or empty looks", !v1.Owns("not_a_look", Issued) && !v1.Owns("", Issued));

	// the window holds on every read of an account parsed earlier, for every entry: [issued_at, valid_until)
	check("before issued_at", OwnsNothing(v1, Issued - 1));
	check("at valid_until, permanent looks included", OwnsNothing(v1, Valid));
	const Account longer = Parse(Replace(V1, R"("valid_until":1797790500)", R"("valid_until":1900000000)"));
	check("an entry's until is exclusive", !longer.Shown(longer.badge, BadgeEnd - 1).empty() &&
	                                           longer.Shown(longer.badge, BadgeEnd).empty() &&
	                                           longer.Owns(GenesisFootsteps, BadgeEnd));
	const Account ending = Parse(Replace(V1, R"("angelic_wings","until":null)", R"("angelic_wings","until":1797790000)"));
	check("a look ends during the session", ending.Owns("angelic_wings", 1797789999) && !ending.Owns("angelic_wings", 1797790000) &&
	                                            ending.Owns("archangels_wake", 1797790000));
	check("an absent look is not owned",
	      !Parse(Replace(V1, R"({"id":"angelic_wings","until":null},)", "")).Owns("angelic_wings", Issued));

	// a genesis look that is not permanent goes with "genesis_footsteps": false
	const Account dated = Parse(Replace(Replace(V1, R"("genesis_footsteps","until":null)", R"("genesis_footsteps","until":1797790000)"),
	                                    R"({"genesis_footsteps":true)", R"({"genesis_footsteps":false)"));
	check("dated Genesis", !dated.legacy && dated.Owns(GenesisFootsteps, Issued) && !dated.Owns(GenesisFootsteps, 1797790000));
	const Account none = Parse(Replace(Replace(V1, R"({"id":"genesis_footsteps","until":null},)", ""),
	                                   R"({"genesis_footsteps":true)", R"({"genesis_footsteps":false)"));
	check("v1 without Genesis", !none.legacy && !none.Owns(GenesisFootsteps, Issued) && none.Owns("angelic_wings", Issued));

	// unknown well-formed ids and members are skipped and take no recognized slot
	std::string many = R"({"genesis_footsteps":false,"future":[{"x":-1.5e3},"\u00e9\n"],"appearance":{"version":1,"revision":0,)"
	                   R"("issued_at":0,"valid_until":10,"extra":{"y":[true,false,null]},"title":null,"badge":null,"looks":[)";
	for (int n = 0; n < 200; ++n) many += R"({"id":"future_look_)" + std::to_string(n) + R"(","until":null},)";
	many += R"({"id":"angelic_wings","until":null,"note":"x"}]}})";
	const Account skipped = Parse(many);
	check("unknown ids, members and null title/badge", skipped.Owns("angelic_wings", 5) && !skipped.Owns("future_look_1", 5) &&
	                                                       skipped.Shown(skipped.title, 5).empty());

	// the block falls back to the strict legacy bool when it is missing, incomplete, inconsistent or unsupported
	for (const auto& [from, to] : std::initializer_list<std::pair<std::string, std::string>> {
		     {R"("version":1)", R"("version":2)"},
		     {R"("version":1)", R"("version":"1")"},
		     {R"("version":1,)", ""},
		     {R"("revision":12,)", ""},
		     {R"("revision":12)", R"("revision":-1)"},
		     {R"("revision":12)", R"("revision":12.0)"},
		     {R"("issued_at":1797789600)", R"("issued_at":1797790500)"},
		     {R"("issued_at":1797789600)", R"("issued_at":1797790501)"},
		     {R"("issued_at":1797789600)", R"("issued_at":null)"},
		     {R"(,"valid_until":1797790500)", ""},
		     {R"("valid_until":1797790500)", R"("valid_until":1797790500,"valid_until":1797790500)"},
		     {R"(,"title":{"id":"genesis_founder","until":null})", ""},
		     {R"(,"badge":{"id":"member_2","until":1800381600})", ""},
		     {R"("badge":{"id":"member_2","until":1800381600})", R"("badge":{"id":"member_2"})"},
		     {R"("badge":{"id":"member_2","until":1800381600})", R"("badge":{"until":null})"},
		     {R"("member_2","until":1800381600)", R"("member_2","until":-1)"},
		     {R"("member_2","until":1800381600)", R"("member_2","until":"1800381600")"},
		     {R"("id":"member_2")", R"("id":"Member_2")"},
		     {R"("id":"member_2")", R"("id":"2member")"},
		     {R"("id":"member_2")", R"("id":"member_2_with_a_name_far_too_long_x")"},
		     {R"("id":"member_2")", R"("id":"member\u005f2")"},
		     {R"("id":"angelic_wings","until":null})", R"("id":"angelic_wings","until":null,"until":null})"},
		     {R"({"id":"angelic_wings","until":null})", R"({"id":"angelic_footprints","until":null})"},
		     {R"({"id":"angelic_wings","until":null})", R"({"id":"angelic_wings"})"},
		     {R"({"id":"angelic_wings","until":null})", R"({"id":7,"until":null})"},
		     {R"({"id":"angelic_wings","until":null})", "null"},
		     {R"("looks":[)", R"("looks":"x","more":[)"},
		     {R"("genesis_footsteps","until":null)", R"("genesis_footsteps","until":1797790000)"},
		     {R"("version")", R"("vers\u0069on")"},
		     {R"(,"appearance":)", R"(,"appearance":null,"x":)"},
		 }) {
		const Account fallback = Parse(Replace(V1, from, to));
		check(("legacy only: " + to).c_str(), OnlyLegacy(fallback));
	}
	check("inconsistent bool false", OwnsNothing(Parse(Replace(V1, R"({"genesis_footsteps":true)", R"({"genesis_footsteps":false)")), Issued));
	check("missing bool", OwnsNothing(Parse(Replace(V1, R"("genesis_footsteps":true,)", "")), Issued));
	check("an over-long looks list",
	      [] {
		      std::string body = R"({"genesis_footsteps":true,"appearance":{"version":1,"revision":0,"issued_at":0,"valid_until":10,)"
		                         R"("title":null,"badge":null,"looks":[{"id":"genesis_footsteps","until":null})";
		      for (size_t n = 0; n < MaxLooks; ++n) body += R"(,{"id":"x)" + std::to_string(n) + R"(","until":null})";
		      return OnlyLegacy(Parse(body + "]}}"));
	      }());

	// malformed JSON or a non-object owns nothing, legacy included
	for (const char* bad : {
		     "", " ", "true", "[]", R"([{"genesis_footsteps":true}])", R"("genesis_footsteps")",
		     R"({"genesis_footsteps":true)",
		     R"({"genesis_footsteps":true} x)",
		     R"({"genesis_footsteps":true,})",
		     R"({"genesis_footsteps":true,"genesis_footsteps":true})",
		     R"({"genesis_footsteps":true,"genesis\u005ffootsteps":true})",
		     R"({"genesis_footsteps":tru})",
		     R"({"genesis_footsteps":true,"x":01})",
		     R"({"genesis_footsteps":true,"x":1.})",
		     R"({"genesis_footsteps":true,"x":-})",
		     R"({"genesis_footsteps":true,"x":1e})",
		     R"({"genesis_footsteps":true,"x":"\q"})",
		     R"({"genesis_footsteps":true,"x":"\u12G4"})",
		     R"({"genesis_footsteps":true,"x":"unterminated})",
		     "{\"genesis_footsteps\":true,\"x\":\"tab\there\"}",
		     R"({"genesis_footsteps":true,"x":[1,]})",
		     R"({'genesis_footsteps':true})",
		     R"({"genesis_footsteps":true,"x":[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]})",
		 })
		check(bad, OwnsNothing(Parse(bad), Issued) && !Parse(bad).legacy);
	check("valid JSON number forms are skipped",
	      OnlyLegacy(Parse(R"({"genesis_footsteps":true,"x":[0,-0,1.25,-3e+2,4E-1,"\"\\\/\b\f\n\r\t\u00Af"]})")));

	// the process-wide account: none read yet owns nothing
	check("no account", !Owns(GenesisFootsteps, Issued));
	Current = &v1;
	check("current account", Owns("archangels_wake", Issued) && !Owns("archangels_wake", Valid));
	Current = nullptr;
	return failures == 0 ? 0 : 1;
}
