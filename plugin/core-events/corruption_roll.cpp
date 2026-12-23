// General roll helpers (#943): the CRT roll and PD2's corruption / Desecration
// roll over cubemain's corruption rows. Retained by core-rules' lane (corruption, Demonic Cube, Desecration); the
// map-drop and brick callers only borrow them.
#include "corruption_roll.h"

#include "cube_input_match.h"
#include "log.h"
#include "property_ids.h"

#include <intrin.h>

#include <cstdlib>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t StatCorrupted = 413, StatCorruptor = 414;  // PD2 360 and 361
// properties.txt corrupt, corruptnum, desecrate, desecratenum by code (#1371); -1 when a code is missing: corruption is then off
struct CorruptProps {
	int32_t corrupt = propids::Resolve("corrupt"), corruptNum = propids::Resolve("corruptnum"),
	        desecrate = propids::Resolve("desecrate"), desecrateNum = propids::Resolve("desecratenum");
	bool ok() const noexcept { return corrupt >= 0 && corruptNum >= 0 && desecrate >= 0 && desecrateNum >= 0; }
};
constexpr int32_t DesecrateFloor = 851;  // PD2's Desecration roll, 851-999

}  // namespace

// The CRT's rand state is per thread and starts at seed 1: seed each thread once, or every session rolls the same
auto RollRand() noexcept -> int32_t {
	static thread_local const bool seeded = (std::srand(static_cast<unsigned>(__rdtsc())), true);
	(void)seeded;
	return std::rand();
}

// PD2's 0x103649d0: a random corruption outcome from cubemain's corruption rows (op 16 or 18 on `corruptor` with a
// value), unless the item is corrupted. Only rows whose first input matches the item (PD2's own check: class, type,
// quality, socketed, ethereal) and whose second is the Worldstone Shard or nothing count. The group's "destroyed
// (rare)" row (rare usetype output, no third mod) sets the roll to value..999, so the outcome is one of the rows after
// it and never the destroyed one; the first row whose value beats the roll puts its mods on.
// With `desecrate` (PD2's flag 1, Desecration) the roll is 851-999 from the start (an amulet's rows 682-689) and the
// row's corrupt/corruptnum go on as desecrate/desecratenum; the caller checks the item.
auto CorruptItem(Game* game, Unit* item, bool desecrate) noexcept -> bool {
	using namespace d2r::rva;
	static const CorruptProps props;  // resolved on first use, after the plugin loaded (propids::Init)
	if (!props.ok()) {
		return false;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	if (!desecrate && stat(item, StatCorrupted, 0) != 0) {
		return false;
	}
	const auto record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::CubeRecipe);
	const int32_t rows = d2r::Engine<int32_t (*)(uint32_t) noexcept>(d2r::sig::CubeRecipeCount)(dataFlag);
	int32_t floor = desecrate ? DesecrateFloor : 0;
	int32_t roll = desecrate ? DesecrateFloor + RollRand() % (1000 - DesecrateFloor) : 0;
	for (int32_t i = 0; i < rows; ++i) {
		const uint8_t* r = record(dataFlag, i);
		if (r == nullptr || r[CubeEnabled] == 0 || (r[CubeOp] != 16 && r[CubeOp] != 18) ||
		    At<int32_t>(r, CubeParam) != StatCorruptor || At<int32_t>(r, CubeValue) == 0) {
			continue;
		}
		const uint8_t* in = r + CubeInputs;
		if (!pd2::CorruptionShardOk(dataFlag, r) || !pd2::CubeInputMatches(in, item)) {
			continue;
		}
		const int32_t value = At<int32_t>(r, CubeValue);
		if (!desecrate && r[CubeOutType] == 0xff && r[CubeOutQuality] == 6 &&
		    At<int32_t>(r, CubeOutMods + 2 * CubeModSize) == -1) {
			floor = value;
			roll = value < 1000 ? value + RollRand() % (1000 - value) : value;  // PD2 divides by 0 at 1000
		}
		if (floor == 0 || roll >= value) {
			continue;
		}
		for (int m = 0; m < 5; ++m) {
			const uint8_t* mod = r + CubeOutMods + m * CubeModSize;
			if (At<int32_t>(mod, 0) == -1) {
				break;
			}
			int32_t prop = At<int32_t>(mod, 0);
			if (desecrate) {
				prop = prop == props.corrupt ? props.desecrate : prop == props.corruptNum ? props.desecrateNum : prop;
			}
			int32_t property[4] = {prop, At<int16_t>(mod, 4), At<int16_t>(mod, 6), At<int16_t>(mod, 8)};
			d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::ApplyCubeMod)(item, property);
		}
		return true;
	}
	return false;
}
