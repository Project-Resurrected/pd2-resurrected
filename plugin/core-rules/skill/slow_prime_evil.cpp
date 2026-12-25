// Slow does not slow the prime evils, as in PD2 (#2004).
//
// PD2's aura event 19 (item_slow; ProjectDiablo.dll 0x10346df0 PD2.gpr, 0x10346e00 installed, over 1.13c's in D2Game's
// event table +0x1077a8) returns 0 when the target is a monster for which D2Common #10278 is true (monstats flags bit 7,
// the `primeevil` column), and on player vs player (not ported: PvP is cut), else runs vanilla. In D2R an equipped
// item's slow node (events 5 and 6) runs through D2RCore's dispatcher and its own copy of the event table, never D2R's
// event 19 (0x5849d0), as item crushing blow does (#446). So item_rules.cpp's HitEvent relay, which already hides
// crushing blow and open wounds nodes for that dispatch, calls in here: on a prime evil the slow nodes are hidden for
// the call and not rerun. No SDK service reaches an item event node.
#include "common.h"

#include "log.h"
#include "pd2_engine.h"

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t StatSlow = 150;     // item_slow
thread_local const SlowNodes* t_slowScope = nullptr;

// A hidden slow node holds its event in the high byte and 0xff in the low one: neither a byte nor a word compare matches
// an event, and a nested call for the other event (5 melee, 6 missile) never shows it
constexpr auto Hidden(int32_t event) noexcept -> uint16_t {
	return static_cast<uint16_t>(event << 8 | 0xff);
}
static_assert(Hidden(5) == 0x05ff && (Hidden(6) & 0xff) != 6);

// Walk the live list so new registrations follow the same rule and freed nodes are never written.
auto SetSlowNodes(Unit* unit, int32_t event, bool hide) noexcept -> void {
	using namespace d2r::rva;
	const auto visible = static_cast<uint16_t>(event);
	const auto hidden = Hidden(event);
	const auto from = hide ? visible : hidden;
	const auto to = hide ? hidden : visible;
	d2r::ForEachEventNode(unit, [&](uint8_t* node) noexcept {
		if (At<int32_t>(node, EventNodeStat) == StatSlow && At<uint16_t>(node, EventNodeEvent) == from) {
			*reinterpret_cast<uint16_t*>(node + EventNodeEvent) = to;
		}
		return true;
	});
}

auto IsPrimeEvil(Game* game, Unit* target) noexcept -> bool {
	using namespace d2r::rva;
	if (At<int32_t>(target, UnitType) != UnitMonster) {
		return false;
	}
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(
	    d2r::DataFlag(game), At<int32_t>(target, UnitClassId));
	return record != nullptr && (At<uint32_t>(record, MonFlags) & MonPrimeEvil) != 0;
}

}  // namespace

auto SlowPrimeEvilBegin(Game* game, int32_t event, Unit* unit, Unit* target, SlowNodes& nodes) noexcept -> void {
	nodes = {unit, event, t_slowScope, IsPrimeEvil(game, target), false};
	for (auto* outer = nodes.outer; outer != nullptr; outer = outer->outer) {
		if (outer->unit == unit && outer->event == event) {
			nodes.outerPrime = outer->prime;
			break;
		}
	}
	t_slowScope = &nodes;
	if (nodes.prime || nodes.outerPrime) {
		SetSlowNodes(unit, event, nodes.prime);
	}
}

auto SlowPrimeEvilEnd(const SlowNodes& nodes) noexcept -> void {
	if (nodes.prime || nodes.outerPrime) {
		SetSlowNodes(nodes.unit, nodes.event, nodes.outerPrime);
	}
	t_slowScope = nodes.outer;
}
