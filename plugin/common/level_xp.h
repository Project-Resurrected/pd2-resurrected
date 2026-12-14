// core-rules: PD2's level-difference experience rule without engine types, so a host check covers it
// (plugin/tests/level_xp_check.cpp, #2026). PD2 S14 0x103745d0 replaces 1.13c's XP factor (D2Game 0xdaa40) at its
// one call in the player XP function (+0xdc075 in 0xdc030). For player level 20-24 (`cmp edx,0x13; jle` and
// `cmp edx,0x19; jge`) against a higher monster:
//   d = min(monster - player, 10); factor = clamp((3p / (p + 5d)) * 256 - 64, 13, 256)   (integer division first)
//   xp = trunc(xp * factor / 256.0)                                                         (0x1037c530)
// Every other case keeps 1.13c's tables, and at level 25 and up its p/m, which D2R's own factor (0x44fef0) still does.
// Hirelings get no factor: PD2's hireling XP copy 0x10373c30 calls only 0xda9e0 (via 0x103a4470), never 0xdaa40 (#3383).
#pragma once

#include <algorithm>
#include <cstdint>

namespace pd2::level_xp {

inline constexpr int32_t FirstLevel = 20;  // PD2 0x103745f0: cmp edx,0x13; jle -> 1.13c table
inline constexpr int32_t LastLevel = 24;   // PD2 0x103745f9: cmp edx,0x19; jge -> 1.13c p/m
inline constexpr int32_t MaxGap = 10;      // PD2 0x103745e4
inline constexpr int32_t Low = 13;         // PD2 0x10374614
inline constexpr int32_t Full = 256;       // PD2 0x10374620

constexpr auto Applies(int32_t playerLevel, int32_t monsterLevel) noexcept -> bool {
	return playerLevel >= FirstLevel && playerLevel <= LastLevel && monsterLevel > playerLevel;
}

// Which factor a recipient of D2R's XP function gets: none for a hireling, PD2's where Applies(), else the stock one.
enum class Route { None, Pd2, Stock };

constexpr auto RouteFor(bool player, int32_t playerLevel, int32_t monsterLevel) noexcept -> Route {
	if (!player) {
		return Route::None;
	}
	return Applies(playerLevel, monsterLevel) ? Route::Pd2 : Route::Stock;
}

// Out of 256: 256, 192 or 13. Only meaningful where Applies().
constexpr auto Factor(int32_t playerLevel, int32_t monsterLevel) noexcept -> int32_t {
	const int32_t gap = std::min(monsterLevel - playerLevel, MaxGap);
	const int32_t quotient = 3 * playerLevel / (playerLevel + 5 * gap);
	return std::clamp(quotient * 256 - 64, Low, Full);
}

// 0x1037c530 multiplies in doubles and truncates; with factor <= 256 the int64 form is exact (also for xp <= 0).
constexpr auto Scale(int32_t playerLevel, int32_t monsterLevel, int32_t xp) noexcept -> int32_t {
	return static_cast<int32_t>(static_cast<int64_t>(xp) * Factor(playerLevel, monsterLevel) / 256);
}

}  // namespace pd2::level_xp
