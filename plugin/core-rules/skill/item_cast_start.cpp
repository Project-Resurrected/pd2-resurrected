// An item cast runs the skill's ItemEffect and still starts its missile at the caster (#4002).
//
// D2R's item cast (95032: 0x589930) hands the skill dispatcher (0x43acb0) an item effect flag: 1 from the attack and hit
// events with a target (item event 20, 0x583b30), 0 from the others. Cast Triggers passes 0 for its cast and block procs.
// With the flag the dispatcher does two things:
//   1. it runs ItemEffect's do function instead of srvdofunc (0x43aed7): the novas' ring at the target (187, novas.cpp) and
//      Chain Lightning's start at the target (151, D2R's and PD2's own);
//   2. it moves the start of srvmissile onto the target, so that a Fire Bolt flies away behind it (0x43af7d). PD2's 188
//      makes that missile at the caster.
// Cast Triggers' server_proc_aim clears the whole flag, which stops 2 but also 1: the server made the novas' ring around
// the caster, while the client (ItemCltEffect 10) drew it around the target. So our Cast Triggers config turns it off and
// this rule stops 2 alone, the server half of what client_proc_aim does to the client's executor (0x216dbb).
// No SDK service reaches the dispatcher's missile start: a byte patch found by signature.
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// cmp [rsp+0xe8],ebp (item cast); je past; test r15d,r15d (item effect flag); je past; lea r9,[rsp+0x64]
constexpr const char* MissileStart = "39 ac 24 e8 00 00 00 0f 84 9c 00 00 00 45 85 ff 0f 84 93 00 00 00 4c 8d 4c 24 64";
constexpr int MissileStartAt = 7;  // the first je
constexpr uint8_t Stock[] = {0x0f, 0x84, 0x9c, 0x00, 0x00, 0x00};     // je +0x9c
constexpr uint8_t AtCaster[] = {0xe9, 0x9d, 0x00, 0x00, 0x00, 0x90};  // jmp to the same place; nop
static_assert(sizeof(Stock) == sizeof(AtCaster));
static_assert(6 + Stock[2] == 5 + AtCaster[1], "both jumps end at the same instruction");

}  // namespace

auto InstallItemCastStart(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t rva = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, MissileStart, MissileStartAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), AtCaster, sizeof(AtCaster));
	plog::Info("item casts: missiles start at the caster %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; item cast start %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallItemCastStart, 840)
