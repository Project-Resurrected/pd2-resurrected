// Host self-check of core-rules/alpha/alpha_session.h (#3472).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target alpha_session_check
#include "alpha/alpha_session.h"

#include <cstdio>
#include <cstring>

int main() {
	using namespace pd2::alpha;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("32 lowercase hex opts in", ValidRun("0123456789abcdef0123456789abcdef"));
	check("opt-out and malformed opt-in stay off",
	      !ValidRun(nullptr) && !ValidRun("") && !ValidRun("0123456789ABCDEF0123456789abcdef") &&
	          !ValidRun("0123456789abcdef0123456789abcde") && !ValidRun("0123456789abcdef0123456789abcdef0") &&
	          !ValidRun("0123456789abcdef0123456789abcdeg") && !ValidRun(" 0123456789abcdef0123456789abcde") &&
	          !ValidRun("0123456789abcdef\"123456789abcdef"));
	check("Alpha profile only", Profile("PD2RLeague") && Profile("PD2RLeague\\") && Profile("pd2rleague") &&
	                                !Profile("PD2Resurrected") && !Profile("") && !Profile("PD2RLeague2") &&
	                                !Profile("x\\PD2RLeague") && !Profile("PD2RLeague\\x") && !Profile(nullptr));
	char text[160];
	const size_t n = Format(text, sizeof(text), "0123456789abcdef0123456789abcdef", 4242, 7, false);
	check("agreed JSON", n == std::strlen(text) &&
	                         std::strcmp(text, "{\"version\":1,\"run\":\"0123456789abcdef0123456789abcdef\",\"pid\":4242,"
	                                           "\"generation\":7,\"state\":\"left\"}\n") == 0);
	Format(text, sizeof(text), "0123456789abcdef0123456789abcdef", 1, 1, true);
	check("in-game state", std::strstr(text, "\"state\":\"in-game\"") != nullptr);
	check("too small a buffer writes nothing usable", Format(text, 20, "0123456789abcdef0123456789abcdef", 1, 1, true) == 0);

	Hint hint;
	uint64_t generation = 0;
	bool inGame = false;
	check("nothing queued, nothing published", !hint.Take(&generation, &inGame));
	hint.Queue(true);
	check("entry", hint.Take(&generation, &inGame) && generation == 1 && inGame);
	hint.Queue(false);
	hint.Queue(true);  // rapid rejoin before the writer ran
	check("rapid rejoin publishes only the newest state",
	      hint.Take(&generation, &inGame) && generation == 3 && inGame && !hint.Take(&generation, &inGame));
	hint.Queue(false);
	check("departure after rejoin", hint.Take(&generation, &inGame) && generation == 4 && !inGame);
	return fail == 0 ? 0 : 1;
}
