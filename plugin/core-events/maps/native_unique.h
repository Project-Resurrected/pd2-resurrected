// Native PD2 maps, B5 (#2364): the unique maps' boss deaths, the Outer Void's bosses and links (native_unique.cpp) and
// Zhar's Sanctum's seals (native_zhar.cpp). Recovered from old core-maps unique_maps.cpp and zhar.cpp (d50c5ecd^), levels
// re-keyed to the native block. PD2 keys each rule on the game's map event (+0x1df4), which opening a unique map sets
// to that map's value (0x10383060); here it is the open map's entry level (native_map::NativeMapLevel), the same fact.
// Ids are named for tools/tests/test_native_unique.py: `// monstats X`, `// objects X`, `// levels X`, `// sounds X` (row ids without
// the `Expansion` divider, as the game loads them).
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

namespace native_unique {

// --- Levels (native ids; PD2's in the comments) ----------------------------------------------------------------------

inline constexpr int32_t Harrogath = 109;     // levels Act 5 - Town
inline constexpr int32_t ZharHub = 197;       // levels Zhar Library (PD2 176)
inline constexpr int32_t ZharFirstWing = 198; // levels Zhar Rivers (PD2 177); 199 Ice and 200 Kurast follow
inline constexpr int32_t ZharWings = 3;
inline constexpr int32_t OuterVoid = 201;     // levels Outer Void Map (PD2 180)
inline constexpr int32_t Hellcaves = 202;     // levels Hellcaves (PD2 181): the Warlord of Blood's entry
inline constexpr int32_t Fortress = 203;      // levels Hellcave Fortress (PD2 182)
inline constexpr int32_t Gardens = 204;       // levels Fallen Gardens (PD2 183)
inline constexpr int32_t DiamondGate = 205;   // levels Diamond Gate (PD2 184)
inline constexpr int32_t Imperial = 210;      // levels Imperial Palace Map (PD2 192)
inline constexpr int32_t ImperialArena = 212; // levels Imperial Boss Map (PD2 194)
inline constexpr int32_t Ureh = 213;          // levels Ureh City Map (PD2 195)

// --- Monsters --------------------------------------------------------------------------------------------------------

inline constexpr int32_t Zhar = 1075;          // monstats ZharTheMad
inline constexpr int32_t ZharBigHead = 1078;   // monstats ZharMiniBossBigHead
inline constexpr int32_t ZharBaboon = 1079;    // monstats ZharMiniBossBaboon
inline constexpr int32_t ZharCantor = 1080;    // monstats ZharMiniBossCantor
inline constexpr int32_t Warlord = 1077;       // monstats WarlordOfBlood
inline constexpr int32_t DemonPillar = 1074;   // monstats demonpillar
inline constexpr int32_t Iskatu = 1111;        // monstats Iskatu
inline constexpr int32_t Rakanoth = 1113;      // monstats Rakanoth
inline constexpr int32_t Kamyr = 1165;         // monstats ImperialPalaceMiniBoss
inline constexpr int32_t ImperialBoss = 1183;  // monstats ImperialPalaceBoss
inline constexpr int32_t UrehBoss = 1191;      // monstats CityofUrehBoss
inline constexpr int32_t VoidPlaceholderA = 755;  // monstats lesserhydra1 (PD2 738); B and C follow

// --- Objects ---------------------------------------------------------------------------------------------------------

inline constexpr int32_t RedPortal = 587;      // objects xactportal_red
inline constexpr int32_t GhostlyPortal = 588;  // objects xactportal_ghostly
inline constexpr int32_t GoldPortal = 589;     // objects xactportal_gold
inline constexpr int32_t ZharBlue = 601;       // objects zharportal_blue
inline constexpr int32_t ZharRed = 602;        // objects zharportal_red
// PD2R's own copies of zharportal_blue, for their HD looks: always red, and the seal's before its tome is read
inline constexpr int32_t ZharTravel = 634;     // objects zharportal_blue (Class zharportal_travel)
inline constexpr int32_t ZharClosed = 635;     // objects zharportal_blue (Class zharportal_closed)
inline constexpr int32_t ZharTome = 603;       // objects ZharTomeObject
inline constexpr int32_t PlaceholderObjA = 604;  // objects preset_placeholder_A; B and C follow

// --- Sounds ----------------------------------------------------------------------------------------------------------

inline constexpr int32_t ZharIntro1 = 11917;   // sounds zhar_intro1 (PD2 4704)
inline constexpr int32_t ZharIntro2 = 11918;   // sounds zhar_intro2 (PD2 4705)
inline constexpr int32_t ZharIntro3 = 11919;   // sounds zhar_intro3 (PD2 4706)
inline constexpr int32_t ZharBook = 11920;     // sounds zhar_book (PD2 4707)

// The unique map a native entry level opens (PD2's values 0x1e-0x23 by entry level, 0x10383060)
enum class Map : uint8_t { None, Zhar, Warlord, Gardens, OuterVoid, Imperial, Ureh };
constexpr auto MapOf(int32_t entry) noexcept -> Map {
	switch (entry) {
	case ZharHub: return Map::Zhar;
	case Hellcaves: return Map::Warlord;
	case Gardens: return Map::Gardens;
	case OuterVoid: return Map::OuterVoid;
	case Imperial: return Map::Imperial;
	case Ureh: return Map::Ureh;
	default: return Map::None;
	}
}
static_assert(MapOf(197) == Map::Zhar && MapOf(213) == Map::Ureh && MapOf(212) == Map::None && MapOf(215) == Map::None);

// The open map of this game (Map::None when none or not a unique one)
auto OpenMap(d2r::Game* game) noexcept -> Map;

// PD2 0x10378d80's unique map entries and 0x10379170, from key_drops.cpp's death listener
void UniqueMapDeath(d2r::Game* game, d2r::Unit* monster) noexcept;

using PresetSpawnFn = void (*)(d2r::Game* game, void* room, const uint8_t* preset) noexcept;
// PD2 0x1038bfc0 for the Outer Void and Zhar's Sanctum, from map_open.cpp's OnPresetSpawn. True when it took the preset.
auto UniquePreset(d2r::Game* game, void* room, uint8_t* preset, PresetSpawnFn spawn) noexcept -> bool;
// The Outer Void's DS1 placeholders, which D2R drops (#2477), from map_events.cpp's room populate
auto VoidRoom(d2r::Game* game, void* room, int32_t level) noexcept -> void;
// An Outer Void portal's link, from the portal operate (map_open.cpp). True when it moved the player.
auto OuterVoidWarp(d2r::Game* game, d2r::Unit* player, d2r::Unit* portal) noexcept -> bool;
// PD2 0x1036fef0: in the Warlord of Blood's map, a Hellcave Fortress room over his arena spawns no monsters.
auto WarlordArenaRoom(d2r::Game* game, void* room, int32_t level) noexcept -> bool;

// native_zhar.cpp: the hub's and wings' placeholder objects (true when taken) and the seal operate's install
auto ZharPreset(d2r::Game* game, void* room, const uint8_t* preset) noexcept -> bool;
// The same for a room's DS1 placeholders, which D2R drops (#2431), from map_events.cpp's room populate
auto ZharRoom(d2r::Game* game, void* room, int32_t level) noexcept -> void;
auto InstallZhar(const D2RL::PluginContext* context, char* report, size_t size) noexcept -> bool;
void ZharCounters(char* out, size_t size) noexcept;

// PD2's Zhar's Sanctum progress (game +0x262a): seals step it 0-3, Zhar's death sets 4. Both files read it.
inline constexpr uint32_t ZharProgressKey = 0x4e4d5a50;  // 'NMZP'

}  // namespace native_unique
