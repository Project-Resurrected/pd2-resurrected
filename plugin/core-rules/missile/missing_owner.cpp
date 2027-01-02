// More of D2R's missile functions need the missile's owner and do not check that there is one (#4063). A guest who leaves
// while the missile lives is enough to stop the host's game, as with srvhit 4 (sub_missiles.cpp, #4032).
//
// Each asks MissileOwner (95032: 0x490300) and uses the answer as it is:
//   srvhit 9 (0x45d020)   Immolation Arrow, Blaze: the fire disc 0x462b20
//   srvhit 11 (0x45df50)  Abyss's end
//   srvhit 41 (0x456270)  Miasma Bolt and Miasma Chain
//   srvhit 42 (0x460a40)  Blade Warp: the owner goes to UnitDead (0x34c2c0), which asserts on none (Units.cpp:6367, hUnit)
//   srvhit 48 (0x4612c0)  Molten Boulder, Fists of Fire
//   srvhit 51 (0x461530)  Volcano's rocks
//                         all but 42 create missiles with the owner as the source (0x5371a0, Missiles.cpp:202
//                         ptCreate->hSource)
// D2R's other functions for players' missiles leave when there is no owner, e.g. srvhit 1, srvhit 14 and the Miasma clouds,
// or need none: Abyss's pulse (srvdo 39) searches from the missile, and the search (0x439c10) skips every unit then.
// The SDK has no service for a missile's stock functions, so the rule writes their slots.
#include "shared.h"

#include "../skill/registry.h"
#include "sig.h"

namespace {

constexpr int32_t EndMissile = 1;  // the srvhits' own answer without a missile row
constexpr int Hits[] = {9, 11, 41, 42, 48, 51};

MissileSrvHitFn g_hits[std::size(Hits)] = {};

auto HasOwner(Game* game, Unit* missile) noexcept -> bool {
	return game != nullptr && missile != nullptr &&
	       d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile) != nullptr;
}

template <size_t I>
auto SrvHit(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	return HasOwner(game, missile) ? g_hits[I](game, missile, hit) : EndMissile;
}
constexpr MissileSrvHitFn Guards[] = {SrvHit<0>, SrvHit<1>, SrvHit<2>, SrvHit<3>, SrvHit<4>, SrvHit<5>};
static_assert(std::size(Guards) == std::size(Hits));

auto Wrap(const D2RL::PluginContext* context, size_t i) noexcept -> bool {
	const sigscan::Entry& table = d2r::sig::MissileSrvHitTable;
	const uint64_t own = At<uint64_t>(reinterpret_cast<const void*>(table.address), Hits[i] * 8);
	g_hits[i] = reinterpret_cast<MissileSrvHitFn>(own);  // set before the slot moves
	return own != 0 && context->PatchWriteU64(table.rva + static_cast<uint64_t>(Hits[i]) * 8, &own, sizeof(own),
	                                          reinterpret_cast<uint64_t>(Guards[i]));
}

}  // namespace

auto InstallMissingOwner(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	using sigscan::State;
	bool on = d2r::sig::MissileOwner.state == State::Ok && d2r::sig::MissileSrvHitTable.state == State::Ok;
	for (size_t i = 0; on && i < std::size(Hits); ++i) {
		on = Wrap(context, i);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; missiles without an owner end%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallMissingOwner, 890)
