// Ubers: the parts and status counters this lane installs, registered by order (parts.h; #943).
// New parts register here or in a sibling file of this folder and never edit plugin.cpp. Orders are one global sequence.
#include "part_registry.h"

#include "ai_common.h"
#include "altar_panel.h"
#include "arena_spots.h"
#include "dclone_ai.h"
#include "lucion.h"
#include "lucion_ai.h"
#include "lucion_chests.h"
#include "prime_minions.h"
#include "rathma.h"
#include "rathma_ai.h"
#include "rathma_life.h"
#include "uber_drops.h"
#include "uber_entry.h"
#include "uber_tristram.h"

namespace {

parts::PartReg r70(70, "trist", InstallTristram);
parts::PartReg r156(156, "uberkey", parts::Reported<InstallUberKey>);
parts::PartReg r157(157, "dclonefort", InstallDcloneFort);  // off: the Dclone key keeps level 145 (#2328)
parts::PartReg r57(57, "arena", parts::Reported<InstallArenaSpots>);
parts::PartReg r80(80, "lucion", parts::Counted<InstallLucion, 1>);
parts::PartReg r81(81, "altar", parts::Counted<InstallAltarPanel, 1>);
parts::PartReg r90(90, "primes", parts::Counted<InstallPrimeMinions, 1>);
parts::PartReg r100(100, "temple", parts::Counted<InstallLucionChests, 1>);
parts::PartReg r120(120, "lucionai", parts::Counted<InstallLucionAi, 1>, ai_common::AiCommonEntries);
parts::PartReg r130(130, "rathmaai", parts::Counted<InstallRathmaAi, 1>, ai_common::AiCommonEntries);
parts::PartReg r140(140, "rathmalife", parts::Counted<InstallRathmaLife, 2>);
parts::PartReg r150(150, "dcloneai", parts::Counted<InstallDcloneAi, 2>);
parts::CountersReg c60(60, LucionCounters);
parts::CountersReg c65(65, AltarCounters);
parts::CountersReg c70(70, PrimeMinionsCounters);
parts::CountersReg c80(80, LucionChestsCounters);
parts::CountersReg c90(90, UberDropsCounters);
parts::CountersReg c100(100, RathmaCounters);
parts::CountersReg c110(110, TristramCounters);
parts::CountersReg c160(160, LucionAiCounters);
parts::CountersReg c170(170, RathmaAiCounters);
parts::CountersReg c180(180, RathmaLifeCounters);
parts::CountersReg c190(190, DcloneAiCounters);
parts::CountersReg c196(196, UberKeyCounters);

}  // namespace
