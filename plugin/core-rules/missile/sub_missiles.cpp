// A missile whose owner left the game starts no sub-missiles (#4032).
// D2R's srvhit 4 (0x45ddb0) names the missile's owner as the source of HitSubMissile1-4 without checking that there is one,
// and the create call stops the host's game on it (Missiles.cpp:202 ptCreate->hSource). A guest who leaves with the missile
// in the air is enough. The SDK has no service for a missile's stock hit function, so the rule writes its slot.
#include "shared.h"

#include "../skill/registry.h"
#include "sig.h"

namespace {
constexpr int StockSlot = 4;  // Freezing Arrow, Claws of Thunder's bolt, Royal Strike's meteor
constexpr int32_t EndMissile = 1;  // srvhit 4's own answer without a missile row
}  // namespace

auto missiles::HitSubMissiles(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	if (game == nullptr || missile == nullptr ||
	    d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile) == nullptr) {
		return EndMissile;
	}
	return d2r::Engine<MissileSrvHitFn>(d2r::sig::SrvHitSubMissiles)(game, missile, hit);
}

auto InstallSubMissileOwner(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	bool on = d2r::sig::MissileOwner.state == sigscan::State::Ok && d2r::sig::SrvHitSubMissiles.state == sigscan::State::Ok &&
	          d2r::sig::MissileSrvHitTable.state == sigscan::State::Ok;
	if (on) {
		const uint64_t slot = d2r::sig::MissileSrvHitTable.rva + StockSlot * sizeof(uint64_t);
		const uint64_t own = d2r::sig::SrvHitSubMissiles.address;  // the write fails when the slot holds anything else
		on = context->PatchWriteU64(slot, &own, sizeof(own), reinterpret_cast<uint64_t>(&HitSubMissiles));
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; sub-missiles need an owner%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallSubMissileOwner, 880)
