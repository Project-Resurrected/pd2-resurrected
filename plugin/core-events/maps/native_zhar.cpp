// Native PD2 maps, B5 (#2364): Zhar's Sanctum's seals (docs/pd2/map-system-dll.md, section 6). Recovered from old
// core-maps zhar.cpp (d50c5ecd^), levels re-keyed to the native block: the library hub (native 197, PD2 176) and three
// wings (198-200, PD2 177-179). PD2's preset rewrite 0x1038bfc0 places their portals and tomes:
// - in the hub, placeholders A-C each get an open portal (PD2's `zharportal_blue`; here `zharportal_travel`, its copy
//   that is red in HD as in Legacy, #3575), linked both ways to a second one at spot 11 of wing 198, 199 or 200
//   (0x1038a1f0, 0x1038a510);
// - in each wing, placeholder A gets a closed portal back to the hub and placeholder B a tome (`ZharTomeObject`). The
//   game seed (game +0x7c, mod 3) picks the wing whose portal is red (`zharportal_red`); it leads to the hub's spot 0.
//   Until its tome is read the seal is `zharportal_closed`, which has no portal effect in HD (#3573).
//   The two blue ones lead to `empty` markers by the hub's spot 11: (-0x19, +0xf), (-0x19, -0x19), (+0xf, -0x19).
// PD2's object operate 0x103aa670 (operate 80, merged into D2R's free slot 64) runs them all, in Zhar's map only:
// an open portal warps through PD2's portal operate (0x103a9780); a tome opens the portal in its rooms (blue first)
// and steps the sanctum's progress (game +0x262a, native_unique::ZharProgressKey): a blue seal 0 -> 1 -> 2, the red
// one to 3. Each step and each tome plays one of Zhar's taunts to the players in the level (sounds 4704-4707). Anything
// else is refused with the player's "can't" sound (0x13). A trip to a wing whose DS1 is not installed is refused
// (native_open::LevelBuilt): it would crash on entry.
//
// No PluginSDK service places preset objects, operates objects or moves a player between levels, so these are the
// preset spawn hook (map_open.cpp, which then skips the placeholder) and the room populate hook (map_events.cpp, for
// the DS1s' placeholders D2R drops), one operate table slot (a MutationService byte
// patch) and engine calls, as the uber portals' (map_open.cpp).
#include "native_unique.h"

#include "native_open.h"

#include "level_fx.h"
#include "log.h"
#include "open_gate.h"

#include <atomic>
#include <cstdio>
#include <random>
#include <utility>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using native_unique::ZharRed;

// The hub and its wings, in act V
constexpr int32_t Hub = native_unique::ZharHub, FirstWing = native_unique::ZharFirstWing, Wings = native_unique::ZharWings;
constexpr int32_t Act = 4;
constexpr int32_t BluePortal = native_unique::ZharBlue, Tome = native_unique::ZharTome;
constexpr int32_t Travel = native_unique::ZharTravel, Closed = native_unique::ZharClosed;
constexpr int32_t PlaceholderA = native_unique::PlaceholderObjA, PlaceholderB = PlaceholderA + 1;
constexpr int32_t UnitObject = 2;
constexpr int32_t ObjectOperateZhar = 64;  // D2R's free operate slot that PD2's operate 80 takes (tools/pd2_ids.py)
constexpr int32_t ModeClosed = 0, ModeOpening = 1, ModeOpen = 2;
constexpr int32_t Cant = 0x13;  // the player's "can't" sound, as PD2 0x1036d1b0 attaches it
// The spots PD2 0x1038a1f0 finds through 0x1038a000: D2Common's act spawn location, a special tile of the level's
// presets (levels Position 1), and the unit size it passes
constexpr int32_t WingSpot = 0xb, RedSpot = 0;
constexpr int32_t PortalSize = 3;
// The blue exits' offsets from the hub's spot 11, by wing
constexpr int32_t ExitOffsets[Wings][2] = {{-0x19, 0xf}, {-0x19, -0x19}, {0xf, -0x19}};
// The seal steps' sounds, 1-3; every tome plays ZharBook
constexpr int32_t Taunts[] = {native_unique::ZharIntro1, native_unique::ZharIntro2, native_unique::ZharIntro3};

// PD2's game +0x262a (native_unique.cpp reads it on the bosses' deaths) and the red wing (1-3; 0 before it is picked)
constexpr uint32_t ProgressKey = native_unique::ZharProgressKey;
constexpr uint32_t RedWingKey = 0x4e4d5a52;  // 'NMZR'
// One link per portal: the hub's three, the wings' entries, the wings' exits. Fields: unit id + 1, destination
// level, x, y (0, 0 for an exit: its spot is found on use)
constexpr uint32_t LinkKey = 0x4e4d6100;  // 'NMa' + (link << 2 | field)
constexpr int Links = 3 * Wings;
constexpr int HubLink = 0, EntryLink = Wings, ExitLink = 2 * Wings;

// The placeholders' spots in the hub's and wings' DS1s (subtiles from the level's origin; A-C in the hub, A-B in a wing).
// The DS1s give them PD2's negative object ids, which D2R drops (#2456), so the preset spawn never sees them and each
// room places its own from here (#2431). tools/tests/test_native_unique.py checks them against the DS1s.
struct Spot {
	int32_t level, id, x, y;
};
constexpr Spot Placeholders[] = {
	{Hub, PlaceholderA, 38, 78},           {Hub, PlaceholderA + 1, 38, 38},           {Hub, PlaceholderA + 2, 78, 38},
	{FirstWing, PlaceholderA, 303, 811},   {FirstWing, PlaceholderB, 305, 822},
	{FirstWing + 1, PlaceholderA, 157, 152}, {FirstWing + 1, PlaceholderB, 165, 160},
	{FirstWing + 2, PlaceholderA, 90, 670},  {FirstWing + 2, PlaceholderB, 73, 669},
};
constexpr int32_t SubtilesPerTile = 5;

std::atomic<uint32_t> g_portals {0};
std::atomic<uint32_t> g_tomes {0};
std::atomic<uint32_t> g_seals {0};
std::atomic<uint32_t> g_trips {0};
std::atomic<uint32_t> g_refused {0};
std::atomic<uint32_t> g_unbuilt {0};

auto Counter(Game* game, uint32_t key) noexcept -> int32_t* {
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

auto Field(Game* game, int link, int field) noexcept -> int32_t* {
	return Counter(game, LinkKey + (static_cast<uint32_t>(link) << 2 | static_cast<uint32_t>(field)));
}

// A link field's value (0 when the counter can't be had); read fresh, as a later counter can move the table
auto FieldValue(Game* game, int link, int field) noexcept -> int32_t {
	const int32_t* c = Field(game, link, field);
	return c != nullptr ? *c : 0;
}

auto SetLink(Game* game, int link, Unit* portal, int32_t level, int32_t x, int32_t y) noexcept -> void {
	const int32_t values[] = {static_cast<int32_t>(At<uint32_t>(portal, d2r::rva::UnitIdField)) + 1, level, x, y};
	for (int f = 0; f < 4; ++f) {
		if (int32_t* c = Field(game, link, f); c != nullptr) {
			*c = values[f];
		}
	}
}

auto LinkOf(Game* game, Unit* portal) noexcept -> int {
	const auto id = static_cast<int32_t>(At<uint32_t>(portal, d2r::rva::UnitIdField)) + 1;
	for (int link = 0; link < Links; ++link) {
		if (FieldValue(game, link, 0) == id) {
			return link;
		}
	}
	return -1;
}

// PD2 0x1038a060 for an object, then its mode: spawned at (x, y) in the room by `near` holding it. The room keeps its
// units once no player is near, as the rooms PD2's link 0x1038a510 marks (0x1030a9c0); a portal gets its level.
auto Spawn(Game* game, void* near, int32_t row, int32_t x, int32_t y, int32_t mode, int32_t level) noexcept -> Unit* {
	using namespace d2r::rva;
	using SpawnFn = Unit* (*)(int32_t, int32_t, int32_t, int32_t, Game*, void*, int32_t, int32_t, int32_t,
	                          int32_t) noexcept;
	void* room = near != nullptr ? d2r::Engine<void* (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::RoomAtXY)(near, x, y) : nullptr;
	Unit* unit = room != nullptr ? d2r::Engine<SpawnFn>(d2r::sig::SpawnUnit)(UnitObject, row, x, y, game, room, 1, 1, 0, 0)
	                             : nullptr;
	if (unit == nullptr) {
		plog::Warn("zhar: no object %d at (%d, %d)", row, x, y);
		return nullptr;
	}
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetObjectMode)(unit, mode);
	if (level > 0) {
		d2r::Engine<void (*)(void*, int32_t) noexcept>(d2r::sig::RoomPortalMark)(room, 0);
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetPortalLevel)(unit, level);
	}
	return unit;
}

// PD2 0x1038a000: a level's spawn spot, the level built if needed. Null when the act or the spot is missing.
auto SpawnSpot(Game* game, int32_t level, int32_t spot, int32_t* x, int32_t* y) noexcept -> void* {
	using namespace d2r::rva;
	if (At<uint64_t>(game, GameActCount) <= Act || At<void**>(game, GameActs)[Act] == nullptr) {
		return nullptr;
	}
	return d2r::Engine<void* (*)(uint32_t, void*, int32_t, int32_t, int32_t*, int32_t*, int32_t) noexcept>(d2r::sig::ActSpawnSpot)(
		d2r::DataFlag(game), At<void**>(game, GameActs)[Act], level, spot, x, y, PortalSize);
}

auto RedWing(Game* game) noexcept -> int {
	int32_t* red = Counter(game, RedWingKey);
	if (red == nullptr) {
		return 0;
	}
	if (*red == 0) {
		// shortcut: PD2 takes the game seed (game +0x7c) mod 3; here a per-thread generator picks it once per game
		thread_local std::minstd_rand rng {std::random_device {}()};
		*red = 1 + static_cast<int32_t>(rng() % Wings);
		plog::Info("zhar: wing %d holds the red seal", FirstWing + *red - 1);
	}
	return *red - 1;
}

auto Coords(Unit* unit) noexcept -> std::pair<int32_t, int32_t> {
	int32_t xy[2] = {};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(unit, xy);
	return {xy[0], xy[1]};
}

auto LevelOf(Unit* unit) noexcept -> int32_t {
	using namespace d2r::rva;
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit);
	return room != nullptr ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : -1;
}

// PD2 0x1038d3a0: the first object of `row` in the player's room or the rooms next to it, whatever its mode
auto FindNear(Unit* player, int32_t row) noexcept -> Unit* {
	using namespace d2r::rva;
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(player);
	void** rooms = nullptr;
	uint32_t count = 0;
	if (room != nullptr) {
		d2r::Engine<void (*)(void*, void***, uint32_t*) noexcept>(d2r::sig::NearRooms)(room, &rooms, &count);
	}
	for (uint32_t r = 0; rooms != nullptr && r < count; ++r) {
		for (auto* unit = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::RoomFirstUnit)(rooms[r]); unit != nullptr;
		     unit = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::NextUnitInRoom)(unit)) {
			if (At<int32_t>(unit, UnitType) == UnitObject && At<int32_t>(unit, UnitClassId) == row) {
				return unit;
			}
		}
	}
	return nullptr;
}

// The room holding (x, y) of `level`, reached from a spot next to it: RoomAtXY only sees the rooms around its start
auto RoomBySpot(Game* game, int32_t level, int32_t spot, int32_t x, int32_t y) noexcept -> void* {
	int32_t sx = 0, sy = 0;
	void* near = SpawnSpot(game, level, spot, &sx, &sy);
	return near != nullptr ? d2r::Engine<void* (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::RoomAtXY)(near, x, y) : nullptr;
}

// The player goes to (x, y) in `level`, as PD2's linked portals put a player by the partner portal or marker. `spot` is
// the level's spot by (x, y). No trip when (x, y) has no room: the hub's own arrival is beside Zhar (#3572).
auto Warp(Game* game, Unit* player, int32_t level, int32_t spot, int32_t x, int32_t y) noexcept -> bool {
	if (RoomBySpot(game, level, spot, x, y) == nullptr) {
		plog::Warn("zhar: no trip, no room at (%d, %d) by spot %d of level %d", x, y, spot, level);
		return false;
	}
	d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::WarpToLevel)(game, player, level, 0);
	void* room = LevelOf(player) == level ? RoomBySpot(game, level, spot, x, y) : nullptr;
	if (room == nullptr) {
		plog::Warn("zhar: the warp to (%d, %d) in level %d left the player in %d", x, y, level, LevelOf(player));
		return false;
	}
	d2r::Engine<void (*)(Game*, Unit*, void*, int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::TeleportUnit)(
		game, player, room, x, y, 0, 0);
	const auto [px, py] = Coords(player);
	plog::Info("zhar: player to level %d at (%d, %d), aimed (%d, %d) (%u trips)", level, px, py, x, y, ++g_trips);
	return true;
}

// A hub portal's trip. PD2 makes the wing's partner portal when the hub's placeholder spawns; here it is made on the
// first trip, so no other level is built inside the preset spawn
auto HubTrip(Game* game, Unit* player, Unit* portal, int link) noexcept -> bool {
	const int32_t wing = FirstWing + (link - HubLink);
	if (!native_open::LevelBuilt(wing)) {
		plog::Warn("zhar: no trip to level %d, its DS1 is not installed (%u)", wing, ++g_unbuilt);
		return false;
	}
	if (FieldValue(game, link, 2) == 0) {
		int32_t x = 0, y = 0;
		void* room = SpawnSpot(game, wing, WingSpot, &x, &y);
		Unit* entry = room != nullptr ? Spawn(game, room, Travel, x, y, ModeOpen, Hub) : nullptr;
		if (entry == nullptr) {
			plog::Warn("zhar: no partner portal at spot %d of level %d", WingSpot, wing);
			return false;
		}
		const auto [hx, hy] = Coords(portal);
		SetLink(game, EntryLink + (link - HubLink), entry, Hub, hx, hy);
		SetLink(game, link, portal, wing, x, y);
		plog::Info("zhar: level %d's portal at (%d, %d), linked to the hub's at (%d, %d) (%u portals)", wing, x, y, hx,
		           hy, ++g_portals);
	}
	return Warp(game, player, wing, WingSpot, FieldValue(game, link, 2), FieldValue(game, link, 3));
}

// An exit's trip: the red one to the hub's spot 0, a blue one to its marker by the hub's spot 11
auto ExitTrip(Game* game, Unit* player, int link) noexcept -> bool {
	const int wing = link - ExitLink;
	const bool red = wing == RedWing(game);
	int32_t x = 0, y = 0;
	const int32_t spot = red ? RedSpot : WingSpot;
	if (SpawnSpot(game, Hub, spot, &x, &y) == nullptr) {
		plog::Warn("zhar: no spot %d in the hub", spot);
		return false;
	}
	if (!red) {
		x += ExitOffsets[wing][0];
		y += ExitOffsets[wing][1];
	}
	return Warp(game, player, Hub, spot, x, y);
}

auto Refuse(Unit* player) noexcept -> int32_t {
	// PD2 attaches the sound with no target unit; D2R's own refusals (map_open.cpp) pass the player
	d2r::Engine<void (*)(Unit*, int32_t, Unit*) noexcept>(d2r::sig::ClientMessage)(player, Cant, player);
	++g_refused;
	return 0;
}

// PD2 0x103aa670, a tome's part: the closed seal in the tome's rooms opens. PD2 sets the portal's own mode; here the
// closed seal's object gives way to the blue or red portal's, as D2R's HD portal effect plays in every mode (#3573)
auto ReadTome(Game* game, Unit* player, Unit* tome) noexcept -> int32_t {
	using namespace d2r::rva;
	if (At<int32_t>(tome, UnitMode) == ModeOpen) {
		return 0;
	}
	Unit* closed = FindNear(player, Closed);
	const int32_t level = closed != nullptr ? LevelOf(closed) : -1;
	const int wing = level - FirstWing;
	if (wing < 0 || wing >= Wings) {
		plog::Warn("zhar: tome read with no closed seal near");
		return Refuse(player);
	}
	const bool blue = wing != RedWing(game);
	const int32_t row = blue ? BluePortal : ZharRed;
	const auto [x, y] = Coords(closed);
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(closed);
	// PD2: the portal opens over its mode 1 frames (objects FrameCnt1), then event 1 sets mode 2
	Unit* portal = Spawn(game, room, row, x, y, ModeOpening, Hub);
	if (portal == nullptr) {
		return Refuse(player);
	}
	SetLink(game, ExitLink + wing, portal, Hub, 0, 0);
	// as D2R's operate 15 removes a used portal: the room's clients are told, then the unit is freed
	d2r::Engine<void (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::RoomUnitRemoved)(
		room, UnitObject, static_cast<int32_t>(At<uint32_t>(closed, UnitIdField)));
	d2r::Engine<void (*)(Game*, Unit*) noexcept>(d2r::sig::RemoveUnit)(game, closed);
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetObjectMode)(tome, ModeOpen);
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ObjectRecord)(
		d2r::DataFlag(game), row);
	if (record != nullptr) {
		const int32_t open = At<int32_t>(game, GameFrame) + 1 + static_cast<int32_t>(At<uint32_t>(record, ObjOpenFrames) >> 8);
		d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::AddUnitEvent)(
			game, portal, UnitEventOpen, open, 0, 0, 0);
	}
	int32_t* progress = Counter(game, ProgressKey);
	const int32_t before = progress != nullptr ? *progress : -1;
	if (progress != nullptr && *progress < (blue ? 2 : 3)) {
		*progress = blue ? *progress + 1 : 3;
		++g_seals;
		PlayLevelSound(game, level, Taunts[*progress - 1]);
		plog::Info("zhar: seal step %d -> %d (%s seal), sound %d", before, *progress, blue ? "blue" : "red",
		           Taunts[*progress - 1]);
	}
	PlayLevelSound(game, level, native_unique::ZharBook);
	plog::Info("zhar: tome read, %s portal at (%d, %d) opens, progress %d, sound %d (%u tomes)", blue ? "blue" : "red",
	           x, y, progress != nullptr ? *progress : -1, native_unique::ZharBook, ++g_tomes);
	return 1;
}

// PD2 0x103aa670
auto OperateZhar(ObjectOperate* args) noexcept -> int32_t {
	using namespace d2r::rva;
	Game* game = args->game;
	Unit* player = args->player;
	Unit* object = args->object;
	if (game == nullptr || player == nullptr || object == nullptr) {
		return 0;
	}
	const int32_t row = At<int32_t>(object, UnitClassId);
	if (row != Tome && row != BluePortal && row != ZharRed && row != Travel && row != Closed) {
		return 0;  // D2R's own operate 64 user (objects `Ancient Statue 2`) keeps the empty slot's nothing
	}
	if (native_unique::OpenMap(game) != native_unique::Map::Zhar) {
		return Refuse(player);
	}
	if (row == Tome) {
		return ReadTome(game, player, object);
	}
	if (row == Closed || At<int32_t>(object, UnitMode) != ModeOpen) {
		return Refuse(player);
	}
	const int link = LinkOf(game, object);
	bool went = false;
	if (link >= HubLink && link < EntryLink) {
		went = HubTrip(game, player, object, link);
	} else if (link >= EntryLink && link < ExitLink) {
		// the hub's three portals stand around its spot 11
		went = Warp(game, player, FieldValue(game, link, 1), WingSpot, FieldValue(game, link, 2), FieldValue(game, link, 3));
	} else if (link >= ExitLink) {
		went = ExitTrip(game, player, link);
	} else {
		plog::Warn("zhar: portal %d at level %d has no link", row, LevelOf(object));
	}
	return went ? 1 : Refuse(player);
}

}  // namespace

namespace native_unique {

auto ZharPreset(Game* game, void* room, const uint8_t* preset) noexcept -> bool {
	using namespace d2r::rva;
	if (At<int32_t>(preset, PresetType) != UnitObject) {
		return false;
	}
	const int32_t level = d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room);
	const int32_t id = At<int32_t>(preset, PresetId);
	if (level < Hub || level >= FirstWing + Wings || id < PlaceholderA || id > PlaceholderA + 2 ||
	    (level != Hub && id != PlaceholderA && id != PlaceholderB)) {
		return false;
	}
	const int32_t x = At<int32_t>(room, RoomX) + At<int32_t>(preset, PresetX);
	const int32_t y = At<int32_t>(room, RoomY) + At<int32_t>(preset, PresetY);
	if (level == Hub) {
		const int link = HubLink + (id - PlaceholderA);
		if (Unit* portal = Spawn(game, room, Travel, x, y, ModeOpen, FirstWing + (id - PlaceholderA)); portal) {
			SetLink(game, link, portal, FirstWing + (id - PlaceholderA), 0, 0);
			plog::Info("zhar: hub portal %d at (%d, %d) to level %d (%u portals)", link, x, y,
			           FirstWing + (id - PlaceholderA), ++g_portals);
		}
		return true;
	}
	const int wing = level - FirstWing;
	if (id == PlaceholderA) {
		const bool red = wing == RedWing(game);
		if (Unit* portal = Spawn(game, room, Closed, x, y, ModeClosed, Hub); portal) {
			SetLink(game, ExitLink + wing, portal, Hub, 0, 0);
			plog::Info("zhar: level %d's closed %s seal portal at (%d, %d) (%u portals)", level, red ? "red" : "blue", x,
			           y, ++g_portals);
		}
	} else if (id == PlaceholderB && Spawn(game, room, Tome, x, y, ModeClosed, 0) != nullptr) {
		plog::Info("zhar: level %d's tome at (%d, %d)", level, x, y);
	}
	return true;
}

auto ZharRoom(Game* game, void* room, int32_t level) noexcept -> void {
	using namespace d2r::rva;
	if (level < Hub || level >= FirstWing + Wings || room == nullptr || OpenMap(game) != Map::Zhar) {
		return;
	}
	void* drlgRoom = At<void*>(room, RoomDrlg);
	void* drlgLevel = drlgRoom != nullptr ? At<void*>(drlgRoom, DrlgRoomLevel) : nullptr;
	if (drlgLevel == nullptr) {
		return;
	}
	for (const Spot& spot : Placeholders) {
		const int32_t dx = At<int32_t>(drlgLevel, LevelTileX) * SubtilesPerTile + spot.x - At<int32_t>(room, RoomX);
		const int32_t dy = At<int32_t>(drlgLevel, LevelTileY) * SubtilesPerTile + spot.y - At<int32_t>(room, RoomY);
		if (spot.level != level || dx < 0 || dy < 0 || dx >= At<int32_t>(room, RoomWidth) ||
		    dy >= At<int32_t>(room, RoomHeight)) {
			continue;
		}
		// The preset the DS1 would have given the room: only the fields ZharPreset reads
		alignas(int32_t) uint8_t preset[PresetY + sizeof(int32_t)] = {};
		*reinterpret_cast<int32_t*>(preset + PresetType) = UnitObject;
		*reinterpret_cast<int32_t*>(preset + PresetId) = spot.id;
		*reinterpret_cast<int32_t*>(preset + PresetX) = dx;
		*reinterpret_cast<int32_t*>(preset + PresetY) = dy;
		ZharPreset(game, room, preset);
	}
}

auto InstallZhar(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	using namespace d2r::rva;
	using OperateFn = int32_t (*)(ObjectOperate*) noexcept;
	// The table slot is empty in D2R; the patch writes the operate's address there (MutationService, AGENTS.md)
	static constexpr uint8_t Empty[8] = {};
	const bool on = context->PatchWriteU64(ObjectOperateTable + static_cast<uint64_t>(ObjectOperateZhar) * 8, Empty,
	                                       sizeof(Empty), reinterpret_cast<uint64_t>(static_cast<OperateFn>(OperateZhar)));
	std::snprintf(report, reportSize, "seal operate %d%s", ObjectOperateZhar, on ? "" : " (slot not empty)");
	return on;
}

auto ZharCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "zhar: %u seal portals, %u tomes read, %u seal steps, %u trips, %u refused (%u to unbuilt wings)",
	              g_portals.load(), g_tomes.load(), g_seals.load(), g_trips.load(), g_refused.load(), g_unbuilt.load());
}

}  // namespace native_unique
