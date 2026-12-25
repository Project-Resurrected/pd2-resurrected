// The final pair's shared life (docs/pd2/uber-bosses-dll.md, section 5, read again for #475).
//
// PD2's damage-type step (ProjectDiablo.dll 0x10302ca0, in place of 1.13c's 0x6fcfbd00): after the resists, when a
// clone (rathmaBoneClone or rathmaPoisonClone) takes a flagged type and both boss slots (game +0x2600 / +0x2604) are
// set, and the other clone is not in mode 0 or 12, the hit's damage of that type is halved (0x1037c4c0 with 50 / 100;
// the double at 0x1044fc08 is 50.0) and, unless the other has state 8, the other loses that half from its life
// (stat 6, not below 0). Poison (0x103055b0) puts the same poison (rate and length) on the other clone through
// 0x10305460, under the same slot and mode tests and without the state 8 one.
//
// The step is D2RCore's; the port takes its damage from the Combat service's damage listener. Loader 1.4 replaced D2R's
// poison apply with D2RCore's ApplyPoison, so the poison copy listens to the combat service's timed states (state 2) and calls the
// game's own call target (sig::PoisonApply, the thunk) for the other clone.
// The slots are the AI's (rathma_ai.cpp): the unit ids its think keeps per game.
#include "rathma_life.h"

#include "log.h"
#include "pd2_engine.h"
#include "rathma_pair.h"
#include "rathma_split.h"

#include <D2RLPlugin/combat.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t StateResistAll = 8;
constexpr int32_t StatLife = 6;

using PoisonFn = void (*)(Unit* attacker, Unit* victim, int32_t rate, int32_t length, int32_t a5, int32_t a6,
                          int32_t a7) noexcept;
thread_local bool g_copying = false;  // the copy fires the listener again for the other clone

std::atomic<uint32_t> g_hits {0};
std::atomic<uint32_t> g_shared {0};
std::atomic<uint32_t> g_poisons {0};

auto Life(Unit* unit) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, StatLife, 0);
}

// The Combat service's damage listener (loader 1.4, #2681) runs after the resists, once per damage type of a hit. Gap:
// it reports six types (physical, fire, lightning, cold, magic, poison); PD2's step also halves the three leech types.
auto SharedStep(const D2RL::PluginContext*, D2RL::Combat::DamageEvent* event, void*) noexcept -> void {
	using namespace d2r::rva;
	Unit* other = pd2::rathma::Partner(static_cast<Game*>(event->game), static_cast<Unit*>(event->targetUnit));
	if (other == nullptr || event->damage <= 0) {
		return;
	}
	const int32_t half = pd2::rathma::Half(event->damage);
	event->damage = half;
	++g_hits;
	if (d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(other, StateResistAll) != 0) {
		return;
	}
	const int32_t before = Life(other);
	d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(other, StatLife,
	                                                                             std::max(0, before - half), 0);
	++g_shared;
}

void SharedPoison(const D2RL::PluginContext*, D2RL::Combat::TimedStateEvent* event, void*) noexcept {
	// PD2's own guard also wants the attacker
	if (g_copying || event == nullptr || event->sourceUnit == nullptr || event->targetUnit == nullptr || event->value <= 0 ||
	    event->duration <= 0) {
		return;
	}
	auto* victim = static_cast<Unit*>(event->targetUnit);
	if (Unit* other = pd2::rathma::Partner(static_cast<Game*>(event->game), victim); other != nullptr) {
		g_copying = true;  // a5..a7 as the hit's own call (0x44d262): its skill, -1, -1
		d2r::Engine<PoisonFn>(d2r::sig::PoisonApply)(static_cast<Unit*>(event->sourceUnit), other, event->value,
		                                             event->duration, static_cast<int32_t>(event->skillId), -1, -1);
		g_copying = false;
		++g_poisons;
	}
}

}  // namespace

auto InstallRathmaLife(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const D2RL::CombatService* combat = nullptr;
	const bool haveCombat = context->QueryService(&combat) == D2RL::ServiceQueryResult::Success &&
	                        D2RL::HasCombatServiceField(combat, D2RL::CombatServiceRequiredSize);
	D2RL::Combat::ListenerHandle handle = D2RL::Combat::InvalidHandle;
	const D2RL::Combat::DamageListener damage {.structSize = D2RL::Combat::DamageListenerSize, .callback = SharedStep};
	const bool step = haveCombat && combat->registerDamageListener(context, &damage, &handle) == D2RL::Combat::Result::Success;
	const D2RL::Combat::TimedStateListener listener {.structSize = D2RL::Combat::TimedStateListenerSize,
	                                                 .stateId = 2,  // poison
	                                                 .callback = SharedPoison};
	const bool poison = d2r::sig::PoisonApply.state == sigscan::State::Ok && haveCombat &&
	                    combat->registerTimedStateListener(context, &listener, &handle) == D2RL::Combat::Result::Success;
	std::snprintf(report, reportSize, "damage step%s; poison%s",
	              step ? "" : " FAILED (no combat service)",
	              poison ? "" : " FAILED (no combat service or PoisonApply)");
	return (step ? 1 : 0) + (poison ? 1 : 0);
}

auto RathmaLifeCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "rathma life: %u halved hits, %u taken from the other clone, %u poisons copied",
	              g_hits.load(), g_shared.load(), g_poisons.load());
}
