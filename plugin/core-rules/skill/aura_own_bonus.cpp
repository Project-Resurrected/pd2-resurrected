// A Paladin keeps an aura's own bonus while that aura is on, as in PD2 (#3997).
//
// PD2's auras have a passive part for the Paladin ("Grants 1% Passive Maximum Fire Resistance per 2 Base Levels"),
// on its own list under skills.txt `passivestate`. D2R's aura function (srvdo 65, 3.4 0x563d90) hands the aura pass
// 0x5616f0 that state in params +0x90 (0x563e8d-0x563e9a), and each pass takes the caster's list off
// (0x561d5f-0x561db4). The bonus is gone until D2R rebuilds the passive lists. Here the function does not hand the
// state over, so the pass leaves the list alone and the Paladin has it all the time, aura on or off.
//
// PD2 copies the passive stats to the aura's own list instead (1.13c D2Game +0x9aa75: the jump past the copy is NOPed).
// In D2R that patch counts the bonus twice when the passive lists are rebuilt during the aura, or when another Paladin's
// equal aura keeps the shared list alive (0x434034). So D2R's jump at 0x563ff6 stays: the aura's list never gets the
// passive part, and 0x337890 keeps one list for each `passivestate`: always one bonus.
// No SDK service reaches it: a byte patch, found by signature.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// movsx eax,word [r14+0xb4] (passivestate); test ax,ax; jle +3; mov [rbp+0x10],eax (params +0x90); then the mana test.
// The other aura function with the same first four (0x564260) goes on differently.
constexpr const char* PassiveStateParam =
    "41 0f bf 86 b4 00 00 00 66 85 c0 7e 03 89 45 10 49 8b cd e8 ?? ?? ?? ?? 33 c9 85 c0 75 05 41 3b f7 7c 60";
constexpr int PassiveStateJumpAt = 11;  // the jle

}  // namespace

auto InstallAuraOwnBonus(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	static constexpr uint8_t Stock[] = {0x7e, 0x03};   // jle: no passivestate, params +0x90 stays 0
	static constexpr uint8_t Always[] = {0xeb, 0x03};  // jmp: it stays 0 for every aura
	uint64_t rva = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, PassiveStateParam, PassiveStateJumpAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Always, sizeof(Always));
	plog::Info("aura-own-bonus: an active aura keeps its passive bonus %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; aura-own-bonus: an active aura keeps its passive bonus %s",
		              on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallAuraOwnBonus, 820)
