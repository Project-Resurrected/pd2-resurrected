// PD2's uber entry split out of map_open.cpp (#943), unchanged: opening an uber area at the Blood Fountain, the portal
// entry's area rules (heal, pets, buffs), the grey re-entry portals, the boss rooms kept and the uber levels' missing
// waypoints. The ubers lane's (docs/features/uber-bosses.md); map_open.cpp keeps the item spell hooks and calls these.
#include "uber_entry.h"
#include "maps/native_dungeon.h"

#include "ai_hooks.h"
#include "arena_spots.h"
#include "log.h"
#include "mod_resources.h"
#include "placements.h"
#include "rathma.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <iterator>
#include <string>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t Hell = 2;
constexpr int32_t Harrogath = 109;
constexpr int32_t UnitObject = 2;  // D2's unit type of an object
constexpr int32_t MinCharLevel = 80;
constexpr int32_t StatLevel = 12;      // itemstatcost level
// Uber keys: Diablo Clone `dcma`, Rathma `rtma`, Lucion `luca`, Uber Tristram `ubtm` (PD2 levels 137, 161, 188, 185
// in the port's ids)
// The levels are bound in plugin/placements/ (the uber flag marks these four)
auto UberTristram() noexcept -> int32_t {
	return placements::LevelOf("tristram");
}
// PD2 0x1037d840 is a squared distance to the Blood Fountain (5074, 5114): the user must be within 0x95 of it, and
// the warp takes every player under 0x96
constexpr int32_t FountainUse = 0x95, FountainWarp = 0x96;
constexpr int32_t StatUberTier = 370;  // uber_difficulty (PD2 185): the key's tier, 0-2
// The game counter keys of the open uber fight: its tier (PD2 game +0x2629) and entries (+0x2628)
constexpr uint32_t TierKey = 0x55425254;   // 'UBRT'
constexpr uint32_t EntryKey = 0x55425245;  // 'UBRE'
// PD2's three tier-0 re-entry portals (object 595 `xactportal_grey`, the port's 598) around the fountain
constexpr int32_t GreyPortal = 598;
constexpr const char* GreyPortalIds[] = {"grey0", "grey1", "grey2"};  // placements/uber_entry.cpp
constexpr int32_t CantEnter = 0x14;  // operate 15's refusal message
// The bosses PD2's entry heals by 20% of max life (its set 0x105deec4): Dclone, Rathma and Mendeln and their clones,
// Lucion, in the port's monstats ids
constexpr int32_t UberBosses[] = {806, 950, 951, 952, 953, 1129};
constexpr int32_t MapEventState = 259;  // states `mapevent` (PD2 213)
// PD2 removes the waypoints on arriving in its 137, 161-163 and 185 (and D2R's Uber Tristram 136, turned off)
// PD2 0x1037f4a0: the states stripped on entering an uber area, in the port's ids: enchant, coldenchant, venomclaws,
// shout, battleorders, battlecommand, wolf, bear, fade, quickness, energyshield, shiverarmor, chillingarmor, bonearmor,
// cyclonearmor, bladeshield, holyshield, holysword, thunderstorm, thawing, antidote, the ten shrine states,
// monsterset, blood_mana, battlecry, openwounds, freeze, cold
constexpr int32_t StrippedStates[] = {16,  223, 31,  26,  32,  51,  139, 140, 159, 157, 30,  88,  20,
                                      14,  151, 158, 101, 279, 38,  179, 178, 128, 129, 130, 131, 132,
                                      133, 134, 135, 136, 137, 176, 114, 89,  62,  1,   11};
static_assert(std::size(StrippedStates) == 37);
// PD2 0x1037fb10 walks every pet type but 3 (`irongolem`, #3050)
// shortcut: 31 pet types; row 31 (`hireablelight`, #1953) only lends the Light Ascendant its icon and holds no
// pets. Read the count from the tables if a row that holds pets is ever added
constexpr int32_t PetTypes = 31, KeptPetType = 3, HirelingPetType = 7;


// The uber keys' own item spell (#951): the map open owns the item spell dispatchers and the map spell 16 (Cartographer
// then, maps/native_open.cpp now), and a key
// that took 16 reached no handler, so the keys (misc pSpell 19 in misc.txt) use D2R's free entry 19
// {check 0, use 0, keep 0}. Both of its handler indexes are slot 0, D2R's `mov al,1; ret` stub in the check table and
// the use table; the slots are written here (no hook), and every other item that reaches slot 0 passes (it did before).
constexpr int32_t UberKeySpell = 19, RiteOfPassage = 39;
constexpr int32_t CantDoThat = 0x15;
std::atomic<uint32_t> g_keyChecks {0};
std::atomic<uint32_t> g_keyRefused {0};
std::atomic<uint32_t> g_keyUses {0};
// Level 170's DS1, lvlprest.txt row 1095's File1 under data/global/tiles (#2321); set once at load
constexpr char FortDs1[] = "data/global/tiles/pd2r25d/uberdiablolvl.ds1";
bool g_fortReady = false;

std::atomic<uint32_t> g_ubers {0};
std::atomic<uint32_t> g_warped {0};
std::atomic<uint32_t> g_portals {0};
std::atomic<uint32_t> g_entries {0};
std::atomic<uint32_t> g_waypoints {0};
std::atomic<uint32_t> g_bossRoomsKept {0};
int32_t (*g_releasableOriginal)(void* act, void* room) noexcept = nullptr;

auto FountainDistance(Unit* player) noexcept -> int32_t {
	int32_t xy[2] = {};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(player, xy);
	const auto fountain = placements::SpotOf("harrogath", "fountain");
	return (xy[0] - fountain.x) * (xy[0] - fountain.x) + (xy[1] - fountain.y) * (xy[1] - fountain.y);
}

// PD2 0x1037fb10 (flag 0): every pet but the golems goes; the hireling is killed. PD2 also runs it on a player's death,
// where D2R runs 0x4ff000: that one kills the hireling through KillPetsOfType and leaves it on the owner's pet list,
// marked dead. RemovePet takes it off the list, and the save and the NPCs find the hireling only there, so it was gone
// for good with everything it wore (#3927).
// shortcut: D2R's RemovePet kills every pet, where PD2 removes the summons without a death; upgrade if their corpses
// in town matter
auto RemovePets(Game* game, Unit* player) noexcept -> int32_t {
	using namespace d2r::rva;
	const uint8_t* data = d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player);
	void* pets = data != nullptr ? At<void*>(data, PlayerPets) : nullptr;
	int32_t removed = 0;
	for (int32_t type = 0; pets != nullptr && type < PetTypes; ++type) {
		const uint8_t* entry = type == KeptPetType ? nullptr
			: d2r::Engine<uint8_t* (*)(uint32_t, void*, int32_t) noexcept>(d2r::sig::PetEntry)(d2r::DataFlag(game), pets, type);
		if (type == HirelingPetType) {
			if (entry != nullptr) {
				d2r::Engine<void (*)(Game*, Unit*, const uint8_t*, int32_t, int32_t) noexcept>(d2r::sig::KillPetsOfType)(
					game, player, entry, 1, 1);
			}
			continue;
		}
		// bounded by the count before, in case a kill ever leaves the pet on the list
		for (int32_t n = entry != nullptr ? At<int32_t>(entry, PetCount) : 0; n > 0; --n) {
			Unit* pet = d2r::Engine<Unit* (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::FirstPet)(game, player, type, 1);
			if (pet == nullptr) {
				break;
			}
			const int32_t id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(pet, __FILE__,
			                                                                                        __LINE__);
			d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::RemovePet)(game, player, id, 1);
			++removed;
		}
	}
	return removed;
}

// PD2 0x1037f4a0 (flag 1): each state off and its stat list freed, as RemoveSkillState does per state
auto StripStates(Game* game, Unit* player) noexcept -> int32_t {
	using namespace d2r::rva;
	int32_t stripped = 0;
	for (const int32_t state : StrippedStates) {
		void* list = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(player, state);
		if (list == nullptr) {
			continue;
		}
		d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateBit)(player, state, 0);
		d2r::Engine<void (*)(Unit*, void*) noexcept>(d2r::sig::DetachStatList)(player, list);
		d2r::Engine<void (*)(uint32_t, void*) noexcept>(d2r::sig::FreeStatList)(d2r::DataFlag(game), list);
		++stripped;
	}
	return stripped;
}

// How operate 15 removes a used portal: the room's clients are told, then the unit is freed. Returns its room.
auto RemoveObject(Game* game, Unit* object) noexcept -> void* {
	using namespace d2r::rva;
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(object);
	const int32_t id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(object, __FILE__, __LINE__);
	d2r::Engine<void (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::RoomUnitRemoved)(room, UnitObject, id);
	d2r::Engine<void (*)(Game*, Unit*) noexcept>(d2r::sig::RemoveUnit)(game, object);
	return room;
}

// Operate 15 then clears its room's portal mark; the grey portals share a room, so it is cleared with the last one
auto RemoveGreyPortal(Game* game, Unit* portal) noexcept -> void {
	using namespace d2r::rva;
	void* room = RemoveObject(game, portal);
	for (auto* unit = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::RoomFirstUnit)(room); unit != nullptr;
	     unit = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::NextUnitInRoom)(unit)) {
		if (At<int32_t>(unit, UnitType) == UnitObject && At<int32_t>(unit, UnitClassId) == GreyPortal) {
			return;
		}
	}
	d2r::Engine<void (*)(void*, int32_t) noexcept>(d2r::sig::RoomPortalMark)(room, 1);
}

// PD2 0x103a9780: each entry heals the fight's bosses by 20% of their max life, capped at max. They are still in the
// game because KeepBossRoom keeps their rooms.
// shortcut: the bosses are found by class in the level, where PD2 heals the ones its phase scripts registered; the
// ported scripts (dclone_ai.cpp, rathma_ai.cpp, lucion_ai.cpp) keep no such list
auto HealBosses(Game* game, int32_t level) noexcept -> int32_t {
	using namespace d2r::rva;
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	int32_t healed = 0;
	for (int bucket = 0; bucket < 128; ++bucket) {
		for (auto* unit = At<Unit*>(game, GameMonsters + bucket * 8); unit != nullptr;
		     unit = At<Unit*>(unit, UnitListNext)) {
			const int32_t classId = At<int32_t>(unit, UnitClassId);
			if (std::find(std::begin(UberBosses), std::end(UberBosses), classId) == std::end(UberBosses) ||
			    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(unit) != 0 || PlayerLevelId(unit) != level) {
				continue;
			}
			const int32_t max = stat(unit, StatMaxLife, 0);
			const int32_t before = stat(unit, StatLife, 0);
			// Summed in 64 bits, as Dclone's own heal (#3958): with three players Lucion's max is int32's own (0x7fffffff) at
			// tier 0 too, and from 80% life on the sum went below zero (#3986)
			const auto life = static_cast<int32_t>(std::min<int64_t>(max, static_cast<int64_t>(before) + max / 5));
			d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(unit, StatLife, life, 0);
			++healed;
		}
	}
	return healed;
}

// PD2 0x102fc6c0, on D2Game's room-release check: a room holding a live uber boss is never released, so the boss keeps
// its life between entries and HealBosses finds it. A hook: no SDK service covers room lifetime, and a room mark
// (RoomPortalMark) would stay on the room the boss walks out of.
// The boss is marked alone too: its next think starts PD2's 15-tick idle window (game+0x26fe, ai_hooks.h).
auto KeepBossRoom(void* act, void* room) noexcept -> int32_t {
	using namespace d2r::rva;
	for (auto* unit = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::RoomFirstUnit)(room); unit != nullptr;
	     unit = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::NextUnitInRoom)(unit)) {
		// Keep the stored boss and closed blockers available when the players leave their rooms.
		if (native_dungeon::KeepsRoom(unit, room)) {
			return 0;
		}
		// also an Outer Void boss (state `mapevent`): PD2 puts its list back when its room comes back (0x10371520 keeps
		// the state in D2Game's monster store, 0x10371590 remakes the list); keeping the room keeps the list
		if (At<int32_t>(unit, UnitType) == UnitMonster &&
		    (std::find(std::begin(UberBosses), std::end(UberBosses), At<int32_t>(unit, UnitClassId)) != std::end(UberBosses) ||
		     d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(unit, MapEventState) != 0) &&
		    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(unit) == 0) {
			MarkBossAlone(unit);
			++g_bossRoomsKept;
			return 0;
		}
	}
	return g_releasableOriginal(act, room);
}

// The retired Dclone arena, Lucion and Rathma used arrival spots to move players clear of the boss (#1260).
// Without an arrival spot or room, keep the warp's spawn, including the native Dclone fortress (#3179).
auto PlaceAtArrival(Game* game, Unit* player, int32_t level) noexcept -> void {
	using namespace d2r::rva;
	const placements::Binding* bound = placements::BindingAt(level);
	placements::Spot at{0, 0};
	void* near = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(player);
	if (bound == nullptr || near == nullptr || !ArenaSpotAt(level, "arrival", &at)) {
		return;
	}
	int32_t before[2] = {};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(player, before);
	// The arrival can be outside the rooms adjacent to the warp's spawn.
	void* room = LevelRoomAt(game, near, level, at.x, at.y);
	if (room == nullptr) {
		plog::Warn("uber: no room at %s's arrival (%d, %d), player left at (%d, %d)", bound->encounter, at.x, at.y,
		           before[0], before[1]);
		return;
	}
	d2r::Engine<void (*)(Game*, Unit*, void*, int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::TeleportUnit)(
		game, player, room, at.x, at.y, 0, 0);
	int32_t after[2] = {};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(player, after);
}

// PD2 0x1038a680: the user, then every other player in Harrogath at level 80+ within reach of the fountain, loses
// pets and buffs and is warped in. As in PD2, nobody else goes when the user does not arrive. Returns how many
// arrived.
// shortcut: pets go for everyone; PD2 removes them only when 0x1037c6a0 (not read yet) says so, read it if a pet
// ever stays in PD2
auto WarpGroup(Game* game, Unit* user, int32_t level) noexcept -> int32_t {
	using namespace d2r::rva;
	int32_t arrived = 0;
	const auto warp = [&](Unit* player) {
		const int32_t pets = RemovePets(game, player);
		const int32_t states = StripStates(game, player);
		d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::WarpToLevel)(game, player, level, 0);
		if (PlayerLevelId(player) == level) {
			PlaceAtArrival(game, player, level);
		}
		const int32_t now = PlayerLevelId(player);
		arrived += now == level ? 1 : 0;
	};
	// the others are picked before anyone moves, so a warp never runs while the client list is walked
	constexpr int MaxPlayers = 8;
	Unit* others[MaxPlayers] = {};
	int count = 0;
	for (auto* client = At<uint8_t*>(game, GameClients); client != nullptr && count < MaxPlayers;
	     client = At<uint8_t*>(client, ClientNext)) {
		Unit* player = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0);
		if (player != nullptr && player != user && PlayerLevelId(player) == Harrogath &&
		    d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(player, StatLevel, 0) >= MinCharLevel &&
		    FountainDistance(player) < FountainWarp) {
			others[count++] = player;
		}
	}
	warp(user);
	for (int i = 0; arrived > 0 && i < count; ++i) {
		warp(others[i]);
	}
	return arrived;
}

// PD2 0x10383060, tier 0: three grey portals to the level around the fountain. `near` is a room by the fountain.
// Each portal goes in `made`, null where none was made.
auto OpenGreyPortals(Game* game, void* near, int32_t level, Unit* (&made)[std::size(GreyPortalIds)]) noexcept -> int32_t {
	int32_t count = 0;
	for (size_t i = 0; i < std::size(GreyPortalIds); ++i) {
		const auto xy = placements::SpotOf("harrogath", GreyPortalIds[i]);
		made[i] = OpenPortalAt(game, near, GreyPortal, xy.x, xy.y, level);
		count += made[i] != nullptr ? 1 : 0;
	}
	return count;
}
}  // namespace


auto OpenUber(Game* game, Unit* player, Unit* item, int32_t level) noexcept -> void {
	const int32_t tier = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
		item, StatUberTier, 0);
	// the portals are made while the user still stands by the fountain, and taken back if the opening fails
	Unit* portals[std::size(GreyPortalIds)] = {};
	const int32_t made = tier == 0 ? OpenGreyPortals(game, d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(
	                                                           player), level, portals)
	                               : 0;
	const int32_t arrived = WarpGroup(game, player, level);
	if (arrived == 0) {
		for (Unit* portal : portals) {
			if (portal != nullptr) {
				RemoveGreyPortal(game, portal);
			}
		}
		plog::Warn("uber: nobody reached level %d (tier %d), %u failed", level, tier, ++g_openFailed);
		return;
	}
	*OpenCounter(game, OpenKey) += 1;
	*OpenCounter(game, TierKey) = tier;
	// PD2 0x10383060 keeps the arrival count in game +0x2628, but sets it to 0 for Uber Tristram
	*OpenCounter(game, EntryKey) = level == UberTristram() ? 0 : arrived;
	g_warped += static_cast<uint32_t>(arrived);
	++g_ubers;
	if (tier == 0) {
		g_portals += static_cast<uint32_t>(made);
	}
}



namespace {

auto KeyRecord(Game* game, Unit* item) noexcept -> const uint8_t* {
	using namespace d2r::rva;
	const int32_t row = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitClassOf)(item, __FILE__,
	                                                                                               __LINE__);
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(d2r::DataFlag(game), row);
	return record != nullptr && At<int32_t>(record, ItemPSpell) == UberKeySpell ? record : nullptr;
}

auto Openings(Game* game) noexcept -> int32_t {
	const int32_t* counter = OpenCounter(game, OpenKey);
	return counter != nullptr ? *counter : 0;
}

auto RiteDone(Unit* player) noexcept -> bool {
	using namespace d2r::rva;
	const uint8_t* data = d2r::Engine<const uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player);
	void* quests = data != nullptr ? At<void*>(data, PlayerQuests + Hell * 8) : nullptr;
	return quests != nullptr && d2r::Engine<int32_t (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::QuestFlag)(
	                                quests, RiteOfPassage, 0) != 0;
}

// The gates of PD2's key use (0x1037d840), in its order, as map_open.cpp's Refusal runs them for a map, plus the
// destination: a level no placement binds as an uber fight (a reserved private id before its author flips the
// binding, or a stray `len`) is refused before anything else, so no key is spent on an unfinished area.
auto KeyRefusal(Game* game, Unit* player, int32_t level, char* why, size_t size) noexcept -> bool {
	const int32_t charLevel = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
		player, StatLevel, 0);
	const int32_t where = PlayerLevelId(player);
	if (!placements::IsUberLevel(level)) {
		std::snprintf(why, size, "level %d is not a finished uber area", level);
	} else if (placements::BindingAt(level)->source == placements::Source::Private) {
		std::snprintf(why, size, "level %d has no arena (Cartographer's, retired #2367)", level);
	} else if (At<uint8_t>(game, d2r::rva::GameDifficulty) != Hell) {
		std::snprintf(why, size, "not Hell");
	} else if (charLevel < MinCharLevel) {
		std::snprintf(why, size, "character level %d under %d", charLevel, MinCharLevel);
	} else if (!RiteDone(player)) {
		std::snprintf(why, size, "Rite of Passage not done in Hell");
	} else if (where != Harrogath) {
		std::snprintf(why, size, "in level %d, not Harrogath", where);
	} else if (Openings(game) > 0) {
		std::snprintf(why, size, "a map or uber area is already open in this game");
	} else {
		return UberFountainRefusal(player, why, size);
	}
	return true;
}

// The Dclone key's `len` (145) opens PD2's own layout (dclonefort, 170) only when its DS1 is installed (#2328); without
// it the key keeps 145, which has no arena since Cartographer's retirement (#2367), so the key is refused and kept.
constexpr auto KeyDestination(int32_t len, int32_t dclone, int32_t fort, bool fortReady) noexcept -> int32_t {
	return len == dclone && fortReady ? fort : len == fort && !fortReady ? dclone : len;
}
static_assert(KeyDestination(10, 10, 20, true) == 20 && KeyDestination(10, 10, 20, false) == 10);  // dclone 10, fort 20
static_assert(KeyDestination(20, 10, 20, false) == 10 && KeyDestination(20, 10, 20, true) == 20);
static_assert(KeyDestination(11, 10, 20, true) == 11 && KeyDestination(12, 10, 20, false) == 12);  // other keys

auto KeyLevel(Game* game, Unit* player, Unit* item, const uint8_t* record) noexcept -> int32_t {
	const int32_t len = d2r::Engine<int32_t (*)(uint32_t, Unit*, Unit*, uint32_t) noexcept>(d2r::sig::ItemCalc)(
		d2r::DataFlag(game), player, item, At<uint32_t>(record, d2r::rva::ItemLenCalc));
	return KeyDestination(len, placements::LevelOf("dclone"), placements::LevelOf("dclonefort"), g_fortReady);
}

// Item spell check slot 0: a refused key stays in the inventory and the player gets D2R's "can't do that"
auto KeyCheck(Game* game, Unit* player, Unit* item) noexcept -> uint64_t {
	const uint8_t* record = game != nullptr && player != nullptr && item != nullptr ? KeyRecord(game, item) : nullptr;
	if (record == nullptr) {
		return 1;
	}
	++g_keyChecks;
	const int32_t level = KeyLevel(game, player, item, record);
	char why[96];
	if (KeyRefusal(game, player, level, why, sizeof(why))) {
		plog::Info("uber: key for level %d refused: %s (%u refused)", level, why, ++g_keyRefused);
		d2r::Engine<void (*)(Unit*, int32_t, Unit*) noexcept>(d2r::sig::ClientMessage)(player, CantDoThat, player);
		return 0;
	}
	return 1;
}

// Item spell use slot 0: the check has passed, so the key opens its area (entry 19's keep is 0: D2R then uses it up)
auto KeyUse(Game* game, Unit* player, Unit* item) noexcept -> uint8_t {
	const uint8_t* record = game != nullptr && player != nullptr && item != nullptr ? KeyRecord(game, item) : nullptr;
	if (record != nullptr) {
		++g_keyUses;
		OpenUber(game, player, item, KeyLevel(game, player, item, record));
	}
	return 1;
}

}  // namespace

auto InstallUberKey(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	using namespace d2r::rva;
	const uint64_t expected = d2r::sig::KeyStubOriginal.address;
	using CheckFn = uint64_t (*)(Game*, Unit*, Unit*) noexcept;
	using UseFn = uint8_t (*)(Game*, Unit*, Unit*) noexcept;
	const bool check = context->PatchWriteU64(d2r::sig::ItemSpellCheckTable.rva, &expected, sizeof(expected),
	                                          reinterpret_cast<uint64_t>(static_cast<CheckFn>(KeyCheck)));
	const bool use = context->PatchWriteU64(d2r::sig::ItemSpellUseTable.rva, &expected, sizeof(expected),
	                                        reinterpret_cast<uint64_t>(static_cast<UseFn>(KeyUse)));
	std::snprintf(report, reportSize, "uber key item spell %d, check slot 0%s, use slot 0%s", UberKeySpell,
	              check ? "" : " FAILED (the slot differs)", use ? "" : " FAILED (the slot differs)");
	return (check ? 1 : 0) + (use ? 1 : 0);
}

auto InstallDcloneFort(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> void {
	try {
		g_fortReady = pd2::resources::Reader(context).Contains(FortDs1);
	} catch (...) {
		g_fortReady = false;
	}
	if (!g_fortReady) {
		plog::Warn("uber entry: missing or unreadable %s", FortDs1);
	}
	std::snprintf(report, reportSize, g_fortReady ? "Dclone key opens level %d (its DS1 is installed)"
	                                              : "Dclone key falls back to level %d (no level 170 DS1 installed)",
	              g_fortReady ? placements::LevelOf("dclonefort") : placements::LevelOf("dclone"));
}

auto UberKeyCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "uber keys: checked %u, refused %u, used %u", g_keyChecks.load(), g_keyRefused.load(),
	              g_keyUses.load());
}

auto IsUberLevel(int32_t level) noexcept -> bool {
	return placements::IsUberLevel(level);
}

auto UberFountainRefusal(Unit* player, char* why, size_t size) noexcept -> bool {
	const int32_t d2 = FountainDistance(player);
	if (d2 <= FountainUse) {
		return false;
	}
	std::snprintf(why, size, "not at the Blood Fountain (squared distance %d over %d)", d2, FountainUse);
	return true;
}

auto UberPortalBegin(ObjectOperate* args, int32_t level, int32_t* result) noexcept -> bool {
	using namespace d2r::rva;
	Game* game = args->game;
	Unit* player = args->player;
	if (game == nullptr || player == nullptr) {
		*result = 0;
		return true;
	}
	if (level <= 0 || level > 255) {
		plog::Warn("uber: portal %d leads nowhere (level %d)", args->classId, level);
		d2r::Engine<void (*)(Unit*, int32_t, Unit*) noexcept>(d2r::sig::ClientMessage)(player, CantEnter, player);
		*result = 0;
		return true;
	}
	RathmaMoveReentry(game, player, PlayerLevelId(player), level);
	if (level == PlayerLevelId(player) && RathmaArenaPortal(game, player, level)) {
		*result = 1;
		return true;
	}
	return false;
}

auto UberPortalFinish(ObjectOperate* args, int32_t level) noexcept -> int32_t {
	using namespace d2r::rva;
	Game* game = args->game;
	Unit* player = args->player;
	// PD2 relinks the grey portals, so their level is the exit's too
	int32_t to = level;
	int32_t exit[2] = {};
	const bool moved = args->classId == GreyPortal && RathmaReentry(game, to, exit);
	if (IsUberLevel(level) && level != UberTristram()) {
		int32_t* entries = OpenCounter(game, EntryKey);
		*entries += 1;
		const int32_t healed = HealBosses(game, to);
		const int32_t pets = RemovePets(game, player);
		const int32_t states = StripStates(game, player);
		++g_entries;
	}
	d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::WarpToLevel)(game, player, to, 0);
	const int32_t now = PlayerLevelId(player);
	if (now != to) {
		plog::Warn("uber: the portal to level %d left the player in %d", to, now);
		return 0;
	}
	if (moved) {
		RathmaPlaceAt(game, player, exit);
	} else if (IsUberLevel(to) && placements::BindingAt(to)->source == placements::Source::Vanilla) {
		PlaceAtArrival(game, player, to);  // a native fixed level's re-entry (#2328); the arenas keep the warp's spot
	}
	if (args->classId == GreyPortal) {
		RemoveGreyPortal(game, args->object);
	}
	return 1;
}


// PD2 removes the `Waypoint` objects (operate 23) from the rooms around a player arriving in an uber level (tail of
// 0x1038a680, and its portal entry). D2R spawns the arrival rooms' presets after the warp returns, so a removal there
// finds nothing (#466): the waypoint preset is refused at spawn instead, which leaves the same level.
auto NoUberWaypoint(Game* game, void* room, const uint8_t* preset) noexcept -> bool {
	using namespace d2r::rva;
	if (At<int32_t>(preset, PresetType) != UnitObject) {
		return false;
	}
	const int32_t level = d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room);
	if (!placements::NoWaypointLevel(level)) {
		return false;
	}
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ObjectRecord)(
		d2r::DataFlag(game), At<int32_t>(preset, PresetId));
	if (record == nullptr || At<uint8_t>(record, ObjOperateFn) != OperateWaypoint) {
		return false;
	}
	++g_waypoints;
	return true;
}

auto InstallBossRoomKeep(const D2RL::PluginContext* context) noexcept -> bool {
	using namespace d2r::rva;
	return context->InstallInlineHook(d2r::sig::RoomReleasable.rva, RoomReleasableEntry, sizeof(RoomReleasableEntry), KeepBossRoom,
	                                  &g_releasableOriginal);
}

auto UberEntryCounts() noexcept -> UberEntryStats {
	return {g_ubers.load(), g_warped.load(), g_portals.load(), g_entries.load(), g_waypoints.load(), g_bossRoomsKept.load()};
}
