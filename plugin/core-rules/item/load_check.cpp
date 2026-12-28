// A Valkyrie Wing corrupted with +1 to All Skills stays on the character when it loads (#3889).
//
// D2R tests every item it loads (93847 0x4229c0, PlrSave.cpp) and deletes the ones it takes for hacked, with the sockets'
// content and without a word to the player ("Deleting bad item" in its log). For a save of today that is a second item with
// the same id and four tests by name: a Stone of Jordan without its all skills or with faster cast rate and another number,
// a String of Ears with all skills, and a helm (type 37) that is unique 205, Valkyrie Wing, with all skills:
//   0x422d15 ItemIsType(item, 37) / cmp fileIndex,205 / GetStat(list, 127, 0) / jg the item is bad
// PD2's corruption can add exactly that stat to any helm (cubemain, allskills 1), so here it is a good item. No corruption
// or recipe gives it to a belt, nor changes a Stone of Jordan's, so those tests stay. No SDK service reaches this function:
// a byte patch found by signature takes the way of every other helm.
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdint>

namespace {

// mov edx,37; mov rcx,r13 (the item); call ItemIsType; test eax,eax; je good; cmp r14d,205; jne good; movzx ecx,[r15+0x106];
// lea r8d,[r14-78] (stat 127, item_allskills); xor r9d,r9d
constexpr const char* WingTest =
    "ba 25 00 00 00 49 8b cd e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 41 81 fe cd 00 00 00 0f 85 ?? ?? ?? ?? "
    "41 0f b6 8f 06 01 00 00 45 8d 46 b2 45 33 c9";
constexpr int WingTestAt = 28;                       // the jne (6 bytes)
constexpr uint8_t WingStock[] = {0x0f, 0x85};        // jne good
constexpr uint8_t WingGood[] = {0x90, 0xe9};         // nop; jmp good: the same offset, counted from the same end

}  // namespace

static void InstallItemLoadCheck(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	uint64_t rva = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, WingTest, WingTestAt, &rva) == 1 &&
	                context->PatchBytes(rva, WingStock, sizeof(WingStock), WingGood, sizeof(WingGood));
	plog::Info("load check: a Valkyrie Wing with all skills is a good item %s (0x%llx)", on ? "on" : "FAILED",
	           static_cast<unsigned long long>(rva));
	rule(on, "Valkyrie Wing with all skills loads");
}
PD2R_ITEM_RULE(InstallItemLoadCheck, 290)
