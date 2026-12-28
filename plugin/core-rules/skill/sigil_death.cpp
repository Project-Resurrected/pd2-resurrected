// Sigil: Death slays at the threshold of the Warlock who placed it, whoever hits (#3992).
//
// D2R's aura event 34 (3.4 0x51f7b0) works out calc1 (or calc2) with the attacker's skills. Since #2988 calc1 reads hard
// points (`5+blvl*2/5`), and a pet, a mercenary or a party member has none in this skill: their hits slew at 5%, not at
// the 13% of 20 points. D2R's own value was a flat 13%. The attacker is used for nothing else when the event comes with
// a hit (it only marks that hit as the killing one), so the event gets the sigil's owner instead. The victim's state list
// names the sigil: srvdo 30 (0x55c840) gives the list its missile. No SDK service covers aura events; the slot is data.
#include "common.h"
#include "registry.h"

#include "kill_owner.h"
#include "log.h"

#include <cstdio>
#include <cstring>

namespace pd2r::skills {

using SigilEventFn = int32_t (*)(Game*, int32_t, Unit*, Unit*, void*, int32_t, int32_t) noexcept;
SigilEventFn g_sigilSlay = nullptr;

auto SigilDeathSlay(Game* game, int32_t event, Unit* victim, Unit* attacker, void* damage, int32_t skill,
                    int32_t level) noexcept -> int32_t {
	constexpr int32_t StateSigilDeath = 194, ListOwnerType = 0x8, ListOwnerId = 0xc;
	if (game != nullptr && victim != nullptr && attacker != nullptr) {
		const void* list = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(victim, StateSigilDeath);
		Unit* owner = list == nullptr ? nullptr : pd2::lan::PlayerOwner(game,
			{static_cast<D2RL::Lifecycle::UnitType>(At<int32_t>(list, ListOwnerType)), At<uint32_t>(list, ListOwnerId), 0, 0});
		attacker = owner != nullptr ? owner : attacker;  // the sigil can end a moment before its state does
	}
	return g_sigilSlay(game, event, victim, attacker, damage, skill, level);
}

}  // namespace pd2r::skills

auto InstallSigilDeath(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	using namespace pd2r::skills;
	constexpr uint64_t SlayEvent = 34;
	const uint64_t slot = d2r::sig::AuraEventTable.rva + SlayEvent * sizeof(uint64_t);
	const uint64_t old = At<uint64_t>(reinterpret_cast<const void*>(context->exeBase + slot), 0);
	g_sigilSlay = reinterpret_cast<SigilEventFn>(old);  // before the write: a hit may come at once
	const bool on = old != 0 && context->PatchWriteU64(slot, &old, sizeof(old), reinterpret_cast<uint64_t>(&SigilDeathSlay));
	plog::Info("sigil-death: slays at its owner's threshold %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; sigil-death: slays at its owner's threshold %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallSigilDeath, 810)
