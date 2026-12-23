// Map events: the parts and status counters this lane installs, registered by order (parts.h; #943).
// New parts register here or in a sibling file of this folder and never edit plugin.cpp. Orders are one global sequence.
#include "require_entries.h"
#include "part_registry.h"

#include "anya_maps.h"
#include "gheed_store.h"
#include "guardian_ai.h"
#include "horazon.h"
#include "invader_art.h"
#include "invaders.h"
#include "level_fx.h"
#include "map_events.h"
#include "megademon_ai.h"
#include "ormus_ring.h"
#include "pd2_engine.h"
#include "treasure_fallen.h"
#include "wanderer.h"

namespace {

// The signature entries the Dark Wanderer part reads (wanderer.cpp, ai_hooks.cpp, level_fx.cpp): it installs on any image
// where they all resolved, so it reads no fixed rva value.
sigscan::Entry* const WandererUses[] = {
	&d2r::sig::AiDarkWanderer, &d2r::sig::AiTable, &d2r::sig::GameKey, &d2r::sig::GameById, &d2r::sig::UnitStat,
	&d2r::sig::SetUnitStat, &d2r::sig::UnitId, &d2r::sig::NewStatList, &d2r::sig::SetListState, &d2r::sig::SetListStat,
	&d2r::sig::AttachStatList, &d2r::sig::SetStateBit, &d2r::sig::SetStateGfxFlag, &d2r::sig::QueueUnitUpdate,
	&d2r::sig::FindUnit, &d2r::sig::UnitRoom, &d2r::sig::RoomAtXY, &d2r::sig::FindFreeSpot, &d2r::sig::DataTables,
	&d2r::sig::SpawnMonsterAt, &d2r::sig::SetUnitFlags, &d2r::sig::AiSetModeXY, &d2r::sig::AiIdle, &d2r::sig::WalkToSpot,
	&d2r::sig::SpotDistance, &d2r::sig::AiStepBeforeWalk, &d2r::sig::GameCounter,
	// PlayLevelSound and LevelOf (level_fx.cpp)
	&d2r::sig::ClientMessage, &d2r::sig::SoundPacket, &d2r::sig::ClientUnit, &d2r::sig::RoomLevelId,
	// the record offsets the part reads (unit, game, client and AI tick fields), gated as a set
	&d2r::sig::RecordOffsets,
};

parts::PartReg r40(40, "mapevents", parts::Counted<InstallMapEvents, 1>);
parts::PartReg r110(110, "events", parts::Counted<InstallEventPortals, 1>);
sigscan::Entry* const AnyamapsUses[] = {&d2r::sig::FindUnit, &d2r::sig::ItemRecord};
sigscan::Entry* const OrmusRingUses[] = {&d2r::sig::FindUnit, &d2r::sig::ItemPage, &d2r::sig::UnitPackedXY, &d2r::sig::ItemCode};

parts::PartReg r240(240, "anyamaps", parts::Counted<InstallAnyaMaps, 1>, AnyamapsUses);
parts::CountersReg c240(240, AnyaMapsCounters);
parts::PartReg r160(160, "guardianai", parts::Counted<InstallGuardianAi, 1>);
parts::PartReg r170(170, "wanderer", parts::Counted<InstallWanderer, 1>, WandererUses);
parts::PartReg r180(180, "treasurefallen", parts::Counted<InstallTreasureFallen, 1>);
parts::PartReg r190(190, "invaders", parts::Counted<InstallInvaders, 1>);
parts::PartReg r195(195, "invaderart", parts::Counted<InstallInvaderArt, 1>);
parts::PartReg r260(260, "gheedstore", parts::Counted<InstallGheedStore, 1>);  // The map event's Gheed (#1842): PD2's unique stock in his store, and he stands still
parts::PartReg r270(270, "megademonai", parts::Counted<InstallMegademonAi, 1>);  // Lieutenant of Sin's cooldown casts (#1871), map boss AIs (Urzael: #3080)
// The map darkness' client side (level_fx.cpp, #3457): the local player's act and its eclipse
sigscan::Entry* const MapDarknessUses[] = {&d2r::sig::ClientPlayer, &d2r::sig::LocalPlayerSlot, &d2r::sig::RecordOffsets};
parts::PartReg r290(290, "mapdarkness", parts::Counted<InstallMapDarkness, 1>, MapDarknessUses);  // the Spire's darkness in HD (#3457)
parts::PartReg r300(300, "soundrows", parts::Counted<InstallSoundRows, 1>);  // sounds.txt rows in the sound packet (#3574)
parts::PartReg r280(280, "ormusring", parts::Counted<InstallOrmusRing, 1>, OrmusRingUses);  // Ormus' Gidbinn ring is corrupted (#1950)
parts::CountersReg c40(40, MapEventsCounters);
parts::CountersReg c120(120, EventPortalsCounters);
parts::CountersReg c200(200, GuardianAiCounters);
parts::CountersReg c210(210, WandererCounters);
parts::CountersReg c220(220, TreasureFallenCounters);
parts::CountersReg c230(230, InvadersCounters);
parts::CountersReg c235(235, InvaderArtCounters);
parts::CountersReg c260(260, GheedStoreCounters);
parts::CountersReg c270(270, MegademonAiCounters);
parts::CountersReg c280(280, OrmusRingCounters);

}  // namespace
