// Account appearance ownership (#3536, #3602): when an entry holds, the process-wide snapshot, and the strict JSON
// reader the grant, the companion replies and whispers share. The grant itself: account_grant_check.
#include "account_appearance.h"

#include <cstdio>
#include <string_view>

using namespace pd2::appearance;

namespace {

int failures = 0;
void check(const char* label, bool ok) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}

}  // namespace

int main() {
	const Account none;
	check("no grant owns nothing", none.revision == -1 && none.Shown(none.title, 0).empty());
	for (const auto look : Looks)
		for (const int64_t now : {int64_t {0}, int64_t {5000}, Permanent}) check("no look", !none.Owns(look, now));

	Account a;
	a.revision = 1, a.issued = 1000;
	a.looks[0] = {"genesis_footsteps", Permanent}, a.looks[2] = {"angelic_wings", 2000};
	check("permanent, whatever the clock says", a.Owns(GenesisFootsteps, 0) && a.Owns(GenesisFootsteps, Permanent));
	check("timed: from the issue less the skew to its own end",
	      !a.Owns(AngelicWings, 699) && a.Owns(AngelicWings, 700) && a.Owns(AngelicWings, 1999) && !a.Owns(AngelicWings, 2000));
	check("others and unknown looks", !a.Owns(AngelicFootprints, 1500) && !a.Owns("not_a_look", 1500) && !a.Owns("", 1500));

	const auto valid = [](std::string_view text) {
		detail::Json j {text};
		return j.Value() && j.End();
	};
	for (const char* good : {"null", " null \n", R"({"x":[0,-0,1.25,-3e+2,4E-1,"\"\\\/\b\f\n\r\t\u00Af"],"y":{"z":[true,false,null]}})"})
		check(good, valid(good));
	for (const char* bad : {
		     "", " ", "tru", R"({"x":1)", R"({"x":1} x)", R"({"x":1,})", R"({"x":01})", R"({"x":1.})", R"({"x":-})", R"({"x":1e})",
		     R"({"x":"\q"})", R"({"x":"\u12G4"})", R"({"x":"unterminated})", "{\"x\":\"tab\there\"}", R"({"x":[1,]})", R"({'x':1})",
		     R"([[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]])",
		 })
		check(bad, !valid(bad));

	// the process-wide account: none read yet owns nothing
	check("no account", !Owns(GenesisFootsteps, 1500));
	const uint64_t before = Revision;
	Publish(a);
	check("the published account", Revision == before + 1 && Owns(AngelicWings, 1500) && !Owns(AngelicWings, 2000));
	Unpublish();
	check("unpublished", !Owns(GenesisFootsteps, 1500));
	return failures == 0 ? 0 : 1;
}
