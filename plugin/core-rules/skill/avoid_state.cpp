// An avoided hit looks for Dodge's state, not Avoid's: PD2's Dodge gives both chances (#3701).
//
// PD2's Amazon cannot learn Avoid: skills.txt Dodge (13) sets passive_dodge and passive_avoid, both on state 65
// (`dodge`). D2R's hit handler (3.4 0x44a9b0, SUnitDmg.cpp) takes the state from the hit result: 0x80 (dodge) is 65,
// 0x100 (avoid) is 66 (`avoid`), else 68 (`evade`). It then reads the passive's skill from that state's stat list. No
// unit has a list for state 66, so an avoided ranged hit found no list and D2R asserted (BC_ASSERT: hList,
// SUnitDmg.cpp:2818). The hit was still avoided. With state 65 the avoid finds Dodge and goes on as a dodge does
// (dodge_no_mode.cpp: no mode). No SDK service reaches the lookup: a byte patch of its state id, found by signature.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// mov edx,65; jmp; bt ax,8; jae; mov edx,66; jmp; mov edx,68; xor sil,sil
constexpr const char* AvoidState = "ba 41 00 00 00 eb 16 66 0f ba e0 08 73 07 ba 42 00 00 00 eb 08 ba 44 00 00 00 40 32 f6";
constexpr int AvoidStateAt = 15;  // the second mov's imm32

}  // namespace

auto InstallAvoidState(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	static constexpr uint8_t Stock[] = {0x42};  // state 66, avoid
	static constexpr uint8_t Pd2[] = {0x41};    // state 65, dodge
	uint64_t rva = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, AvoidState, AvoidStateAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Pd2, sizeof(Pd2));
	plog::Info("avoid-state: an avoid reads Dodge's state %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; avoid-state: an avoid reads Dodge's state %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallAvoidState, 730)
