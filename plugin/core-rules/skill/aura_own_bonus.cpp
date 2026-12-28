// A Paladin keeps an aura's own bonus while that aura is on, as in PD2 (#3997).
//
// PD2's auras have a passive part for the Paladin ("Grants 1% Passive Maximum Fire Resistance per 2 Base Levels"),
// under skills.txt `passivestate`. When an aura runs, the aura function takes the caster's `passivestate` list off (3.4
// 0x561d5f-0x561db4) and puts it back when the aura ends. Then it adds the passive stats to the aura's own list on the
// caster, but only for a skill without a `passivestate`: `cmp word [skill + 0xb4],0; jg` at 0x563fed in srvdo 65
// (0x563d90). So the active aura's passive part is lost. 1.13c has the same test on the same column (D2Game +0x9aa75 in
// +0x9a8d0, skills.txt +0x94) and PD2 NOPs the jump. The same here. The list is set, not added to, so repeated aura
// passes do not stack. When D2R rebuilds the passive lists while the aura is on, the bonus counts twice until the next
// pass (2 seconds). No SDK service reaches it: a byte patch, found by signature.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// cmp word [r14+0xb4],0; jg +0xb6; lea r15,[r14+0xd8] (passivecalc1); lea r12,[r14+0xba] (passivestat1); mov r14d,14
constexpr const char* PassiveStateTest =
    "66 41 83 be b4 00 00 00 00 0f 8f b6 00 00 00 4d 8d be d8 00 00 00 4d 8d a6 ba 00 00 00 41 be 0e 00 00 00";
constexpr int PassiveStateJumpAt = 9;  // the jg

}  // namespace

auto InstallAuraOwnBonus(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	static constexpr uint8_t Stock[] = {0x0f, 0x8f, 0xb6, 0x00, 0x00, 0x00};
	static constexpr uint8_t Pd2[] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
	uint64_t rva = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, PassiveStateTest, PassiveStateJumpAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Pd2, sizeof(Pd2));
	plog::Info("aura-own-bonus: an active aura keeps its passive bonus %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; aura-own-bonus: an active aura keeps its passive bonus %s",
		              on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallAuraOwnBonus, 820)
