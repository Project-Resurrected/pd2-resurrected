// Lane S shared: the parts and status counters this lane installs, registered by order (parts.h; #943).
// A lane adds its parts here, in its own folder, and never edits plugin.cpp. Orders are one global sequence.
#include "part_registry.h"

#include "key_drops.h"
#include "max_level_aura.h"
#include "placements.h"
#include "quantity_drops.h"

#include <cstdio>

namespace {

// The placement registry (#947): counts what the encounter files registered; a duplicate encounter or id is a defect
void InstallPlacementsPart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	(void)context;
	const auto& r = placements::Reg_();
	size_t bindings = 0, places = 0;
	for (size_t i = 0; i < r.regs; ++i) {
		bindings += r.bindingCounts[i];
		places += r.placeCounts[i];
	}
	std::snprintf(report, size, "%zu encounters, %zu placements in %zu files%s", bindings, places, r.regs,
	              r.overflowed ? " (REGISTRY FULL)" : "");
}

void PlacementsCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "placements: %u lookups found nothing", placements::Reg_().missing);
}

parts::PartReg r55(55, "placements", InstallPlacementsPart);
parts::PartReg r60(60, "keys", parts::Counted<InstallKeyDrops, 1>);
sigscan::Entry* const MaxLevelUses[] = {
	&d2r::sig::GameKey, &d2r::sig::GameById, &d2r::sig::DataTables, &d2r::sig::ClientUnit, &d2r::sig::UnitDead,
	&d2r::sig::UnitStat, &d2r::sig::UnitHasState, &d2r::sig::SetStateBit, &d2r::sig::SetStateGfxFlag,
};
parts::PartReg r61(61, "maxlevel", parts::Counted<InstallMaxLevelAura, 1>, MaxLevelUses);
parts::CountersReg c50(50, KeyDropsCounters);
parts::CountersReg c55(55, PlacementsCounters);
parts::CountersReg c56(56, QuantityDropsCounters);

}  // namespace
