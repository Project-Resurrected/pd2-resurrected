// PD2's own damage auras no longer assert on every unit they hit (#3707).
//
// D2R's damage aura functions (srvdofunc 66 and 81) scale the damage by the distance to the target (3.4 0x560f60,
// SkilPal.cpp). The function knows the parameter that holds the scale only for seven skills by id: 102, 114, 118, 365,
// 368 and 369 (Param6) and 119 (Param7). For any other skill it asserts (BC_ASSERT: nParamIndex, SkilPal.cpp:694) and
// leaves the damage as it is. PD2 has seven more such auras, among them the Fire Golem's Holy Fire (600) and two of the
// auras of aura-enchanted bosses (543, 545). None has a scale, so leaving the damage alone is right: this only skips the
// assertion. No SDK service reaches it: a byte patch, found by signature.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// cmp ecx,1; je (Param6); lea rcx,[rsp+0x98]; mov byte [rsp+0x98],0; call (the assertion); test al,al; je +0x1a0 (return)
constexpr const char* UnknownAura =
    "83 f9 01 0f 84 ?? ?? ?? ?? 48 8d 8c 24 98 00 00 00 c6 84 24 98 00 00 00 00 e8 ?? ?? ?? ?? 84 c0 0f 84 a0 01 00 00";
constexpr int UnknownAuraAt = 9;  // the lea

}  // namespace

auto InstallAuraRangeCheck(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	static constexpr uint8_t Stock[] = {0x48, 0x8d, 0x8c, 0x24, 0x98, 0x00, 0x00, 0x00};
	static constexpr uint8_t Skip[] = {0xe9, 0xb8, 0x01, 0x00, 0x00, 0x0f, 0x1f, 0x00};  // jmp to the same return; nop
	uint64_t rva = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, UnknownAura, UnknownAuraAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Skip, sizeof(Skip));
	plog::Info("aura-range: PD2's damage auras skip D2R's distance check %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; aura-range: PD2's damage auras skip D2R's distance check %s",
		              on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallAuraRangeCheck, 750)
