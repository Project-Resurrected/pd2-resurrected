// core-rules: the mercenary's share of a kill's XP, without engine types, so a host check covers it (#3383).
// 1.13c's kill-XP award (D2Game 0xdea00, called at +0x77811) gives the killer's mercenary xp * 86 / 256 when the merc
// did not make the kill (+0xdeb26: imul eax,eax,0x56; cdq; and edx,0xff; add eax,edx; sar eax,8). PD2 S14 points that
// call at ProjectDiablo.dll 0x10373d70 (installer 0x1011d437), whose merc branch (0x10373e64..0x10373e94) passes the
// full XP of its hireling XP copy 0x10373c30 on, whoever made the kill. D2R 0x44a3b0 keeps 1.13c's step at +0x197.
#pragma once

#include <cstdint>

namespace pd2::merc_xp {

// D2R 0x44a542 (93847 and 1.4.0): cmp rdi,r14 (killer == merc); je +0x0c over the share; imul eax,eax,0x56; cdq;
// movzx edx,dl; add eax,edx; sar eax,8. One match in both images.
inline constexpr const char* Share = "49 3b fe 74 0c 6b c0 56 99 0f b6 d2 03 c2 c1 f8 08";
inline constexpr int JumpAt = 3;           // the je's opcode
inline constexpr uint8_t Stock = 0x74;     // je: skip the share only for the merc's own kill
inline constexpr uint8_t Pd2 = 0xeb;       // jmp: always skip it
inline constexpr int SkipLength = 0x0c;    // the je's displacement: the 12 bytes from imul to sar
inline constexpr int32_t ShareNumerator = 0x56;

// D2R's merc XP after the XP function, as its assembly computes it in 32 bits (sar rounds toward zero via the bias).
constexpr auto StockShare(int32_t xp, bool mercKilled) noexcept -> int32_t {
	if (mercKilled) {
		return xp;
	}
	const int32_t product = static_cast<int32_t>(static_cast<uint32_t>(xp) * ShareNumerator);
	return (product + (product < 0 ? 0xff : 0)) >> 8;
}

// PD2 0x10373d70: the merc gets what the XP function gave, for a player's kill as for its own.
constexpr auto Pd2Share(int32_t xp, bool) noexcept -> int32_t {
	return xp;
}

}  // namespace pd2::merc_xp
