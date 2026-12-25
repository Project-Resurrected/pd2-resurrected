// core-rules: PD2's Werewolf and Werebear attack rate (#3615), with no engine types so tests/shapeshift_rate_check.cpp builds
// it on the host. 1.13c D2Common, unchanged by PD2: the rate setter +0x33110, the form's base rate +0x50ce0, its weapon part +0x267f0.
#pragma once

#include <algorithm>
#include <cstdint>

namespace pd2::shapeshift {

inline constexpr int32_t RateMin = 15, RateMax = 175;  // +0x334db..+0x334ef
inline constexpr int32_t NoWeaponFrames = 19;          // +0x50d04

// +0x267f0: frames the human's own attack takes with the weapon. `frames`, `speed`: its animdata row; `weaponRate`: the
// weapon's attackrate (minus its base speed) + item_fasterattackrate, so on-weapon IAS counts here in full.
constexpr auto WeaponFrames(int32_t frames, int32_t speed, int32_t weaponRate) noexcept -> int32_t {
	const int32_t rate = (100 + weaponRate) * speed / 100;
	return rate != 0 ? (frames << 8) / rate : 0;
}

// The form's animation rate (256 = one frame a tick). `neutralFrames`: the form's neutral animation; `formSpeed`: its attack's
// animdata speed, the base when the weapon gives none; `rate`: the unit's attackrate (100 at rest) + effective IAS.
constexpr auto AttackRate(int32_t neutralFrames, int32_t weaponFrames, int32_t formSpeed, int32_t rate) noexcept -> int32_t {
	const int32_t base = weaponFrames > 0 ? (neutralFrames << 8) / weaponFrames : 0;
	return (base != 0 ? base : formSpeed) * std::clamp(rate, RateMin, RateMax) / 100;
}

}  // namespace pd2::shapeshift
