// Monster target selection: no 55-subtile cut before the monster's own range, as in PD2 (#3382).
//
// 1.13c D2Game +0xb1c90 is the target selector of the AIs whose AI-table row has target type 2 (the pre-think switch
// +0x9d160 case 2; monai 55, 56, 76, 79, 85, 104-106, 109, 110, 126, 127, 130, 132, 133, 142) and of some pet thinks
// (NecroPet, Raven, DruidWolf, DruidBear). For a hostile searcher (#10830 == 0) it walks the game's 8 target lists:
// it takes a list's first unit's distance (+0xb08f0, max(dx,dy) + min(dx,dy)/2), skips the whole list when that is
// >= 55 (`cmp ebp,0x37; jae` at +0xb1df7), and only then compares each unit with the range: monstats aidist for the
// difficulty, else 35. PD2's patch record D2Game +0xb1df9 `37` -> `80` makes the cut `cmp ebp,-128` (unsigned), never
// taken. D2R's selector 3.4 0x595750 is the same code (range from monstats +0x8d, the aidist column, else 0x23), its
// cut `cmp esi,0x37; jae` at 0x595b19. The nearest-distance output (set before the cut), the act, room, town, range and
// path checks are untouched; a searcher with #10830 != 0 (D2R 0x2f4190) takes the room search, which has no cut.
// No SDK service reaches monster target selection: a 1-byte MutationService patch, found by signature. Server only.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// mov esi,eax (distance); mov eax,[rsp+x]; cmp esi,eax; cmovb eax,esi; mov [rsp+x],eax (nearest); cmp esi,0x37; jae
constexpr const char* TargetCut = "8b f0 8b 44 24 ?? 3b f0 0f 42 c6 89 44 24 ?? 83 fe 37 73";
constexpr int TargetCutAt = 17;  // the imm8

}  // namespace

auto InstallMonsterTargetRange(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t rva = 0;
	static constexpr uint8_t Stock[] = {0x37};
	static constexpr uint8_t Pd2[] = {0x80};  // PD2's byte: cmp esi,-128 (0xffffff80 unsigned)
	const bool on = sigscan::ScanUnique(context->exeBase, TargetCut, TargetCutAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Pd2, sizeof(Pd2));
	plog::Info("monster-target-range: no 55 cut %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; monster-target-range: no 55 cut %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallMonsterTargetRange, 650)
