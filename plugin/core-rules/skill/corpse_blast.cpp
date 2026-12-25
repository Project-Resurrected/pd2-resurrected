// Corpse Explosion and Death Sentry's blast also deal the skill's own damage (srvdo 55, #3611).
//
// ProjectDiablo.dll 0x103afbb0 is 1.13c's srvdo 55 (the corpse-life damage, split by calc3) with two calls added before
// the area hit, into the same damage block: the skill's elemental roll (D2Game 0x9f210) and its physical roll (D2Game
// 0x9f1a0). D2R 95032's srvdo 55 (0x559dc0) hands the corpse to 0x55da50, which builds the block on its stack and
// passes it to the area hit (the call at 0x55e1ef to 0x4327d0). The slot is wrapped to name the cast, and that call is
// redirected to add both rolls first: no SDK service reaches the block in between. Srvdo 153 (Sigil Death Explosion)
// shares the body but not the slot, so it stays D2R's; NihlathakCorpseExplosion has no damage of its own, so both add 0.
#include "../item_rules.h"  // RedirectCall
#include "log.h"
#include "pd2_engine.h"
#include "registry.h"

#include <cstdio>
#include <cstring>
#include <utility>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int CorpseBlastSlot = 55;
// 0x55e1d7: the area call's last arguments, E8 at +24, then the block's cleanup test
constexpr const char* AreaCall =
    "48 89 44 24 30 49 8b cd 41 8b 47 70 89 44 24 28 8b 44 24 7c 89 44 24 20 e8 ?? ?? ?? ?? f6 85 48 01 00 00 01";
constexpr uint32_t AreaCallAt = 24;

// What the body passes to its per-unit callback (0x55a350)
struct BlastArgs {
	uint8_t* damage;  // the damage block
	int32_t x, y;
	int32_t fullRange;  // squared: the physical part ends there
};
using AreaFn = void (*)(Game*, Unit*, int32_t x, int32_t y, int32_t radius, uint32_t filter, void* each, BlastArgs*,
                        int32_t, const char* file, int32_t line) noexcept;

SrvDoFn g_stock = nullptr;
AreaFn g_area = nullptr;

struct Cast {
	int32_t skill, level;
};
thread_local const Cast* t_cast = nullptr;  // the srvdo 55 cast whose area hit is still to come

// PD2's order: elemental, then physical (1.13c +0x9f1a0: min + rand(max - min), added to the block's)
void AddSkillDamage(Game* game, Unit* unit, uint8_t* damage, const Cast& cast) noexcept {
	d2r::Engine<void (*)(Unit*, void*, int32_t, int32_t) noexcept>(d2r::sig::ElementalDamage)(unit, damage, cast.skill,
	                                                                                        cast.level);
	const auto physical = [&](const sigscan::Entry& bound) {
		return d2r::Engine<int32_t (*)(uint32_t, Unit*, int32_t, int32_t, int32_t) noexcept>(bound)(
			d2r::DataFlag(game), unit, cast.skill, cast.level, 0);
	};
	const int32_t min = physical(d2r::sig::SkillPhysMin), max = physical(d2r::sig::SkillPhysMax);
	const uint32_t span = max > min ? static_cast<uint32_t>(max - min) : 0;
	*reinterpret_cast<int32_t*>(damage + d2r::rva::DmgPhys) +=
		min + static_cast<int32_t>(d2r::RandomBelow(d2r::api.unitSeed(unit), span));
}

void BlastArea(Game* game, Unit* unit, int32_t x, int32_t y, int32_t radius, uint32_t filter, void* each, BlastArgs* args,
               int32_t flag, const char* file, int32_t line) noexcept {
	// Taken before the hits: a kill may set off another blast, which is not this cast's
	if (const Cast* cast = std::exchange(t_cast, nullptr); cast != nullptr) {
		AddSkillDamage(game, unit, args->damage, *cast);
	}
	g_area(game, unit, x, y, radius, filter, each, args, flag, file, line);
}

auto SrvDoCorpseBlast(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	const Cast cast {skillId, level};
	const Cast* const outer = std::exchange(t_cast, &cast);
	const int64_t result = g_stock(game, unit, skillId, level);
	t_cast = outer;
	return result;
}

}  // namespace

auto InstallCorpseBlast(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const uint64_t slot = d2r::sig::SrvDoTable.rva + CorpseBlastSlot * sizeof(uint64_t);
	// The area call first: alone it changes nothing (no cast is ever named)
	bool on = d2r::sig::SrvDoTable.state == sigscan::State::Ok &&
	          RedirectCall(context, AreaCall, AreaCallAt, reinterpret_cast<uint64_t>(&BlastArea),
	                       reinterpret_cast<uint64_t*>(&g_area));
	if (on) {
		const uint64_t own = At<uint64_t>(reinterpret_cast<const void*>(context->exeBase + slot), 0);
		g_stock = reinterpret_cast<SrvDoFn>(own);
		on = own != 0 && context->PatchWriteU64(slot, &own, sizeof(own), reinterpret_cast<uint64_t>(&SrvDoCorpseBlast));
	}
	plog::Info("corpse-blast: the skill's own damage %s", on ? "on" : "FAILED (area call signature or slot)");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; corpse blast%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallCorpseBlast, 720)
