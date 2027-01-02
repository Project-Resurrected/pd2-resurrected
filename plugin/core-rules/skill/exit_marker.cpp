// A map piece with an exit marker its level does not use no longer asserts (#4092).
//
// PD2's layout of Rathma's first level (necropolis_2.ds1, level 224) has four hidden markers of exit 0, and the level has
// no exit 0 (levels.txt Warp0 -1). When such a room loads, D2R looks the exit up in lvlwarp.txt (3.4 0x32c980), asserts
// that there is a row (BC_ASSERT: i != dataTable->warpDefs.end(), LvlTbls.cpp:817) and answers "none", and the caller
// (0x3f4670) then places nothing. The answer is right, so this only skips the assertion. The markers stay in the file:
// D2R also keeps random monsters out of a room that has one. No SDK service reaches it: a byte patch, found by signature.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// add rcx,[rsi+0x1890] (the end of the rows); cmp rbx,rcx; jne +0x14 (found); lea rcx,[rsp+0x40]; mov byte [rsp+0x40],0
constexpr const char* NoWarpRow = "48 03 8e 90 18 00 00 48 3b d9 75 14 48 8d 4c 24 40 c6 44 24 40 00";
constexpr int NoWarpRowAt = 10;  // the jne

}  // namespace

auto InstallExitMarker(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	static constexpr uint8_t Stock[] = {0x75}, Skip[] = {0xeb};  // jne -> jmp, past the assertion
	uint64_t rva = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, NoWarpRow, NoWarpRowAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Skip, sizeof(Skip));
	plog::Info("exit-marker: a marker of an exit the level does not have places nothing %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used,
		              "; exit-marker: a marker of an exit the level does not have places nothing %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallExitMarker, 900)
