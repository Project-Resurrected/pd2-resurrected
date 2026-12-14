// core-rules: the Fire Enchanted death explosion's difficulty step without engine types, so a host check covers it
// (plugin/tests/fire_enchanted_explosion_check.cpp). The hook is plugin/core-rules/skill/nightmare_fire_enchanted.cpp.
//
// Both games first take MonsterCEDamagePercent (50 / 35 / 20 in both tables) of the monster's level-based life with the
// same ratio helper (1.13c D2Game +0x14d0; D2R inlines it). 1.13c then scales by difficulty in code (+0x267c4): Normal
// x - x/4, Nightmare x - x/3, Hell x/8. D2R reads difficultylevels' MonsterFireEnchantExplosionDamagePercent instead
// (75 / 50 / 13). PD2 changes only Nightmare: ProjectDiablo.dll's patch record at 0x1049c45c writes 0x20 to D2Game
// +0x267ec, so `shr eax,0x1f` becomes `shr eax,0x20`, a shift by 0 (x86 masks the count), giving about x/3.
#pragma once

#include <cstdint>

namespace pd2::fire_enchanted {

inline constexpr int32_t Nightmare = 1;

// The engine's percent helper (1.13c D2Game +0x14d0, inlined by D2R): value * percent / 100 in 32 bits, splitting
// large operands as both do.
constexpr auto Ratio(int32_t value, int32_t percent) noexcept -> int32_t {
	const auto wrap = [](int64_t v) noexcept { return static_cast<int32_t>(static_cast<uint32_t>(static_cast<uint64_t>(v))); };
	if (value > 0x100000) {
		return (value >> 4) < 100 ? wrap(int64_t{value} * percent / 100) : wrap(int64_t{value / 100} * percent);
	}
	if (percent > 0x10000) {
		return (percent >> 4) < 100 ? wrap(int64_t{value} * percent / 100) : wrap(int64_t{percent / 100} * value);
	}
	return wrap(int64_t{value} * percent) / 100;
}

// PD2's Nightmare step, instruction for instruction (1.13c D2Game +0x267dd..+0x267ef with PD2's byte):
// mov eax,0x55555555; imul esi; sub edx,esi; sar edx,1; mov eax,edx; shr eax,0 (PD2); add eax,edx; add esi,eax
constexpr auto Pd2Nightmare(int32_t x) noexcept -> int32_t {
	const auto high = static_cast<int32_t>((int64_t{0x55555555} * x) >> 32);
	const int32_t half = static_cast<int32_t>(static_cast<uint32_t>(high) - static_cast<uint32_t>(x)) >> 1;
	return static_cast<int32_t>(static_cast<uint32_t>(x) + 2u * static_cast<uint32_t>(half));
}

// The step as ported: PD2's on Nightmare, D2R's own percent step otherwise (the hook runs D2R's code there).
constexpr auto Scaled(int32_t x, int32_t difficulty, int32_t explosionPercent) noexcept -> int32_t {
	return difficulty == Nightmare ? Pd2Nightmare(x) : Ratio(x, explosionPercent);
}

static_assert(Pd2Nightmare(350) == 116 && Pd2Nightmare(1000) == 332 && Pd2Nightmare(1001) == 333);

}  // namespace pd2::fire_enchanted
