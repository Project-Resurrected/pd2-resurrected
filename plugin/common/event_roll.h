// PD2's map event roll and its room counts without engine types, so a host check covers it (plugin/tests/event_roll_check.cpp, #950).
#pragma once

#include <cstdint>

namespace pd2::event_roll {

inline constexpr int32_t NoEvent = 10, Altar = 19, Tomb = 21;
enum : int32_t { QualityNormal = 2, QualityMagic = 4 };  // D2R item qualities; anything else is rare or better

// PD2's draw (rand() % 12) -> event; 0 draws again (1.13c ids Mendeln 11 ... Tomb 21)
inline constexpr int32_t Draws[12] = {0, 11, 12, 0, 14, 15, 16, 0, 18, 19, 20, 21};

// The percent chance a map of `quality` carries an event
constexpr auto Chance(int32_t quality) noexcept -> int32_t { return quality == QualityNormal ? 11 : quality == QualityMagic ? 17 : 34; }

// `rand` is the CRT's rand(); a forced map always draws (up to 40 times) and never takes the Altar.
// `tombOpen` false (the Bitter Depths is not built, #965) re-draws the Tomb, so no portal opens to a level with no preset.
template <class Rand>
auto Pick(int32_t quality, bool forced, Rand&& rand, bool tombOpen = true) noexcept -> int32_t {
	int32_t event = 0;
	if (forced || rand() % 100 < Chance(quality)) {
		for (int draw = 0; draw < 40 && event == 0; ++draw) {
			const int32_t e = Draws[rand() % 12];
			event = (forced && e == Altar) || (!tombOpen && e == Tomb) ? 0 : e;
		}
	}
	return event != 0 ? event : NoEvent;
}

// PD2's 0x1038b1d0: the rooms made that count as 100% progress on a map level, by native level id (the comment: PD2's id
// and name). It is about what a full clear makes. The level's own room count is no use here: most of a map's layout is
// void, so a cleared Tomb Map has made 197 of 1,024 rooms.
struct LevelRooms {
	int16_t level, rooms;
};
inline constexpr LevelRooms MapRooms[] = {
	{171, 210},  // 174 Ruined Cistern Map
	{172, 240},  // 139 Siege Map
	{173, 210},  // 141 Sewers
	{174, 220},  // 142 Arcane
	{175, 200},  // 143 Kurast
	{176, 220},  // 144 River Of Blood
	{177, 270},  // 145 Lava
	{178, 180},  // 146 Ice Map
	{179, 210},  // 147 Desert Map
	{180, 240},  // 148 Jungle Map
	{181, 180},  // 149 Fortress Map
	{182, 190},  // 150 Throne Map
	{183, 170},  // 151 Tomb Map
	{184, 190},  // 154 Graveyard Map
	{185, 160},  // 155 Caldeum Map
	{186, 170},  // 156 Pandemonium Map
	{187, 120},  // 158 Spider Map
	{188, 240},  // 160 Frozen Forest Map
	{191, 220},  // 167 Library Map
	{192, 200},  // 169 Westmarch Map
	{193, 210},  // 170 Crypts Map
	{196, 230},  // 175 Ashen Plains Map
	{208, 180},  // 190 Skovos Stronghold Map
	{209, 260},  // 191 Demon Road Map
	{211, 280},  // 193 Halls of Torture Map
	{219, 270},  // 201 Kyovoshad Map
};
constexpr auto RoomsOf(int32_t level) noexcept -> int32_t {
	for (const LevelRooms& r : MapRooms) {
		if (r.level == level) {
			return r.rooms;
		}
	}
	return 200;  // PD2's count for a level it does not name
}

}  // namespace pd2::event_roll
