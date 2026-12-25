// core-events, core-rules: PD2's map boss sets, the only copy. The extra boss, Crushing Blow, the death drops, the kill
// counters and the Outer Void read them. ProjectDiablo.dll 0x10371300 tests six id sets, filled by 0x10190e30, 0x10190f10,
// 0x10190ff0, 0x101910b0, 0x10191110 and 0x101911f0; the death context 0x103760a0 tests its own copies with the same ids.
// Port monstats rows without the `Expansion` divider (tools/tests/test_native_map_bosses.py checks each by name).
#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace native_area {

// PD2's flags at +0x20, +0x28, +0x30 and +0x38 in 0x103760a0.
// The first three lists also drive Outer Void spawns, in ascending PD2 class ID order.
inline constexpr int32_t MaterialBossesA[] = {763, 767, 878, 887, 896, 910, 932, 1013, 1014, 1259};
inline constexpr int32_t MaterialBossesB[] = {817, 899, 901, 911, 980, 1042, 1043, 1166, 1257, 1260};
inline constexpr int32_t MaterialBossesC[] = {772, 826, 843, 900, 981, 1015, 1138, 1139};
inline constexpr int32_t MaterialBossesD[] = {764, 1017, 1120};  // fingermageboss, siegebeastMapBoss, KanemithBoss
inline constexpr int32_t DungeonMidBosses[] = {760, 1121, 1122};  // +0x3c
inline constexpr int32_t UniqueMapBosses[] = {1075, 1077, 1078, 1079, 1080, 1111,
                                              1113, 1165, 1181, 1183, 1191, 1192};  // +0x44, with minions

constexpr auto In(const auto& ids, int32_t id) noexcept -> bool {
	return std::ranges::find(ids, id) != std::end(ids);
}
constexpr auto IsTierBoss(int32_t id) noexcept -> bool {
	return In(MaterialBossesA, id) || In(MaterialBossesB, id) || In(MaterialBossesC, id);
}
constexpr auto IsDungeonBoss(int32_t id) noexcept -> bool {
	return In(MaterialBossesD, id);
}
// PD2's 0x10371300, and the death context's boss flag +0x48
constexpr auto IsMapBoss(int32_t id) noexcept -> bool {
	return IsTierBoss(id) || IsDungeonBoss(id) || In(DungeonMidBosses, id) || In(UniqueMapBosses, id);
}

inline constexpr int32_t LernaeanHydra1 = 1061;  // PD2 1044: only the extra boss test adds it (0x1038d297)
constexpr auto IsExtraBoss(int32_t id) noexcept -> bool {
	return id == LernaeanHydra1 || IsMapBoss(id);
}

// The death context's roll multiplier +0x50: 2 for a fortified monster (map_glob_skirmish_mode above 0) that is no boss
constexpr auto DropRollMultiplier(int32_t skirmish, int32_t id) noexcept -> int32_t {
	return skirmish > 0 && !IsMapBoss(id) ? 2 : 1;
}

// Crushing Blow's divisor on a prime evil (0x10346b3d): 30 on a map boss, else 70 + 10 per missing life percent
constexpr auto PrimeEvilBlowDivisor(int32_t id, int32_t lifePercent) noexcept -> double {
	return IsMapBoss(id) ? 30.0 : (100.0 - lifePercent) * 10.0 + 70.0;
}

}  // namespace native_area
