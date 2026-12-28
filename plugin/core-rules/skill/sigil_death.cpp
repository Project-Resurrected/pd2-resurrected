// Sigil: Death slays at the threshold of the Warlock who placed it, whoever hits (#3992).
//
// D2R's aura event 34 (3.4 0x51f7b0) works out calc1 (or calc2) with the attacker's skills (0x51f89f). Since #2988 calc1
// reads hard points (`5+blvl*2/5`), and a pet, a mercenary or a party member has none in this skill: their hits slew at 5%,
// not at the 13% of 20 points. D2R's own value was a flat 13%.
//
// Only a hit gets the caster, and only once the unit that landed it has passed D2R's own test (0x51f80f: a player or a
// monster). With a damage block D2R uses the attacker for that test and the calc alone; it marks the hit as a killing one
// (0x51f932, flag 0x400) and the kill stays with whoever landed it. Without one (the row's `install` event, 0x438277) D2R
// deals a killing hit of its own from the attacker (0x51f9cf, 0x51f9e2): that call passes unchanged.
//
// D2R counts the caster's points too for the two curses that act on someone else's hit: Life Tap (event 5, 0x55be4c) and
// Iron Maiden (event 4, 0x55b979).
//
// The caster is the owner of the state's event, which D2R hands every aura event function as the last argument, {type, id}
// (dispatcher 0x58828e, 0x588379). Event 33, the explosion of the same row, takes its caster from there (0x42f3b2). The
// sigil writes it anew at each pulse (0x55ab52), so it is right after a recast, when the state list still names the old
// missile. No SDK service covers aura events; the slot is data.
#include "common.h"
#include "registry.h"

#include "log.h"

#include <cstdio>
#include <cstring>

namespace pd2r::skills {

struct SigilEventOwner {
	int32_t type;
	uint32_t id;
};
// game, event, victim, attacker, damage, skill, level, the event's flag, the event's owner
using SigilEventFn = int32_t (*)(Game*, int32_t, Unit*, Unit*, void*, int32_t, int32_t, int32_t, const SigilEventOwner*) noexcept;
SigilEventFn g_sigilSlay = nullptr;

// D2R's 0x51f80f takes a player or a monster, nothing else.
auto SigilCanSlay(int32_t unitType) noexcept -> bool { return unitType == 0 || unitType == d2r::rva::UnitMonster; }

auto SigilDeathSlay(Game* game, int32_t event, Unit* victim, Unit* attacker, void* damage, int32_t skill, int32_t level,
                    int32_t flag, const SigilEventOwner* owner) noexcept -> int32_t {
	if (game != nullptr && damage != nullptr && attacker != nullptr && SigilCanSlay(At<int32_t>(attacker, d2r::rva::UnitType)) &&
	    owner != nullptr && SigilCanSlay(owner->type)) {
		Unit* caster = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, owner->type, owner->id);
		attacker = caster != nullptr ? caster : attacker;  // a caster who left: D2R's own rule
	}
	return g_sigilSlay(game, event, victim, attacker, damage, skill, level, flag, owner);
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
