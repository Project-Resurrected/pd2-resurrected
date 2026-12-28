// Host self-check of common/set_home.h (#1144).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target set_home_check
#include "set_home.h"

#include <cstdio>
#include <cstring>
#include <string>

int main() {
	using namespace pd2::sethome;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("0-5 parse", ParseAct("0") == 0 && ParseAct("2") == 2 && ParseAct("5") == 5);
	check("spaces round it", ParseAct("  3 ") == 3);
	check("empty, 6, -1, 12, text and two numbers are invalid",
	      ParseAct("") == Invalid && ParseAct("6") == Invalid && ParseAct("-1") == Invalid && ParseAct("12") == Invalid &&
	          ParseAct("two") == Invalid && ParseAct("2 3") == Invalid && ParseAct(nullptr) == Invalid);
	check("PD2's reached-act quests", ReachedQuest(0) == -1 && ReachedQuest(1) == 7 && ReachedQuest(2) == 15 &&
	                                      ReachedQuest(3) == 23 && ReachedQuest(4) == 28 && ReachedQuest(5) == -2);
	check("names", SafeName("Lutbag") && SafeName("a_b-c") && !SafeName("x") && !SafeName("..\\x") &&
	                   !SafeName("a/b") && !SafeName("") && !SafeName(nullptr) && !SafeName("abcdefghijklmnop") && !SafeName("Con") && !SafeName("nUL") &&
	                   SafeName("Cone") && SafeName("Bob"));
	const std::string korean = "\xED\x95\x9C", wide = "\xF0\xA0\x80\x80";
	const auto times = [](const std::string& s, int n) { std::string out; while (n-- > 0) out += s; return out; };
	check("names of other alphabets", SafeName("Bj\xC3\xB6rn") && SafeName("\xC3\x89va") && SafeName("\xD0\x92\xD0\xB0\xD0\xBD\xD1\x8F") &&
	                                      SafeName((korean + "\xEA\xB8\x80").c_str()) && SafeName("a\xC3\xA9"));
	check("2-15 characters, not bytes", SafeName(times(korean, 15).c_str()) && !SafeName(times(korean, 16).c_str()) && !SafeName(korean.c_str()));
	check("60 bytes is the longest", times(wide, 15).size() == NameBytes - 1 && SafeName(times(wide, 15).c_str()) &&
	                                     !SafeName((times(wide, 15) + "a").c_str()));
	check("broken UTF-8", !SafeName("Bj\xC3") && !SafeName("Bj\xB6rn") && !SafeName("a\xC0\xAF") && !SafeName("a\xE0\x80\xAF") &&
	                          !SafeName("a\xED\xA0\x80") && !SafeName("a\xF4\x90\x80\x80") && !SafeName("a\xFF") && !SafeName("ab\xED\x95"));
	check("no control or superscript characters", !SafeName("a\xC2\x85") && !SafeName("com\xC2\xB9"));
	check("a device name is a name, but no file", NameSize("Con") == 3 && NameSize("Bj\xC3\xB6rn") == 6 && NameSize("a.b") == 0);
	check("paths keep the letters", NamePath("Bj\xC3\xB6rn.d2s").native() == L"Bj\u00F6rn.d2s" && NamePath("Bob.d2s").native() == L"Bob.d2s" &&
	                                    NamePath("\xD0\x92\xD0\xB0.d2s").native() == L"\u0412\u0430.d2s");
	char path[64];
	check("savepath", SavePath("{\"name\":\"x\",\"savepath\": \"PD2R/\"}", path, sizeof(path)) && std::strcmp(path, "PD2R") == 0);
	check("savepath with a folder", SavePath("{\"savepath\":\"a/b\\\\c\"}", path, sizeof(path)) && std::strcmp(path, "a\\b\\c") == 0);
	check("no savepath is retail", SavePath("{\"name\":\"x\"}", path, sizeof(path)) && path[0] == '\0');
	check("too long or unterminated fails", !SavePath("{\"savepath\":\"abc", path, sizeof(path)) &&
	                                            !SavePath("{\"savepath\":\"abcdef\"}", path, 4) && path[0] == '\0');
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
