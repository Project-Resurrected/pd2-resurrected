// Host self-check of plugin/common/merc_xp.h (#3383): the merc's share of a kill's XP, D2R's stock step and PD2's.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target merc_xp_check
#include "merc_xp.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace mx = pd2::merc_xp;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	std::vector<int> bytes;
	std::istringstream tokens(mx::Share);
	for (std::string token; tokens >> token;) {
		bytes.push_back(std::stoi(token, nullptr, 16));
	}
	CHECK("the patched byte is the je", bytes[mx::JumpAt] == mx::Stock && bytes[mx::JumpAt + 1] == mx::SkipLength);
	CHECK("the je skips exactly imul..sar", static_cast<int>(bytes.size()) - (mx::JumpAt + 2) == mx::SkipLength &&
	                                         bytes[mx::JumpAt + 2] == 0x6b && bytes[mx::JumpAt + 4] == mx::ShareNumerator);

	constexpr int32_t Cap = 0x7fffff;  // the XP function's cap before the share
	CHECK("stock: player kill at the cap gets 86/256", mx::StockShare(Cap, false) == 2818047);
	CHECK("stock: player kill truncates", mx::StockShare(1000, false) == 335 && mx::StockShare(2, false) == 0 &&
	                                      mx::StockShare(3, false) == 1);
	CHECK("stock: the XP function's minimum 1 becomes 0", mx::StockShare(1, false) == 0);
	CHECK("stock: merc kill is full", mx::StockShare(Cap, true) == Cap && mx::StockShare(1000, true) == 1000);
	CHECK("pd2: player kill is full at and below the cap", mx::Pd2Share(Cap, false) == Cap && mx::Pd2Share(1000, false) == 1000 &&
	                                                       mx::Pd2Share(1, false) == 1);
	int mismatches = 0;
	for (int32_t xp = 0; xp <= Cap; xp += 997) {
		mismatches += mx::StockShare(xp, false) == static_cast<int32_t>(static_cast<int64_t>(xp) * 86 / 256) ? 0 : 1;
		mismatches += mx::Pd2Share(xp, true) == mx::StockShare(xp, true) ? 0 : 1;  // merc kills unchanged
	}
	CHECK("stock share is trunc(xp * 86 / 256) to the cap; merc kills match", mismatches == 0);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
