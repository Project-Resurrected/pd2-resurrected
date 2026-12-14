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

	// PD2 0x10373ca0 step by step: cdq both, sub, sub 1, 64-bit tests, _alldiv by 2, then the high/low dword compares.
	auto pd2Cap = [](int32_t xp, int32_t playerLevel, int32_t maxLevel, int32_t perLevel, int32_t mercExp) -> int32_t {
		if (playerLevel + 1 > maxLevel) return xp;
		const int64_t next = static_cast<int32_t>(static_cast<uint32_t>(playerLevel + 1) * static_cast<uint32_t>(playerLevel + 1) *
		                                          static_cast<uint32_t>(playerLevel + 2) * static_cast<uint32_t>(perLevel));
		const int64_t room = next - mercExp - 1;
		if (room <= 0) return 0;
		const int64_t half = room / 2;
		const auto hi = static_cast<int32_t>(half >> 32);
		if (0 < hi) return xp;
		if (hi < 0) return static_cast<int32_t>(half);
		return static_cast<uint32_t>(xp) <= static_cast<uint32_t>(half) ? xp : static_cast<int32_t>(half);
	};
	CHECK("exp for level is (l+1)*l*l*per", mx::ExpForLevel(10, 100) == 110000 && mx::ExpForLevel(99, 120) == 117612000);
	// a merc at 39 (ExpPerLvl 100: 6,084,000 XP), one level below a player at 40: exp(41) = 7,060,200, limit 488,099
	constexpr int32_t Per = 100;
	constexpr int32_t Exp39 = 6084000;
	CHECK("merc 39 and exp(41)", mx::ExpForLevel(39, Per) == Exp39 && mx::ExpForLevel(41, Per) == 7060200);
	CHECK("cap: a small kill passes whole", mx::CappedGain(1000, 40, 99, Per, Exp39) == 1000);
	CHECK("cap: a big kill stops below exp(player + 1)", mx::CappedGain(Cap, 40, 99, Per, Exp39) == 488099 &&
	                                                    Exp39 + 2 * mx::CappedGain(Cap, 40, 99, Per, Exp39) < mx::ExpForLevel(41, Per));
	CHECK("cap: xp equal to the limit passes", mx::CappedGain(488099, 40, 99, Per, Exp39) == 488099 &&
	                                           mx::CappedGain(488100, 40, 99, Per, Exp39) == 488099);
	CHECK("cap: no room left gives 0", mx::CappedGain(5000, 40, 99, Per, mx::ExpForLevel(41, Per) - 1) == 0 &&
	                                   mx::CappedGain(5000, 40, 99, Per, mx::ExpForLevel(41, Per) + 7) == 0);
	CHECK("cap: one XP of room gives 0 (room / 2)", mx::CappedGain(5000, 40, 99, Per, mx::ExpForLevel(41, Per) - 2) == 0 &&
	                                                mx::CappedGain(5000, 40, 99, Per, mx::ExpForLevel(41, Per) - 3) == 1);
	CHECK("cap: player at max level - 1 still capped by exp(max)", mx::CappedGain(Cap, 98, 99, 120, mx::ExpForLevel(97, 120)) ==
	                                                              (mx::ExpForLevel(99, 120) - mx::ExpForLevel(97, 120) - 1) / 2);
	CHECK("cap: player at max level passes", mx::CappedGain(Cap, 99, 99, 120, 0) == Cap);
	CHECK("cap: no hireling row passes", mx::CappedGain(Cap, 40, 99, -1, Exp39) == Cap);
	int capMismatches = 0;
	for (int32_t p = 1; p <= 99; ++p) {
		for (int32_t per : {80, 100, 120}) {
			for (int32_t below : {0, 1, 2, 3, 5}) {
				const int32_t mercExp = below <= p ? mx::ExpForLevel(p - below, per) + below * 17 : 0;
				for (int32_t xp : {0, 1, 2, 999, 123457, Cap}) {
					capMismatches += mx::CappedGain(xp, p, 99, per, mercExp) == pd2Cap(xp, p, 99, per, mercExp) ? 0 : 1;
				}
			}
		}
	}
	CHECK("cap matches PD2's steps for every player level", capMismatches == 0);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
