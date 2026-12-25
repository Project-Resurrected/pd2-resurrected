// The odds-only TC roll split out of key_drops.cpp (#943), and the loot shower (tc_roll.h).
#include "tc_roll.h"

#include "log.h"

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t StatLevel = 12, LootPerRoll = 3;

static_assert(Odds(2250, 10, 1) == 22500);      // Jawbone, Hell
static_assert(Odds(1000, 1000, 1) == 1000000);  // Demonic Cube, Hell
static_assert(Odds(200, 0, 1) == 200);          // Worldstone Shard
static_assert(Odds(127, 1, 2) == 125);
static_assert(Odds(127, 1, 9) == 127);
static_assert(Odds(0, 10, 1) == 0);

}  // namespace

std::atomic<uint32_t> g_tcMissing {0};

auto TcByName(uint8_t dataFlag, const char* name) noexcept -> const uint8_t* {
	using namespace d2r::rva;
	const uint8_t* tables = d2r::Engine<const uint8_t* (*)(uint8_t) noexcept>(d2r::sig::DataTables)(dataFlag);
	if (tables == nullptr) {
		return nullptr;
	}
	const int32_t index = d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::TcIndexByName)(
		At<void*>(tables, TablesTcNames), name, 0);
	return index > 0 ? d2r::Engine<const uint8_t* (*)(uint8_t, uint16_t, int32_t) noexcept>(d2r::sig::TcRecord)(
						   dataFlag, static_cast<uint16_t>(index), 0)
	                 : nullptr;
}

// shortcut: all items drop on one frame, where PD2 spreads them 5 frames apart; stagger them if the pile must land like
// PD2's shower
auto TcShower(Game* game, Unit* unit, const char* name, int32_t count) noexcept -> int32_t {
	const uint8_t* tc = TcByName(static_cast<uint8_t>(d2r::DataFlag(game)), name);
	if (tc == nullptr) {
		plog::Warn("loot shower: no TC \"%s\"", name);
		return 0;
	}
	const int32_t ilvl = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, StatLevel, 0);
	int32_t dropped = 0;
	for (int32_t roll = 0; roll < 2 * count && dropped < count; ++roll) {  // PD2 rolls until done; a TC that drops nothing must end
		Unit* items[6] = {};
		int32_t n = 0;
		d2r::Engine<void (*)(Game*, Unit*, Unit*, const uint8_t*, int32_t, int32_t, int32_t, Unit**, int32_t*, int32_t) noexcept>(
			d2r::sig::TcDrop)(game, unit, unit, tc, 0, ilvl, 0, items, &n, LootPerRoll);
		dropped += n;
	}
	return dropped;
}

auto TcOdds(uint8_t dataFlag, const char* name, int32_t players) noexcept -> int64_t {
	using namespace d2r::rva;
	const uint8_t* tc = TcByName(dataFlag, name);
	if (tc == nullptr) {
		if (plog::Sample(g_tcMissing)) {
			plog::Warn("key drops: no TC \"%s\" (%u so far)", name, g_tcMissing.load());
		}
		return 0;
	}
	return Odds(At<uint16_t>(tc, TcUnique), At<uint16_t>(tc, TcSet), players);
}
