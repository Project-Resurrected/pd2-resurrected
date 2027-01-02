// A map piece with an exit marker its level does not use no longer asserts (#4092).
//
// PD2's layout of Rathma's first level (necropolis_2.ds1, level 224, PD2's 161) has four hidden markers of exit 0, and the
// level has no exit 0 (levels.txt Warp0 -1). When such a room loads, D2R places the marker's exit (3.4 0x3f4670): it asks
// 0x3da970 for the exit's lvlwarp.txt row, which reads the level's row id (0x3daad0) and hands it with the direction to the
// shared lookup 0x32c980. That one asserts when no row matches both (BC_ASSERT: i != dataTable->warpDefs.end(),
// LvlTbls.cpp:817), and the caller then places nothing.
//
// The call at 0x3f46bf is redirected: an exit with row id -1 gets "none" before the lookup. Any other exit goes through
// D2R's lookup as before, so a missing row or a wrong direction is still reported. The markers stay in the file: D2R also
// keeps random monsters out of a room that has one. No SDK service covers map building; both sites are found by signature.
#include "common.h"
#include "registry.h"

#include "../item_rules.h"
#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// 0x3f4670: shr r8,14h; and r8b,3Fh (the exit); call 0x3da970; mov rbp,rax; test rax,rax; je (place nothing); sub esi,[rbx+60h]
constexpr const char* PlaceExitPattern = "49 c1 e8 14 41 80 e0 3f e8 ?? ?? ?? ?? 48 8b e8 48 85 c0 74 6a 2b 73 60";
constexpr uint32_t PlaceExitCallAt = 8;
// 0x3daad0, entry: the level's own row ids (its entry in the act's list, else levels.txt Warp0-7)
constexpr const char* ExitRowIdPattern =
    "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 20 57 48 83 ec 20 48 8b 9a c8 01 00 00 0f b6 e9 8b ba f8 01 00 00 41 0f b6 f0";
constexpr int32_t NoExit = -1;

using ExitRowIdFn = int32_t (*)(uint8_t version, void* level, uint8_t exit) noexcept;
using ExitRowFn = void* (*)(uint8_t version, void* level, uint8_t exit, uint8_t direction) noexcept;
ExitRowIdFn g_exitRowId = nullptr;
uint64_t g_exitRow = 0;  // 0x3da970, set by RedirectCall before the call can land

auto PlacedExitRow(uint8_t version, void* level, uint8_t exit, uint8_t direction) noexcept -> void* {
	if (g_exitRowId(version, level, exit) == NoExit) {
		return nullptr;
	}
	return reinterpret_cast<ExitRowFn>(g_exitRow)(version, level, exit, direction);
}

}  // namespace

auto InstallExitMarker(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t rowId = 0;
	bool on = sigscan::ScanUnique(context->exeBase, ExitRowIdPattern, 0, &rowId) == 1;
	if (on) {
		g_exitRowId = reinterpret_cast<ExitRowIdFn>(context->exeBase + rowId);
		on = RedirectCall(context, PlaceExitPattern, PlaceExitCallAt, reinterpret_cast<uint64_t>(&PlacedExitRow), &g_exitRow);
	}
	plog::Info("exit-marker: a marker of an exit the level does not have places nothing %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used,
		              "; exit-marker: a marker of an exit the level does not have places nothing %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallExitMarker, 900)
