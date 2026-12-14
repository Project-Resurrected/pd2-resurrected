// core-rules: the mercenary's XP from a kill, without engine types, so a host check covers it (#3383).
// 1.13c's kill-XP award (D2Game 0xdea00, called at +0x77811) runs the XP function 0xdc030 for the killer's mercenary,
// gives it xp * 86 / 256 when the merc did not make the kill (+0xdeb26: imul eax,eax,0x56; cdq; and edx,0xff;
// add eax,edx; sar eax,8) and hands that to the hireling gain 0xddcb0. PD2 S14 points that call at ProjectDiablo.dll
// 0x10373d70 (installer 0x1011d437). Its merc branch (0x10373e47..0x10373e94), the same for the merc's own kills:
//   - 0x10373c30, PD2's copy of 0xdc030 without the level factor 0xdaa40 (level_xp.h's RouteFor);
//   - no 86/256 step;
//   - 0x10373ca0, the cap below (Cap), then 1.13c's hireling gain 0xddcb0.
// D2R's award 0x44a3b0 is 1.13c's: the share at +0x197 and the gain 0x44f480 at +0x1b5, with no cap.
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

// D2R 0x44a547: the share, then the gain call (game, player, merc, merc level, xp) at +30. Unchanged by the je patch.
inline constexpr const char* GainCall =
	"6b c0 56 99 0f b6 d2 03 c2 c1 f8 08 44 8b 4c 24 30 4d 8b c6 48 8b d3 89 44 24 20 48 8b ce e8 ?? ?? ?? ??";
inline constexpr uint32_t GainCallAt = 30;

// D2R's hireling gain 0x44f480 (93847 and 1.4.0) from its entry to its max-level call; the cap takes its callees:
// the unit id 0x34a330 (+0x4f), the owner's hireling entry 0x4ff2d0 (+0x59; hireling id at +8), the hireling.txt row
// 0x3965d0 (+0x82; expansion byte, not-expansion flag, id, merc level; ExpPerLvl at +0x20), the stat 0x2f48c0 (+0xc5)
// and the max level 0x300c70 (+0xda; expansion byte, class 0). The game's expansion byte is at +0x106.
inline constexpr const char* GainFn =
	"40 53 57 41 54 41 55 41 57 48 81 ec 90 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 68 8b 9c 24 e0 00 00 00 "
	"45 8b f9 48 89 4c 24 38 4d 8b e0 4c 8b ea 48 8b f9 85 db 0f 8e ?? ?? ?? ?? 41 b8 ?? ?? 00 00 48 8d 15 ?? ?? ?? ?? "
	"49 8b cc e8 ?? ?? ?? ?? 8b d0 49 8b cd e8 ?? ?? ?? ?? 48 85 c0 0f 84 ?? ?? ?? ?? 0f b6 8f 06 01 00 00 33 d2 44 8b "
	"40 08 80 f9 01 45 8b cf 4c 89 74 24 78 0f 95 c2 e8 ?? ?? ?? ?? 4c 8b f0 48 85 c0 0f 84 ?? ?? ?? ?? 45 33 c0 49 8b "
	"cd 41 8d 50 0c e8 ?? ?? ?? ?? 44 3b f8 0f 8d ?? ?? ?? ?? 45 33 c0 48 89 ac 24 88 00 00 00 49 8b cc 48 89 b4 24 80 "
	"00 00 00 41 8d 50 0d e8 ?? ?? ?? ?? 0f b6 8f 06 01 00 00 33 d2 89 44 24 30 8d 2c 58 e8 ?? ?? ?? ??";
inline constexpr uint32_t UnitIdCall = 0x4f;
inline constexpr uint32_t PetCall = 0x59;
inline constexpr uint32_t RowCall = 0x82;
inline constexpr uint32_t StatCall = 0xc5;
inline constexpr uint32_t MaxLevelCall = 0xda;
inline constexpr uint32_t GameExpansion = 0x106;
inline constexpr uint32_t PetHireling = 8;
inline constexpr uint32_t RowExpPerLevel = 0x20;
inline constexpr int32_t StatLevel = 0xc;
inline constexpr int32_t StatExperience = 0xd;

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

// A hireling's XP for a level: 1.13c D2Common #10448 (PD2 0x1030ddd0) and D2R 0x3c1ac0, in 32 bits.
constexpr auto ExpForLevel(int32_t level, int32_t perLevel) noexcept -> int32_t {
	const auto l = static_cast<uint32_t>(level);
	return static_cast<int32_t>((l + 1) * l * l * static_cast<uint32_t>(perLevel));
}

// PD2 0x10373ca0 once the player is below max level and the hireling row is found (else the XP passes unchanged):
// room = exp(player level + 1) - merc XP - 1 in 64 bits; none left gives 0, else the XP up to room / 2. The gain
// adds twice the XP, so the merc stays below the XP of the player's level + 1.
constexpr auto Cap(int32_t xp, int32_t nextExp, int32_t mercExp) noexcept -> int32_t {
	const int64_t room = static_cast<int64_t>(nextExp) - mercExp - 1;
	if (room <= 0) {
		return 0;
	}
	const int64_t half = room / 2;  // < 2^32: PD2's high-dword tests fall to the unsigned low compare
	return static_cast<uint32_t>(xp) <= static_cast<uint64_t>(half) ? xp : static_cast<int32_t>(half);
}

// The whole of 0x10373ca0: `perLevel` < 0 when no hireling row is found.
constexpr auto CappedGain(int32_t xp, int32_t playerLevel, int32_t maxLevel, int32_t perLevel, int32_t mercExp) noexcept
	-> int32_t {
	if (playerLevel + 1 > maxLevel || perLevel < 0) {
		return xp;
	}
	return Cap(xp, ExpForLevel(playerLevel + 1, perLevel), mercExp);
}

}  // namespace pd2::merc_xp
