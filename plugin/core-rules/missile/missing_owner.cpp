// More of D2R's missile functions need the missile's owner and do not check that there is one (#4063). A guest who leaves
// while the missile lives is enough to stop the host's game, as with srvhit 4 (sub_missiles.cpp, #4032).
//
// Each asks MissileOwner (95032: 0x490300) and uses the answer as it is:
//   srvdo 39 (0x4576b0)   Abyss: every Param1 frames the owner goes to the area search 0x4327d0, which asserts on none
//                         (Skills.cpp:519, ptGame && hUnit)
//   srvhit 9 (0x45d020)   Immolation Arrow, Blaze: the fire disc 0x462b20
//   srvhit 11 (0x45df50)  Abyss's end
//   srvhit 41 (0x456270)  Miasma Bolt and Miasma Chain
//   srvhit 48 (0x4612c0)  Molten Boulder, Fists of Fire
//   srvhit 51 (0x461530)  Volcano's rocks
//                         the five srvhits create missiles with the owner as the source (0x5371a0, Missiles.cpp:202
//                         ptCreate->hSource)
// D2R's other functions for players' missiles leave when there is no owner, e.g. srvhit 1, srvhit 14 and the Miasma clouds.
// The SDK has no service for a missile's stock functions, so the rule writes their slots.
#include "shared.h"

#include "../skill/registry.h"
#include "sig.h"

namespace {

constexpr int32_t EndMissile = 1;  // the srvhits' own answer without a missile row
constexpr int AbyssDo = 39;
constexpr int Hits[] = {9, 11, 41, 48, 51};

MissileSrvDoFn g_abyss = nullptr;
MissileSrvHitFn g_hits[std::size(Hits)] = {};

auto HasOwner(Game* game, Unit* missile) noexcept -> bool {
	return game != nullptr && missile != nullptr &&
	       d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile) != nullptr;
}

// Without an owner the Abyss only runs out: srvdo 1, which its own function runs between two ticks
auto SrvDoAbyss(Game* game, Unit* missile) noexcept -> int64_t {
	return HasOwner(game, missile) ? g_abyss(game, missile)
	                               : d2r::Engine<MissileSrvDoFn>(d2r::sig::MissileSrvDoDefault)(game, missile);
}

template <size_t I>
auto SrvHit(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	return HasOwner(game, missile) ? g_hits[I](game, missile, hit) : EndMissile;
}
constexpr MissileSrvHitFn Guards[] = {SrvHit<0>, SrvHit<1>, SrvHit<2>, SrvHit<3>, SrvHit<4>};
static_assert(std::size(Guards) == std::size(Hits));

template <class Fn>
auto Wrap(const D2RL::PluginContext* context, const sigscan::Entry& table, int slot, Fn* stock, Fn guard) noexcept -> bool {
	const uint64_t own = At<uint64_t>(reinterpret_cast<const void*>(table.address), slot * 8);
	*stock = reinterpret_cast<Fn>(own);  // set before the slot moves
	return own != 0 && context->PatchWriteU64(table.rva + static_cast<uint64_t>(slot) * 8, &own, sizeof(own),
	                                          reinterpret_cast<uint64_t>(guard));
}

}  // namespace

auto InstallMissingOwner(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	using sigscan::State;
	bool on = d2r::sig::MissileOwner.state == State::Ok && d2r::sig::MissileSrvDoDefault.state == State::Ok &&
	          d2r::sig::MissileSrvDoTable.state == State::Ok && d2r::sig::MissileSrvHitTable.state == State::Ok;
	if (on) {
		on = Wrap(context, d2r::sig::MissileSrvDoTable, AbyssDo, &g_abyss, static_cast<MissileSrvDoFn>(SrvDoAbyss));
		for (size_t i = 0; i < std::size(Hits); ++i) {
			on = Wrap(context, d2r::sig::MissileSrvHitTable, Hits[i], &g_hits[i], Guards[i]) && on;
		}
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; missiles without an owner end%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallMissingOwner, 890)
