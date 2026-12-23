// The Uber Tristram primes summon their minions (UB3, #483). PD2 fights the primes with the plain act-boss AIs and
// writes a wrapper for each into D2Game's AI table (ProjectDiablo.dll 0x10361150): Mephisto 0x10357ba0, Diablo
// 0x10357d50, BaalCrab 0x10357f00. Each runs on the AI tick, rolls for one minion near the prime, then calls the
// original think. The same AI rows run the act bosses, so a wrapper acts only for its prime's class.
// No PluginSDK service runs code on a monster's AI tick or spawns a monster, so the wrappers register on the three AI
// rows through ai_hooks.cpp (one table write per row), and the spawn is the engine's, as map_events.cpp does it.
#include "prime_minions.h"

#include "ai_hooks.h"
#include "log.h"

#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

// PD2's prime ids (the port keeps vanilla's monstats rows at their ids)
constexpr int32_t UberMephisto = 704, UberDiablo = 705, UberBaal = 709;
// PD2's sets 0x105ddebc, 0x105dde74 and 0x105ddfa8 (filled at start by 0x10167bd0, 0x10167c40, 0x10167c90)
constexpr int32_t MephistoMinions[] = {725, 726, 727, 728, 729, 730};  // skeleton8, sk_archer11, skmage_*
constexpr int32_t DiabloMinions[] = {712};                             // megademon6
constexpr int32_t BaalMinions[] = {731, 732};                          // vampire9, wraith9
constexpr int32_t ModeDead = 12;
constexpr int32_t ModeSkill1 = 8;  // PD2's spawn mode

struct Prime {
	int32_t classId;
	const int32_t* minions;
	size_t count;
	bool needsTarget;
	int32_t cap;  // spawns while fewer of its minions live
};

Prime g_primes[] = {
	{UberMephisto, MephistoMinions, std::size(MephistoMinions), true, 40},
	{UberDiablo, DiabloMinions, std::size(DiabloMinions), true, 15},
	{UberBaal, BaalMinions, std::size(BaalMinions), false, 20},
};

std::atomic<uint32_t> g_ticks {0};
std::atomic<uint32_t> g_spawned {0};
std::atomic<uint32_t> g_failed {0};

// shortcut: PD2 rolls the chance with 0x1036f320 (not read) and the pick with the CRT's rand(); both use the CRT's
// rand here, seeded once per thread as map_events.cpp does
auto Rand() noexcept -> int32_t {
	static thread_local const bool seeded = (std::srand(static_cast<unsigned>(__rdtsc())), true);
	(void)seeded;
	return std::rand();
}

// PD2 0x10357a20: the prime's minions that are not dead, in its room and the rooms by it.
// shortcut: PD2 also removes the corpses of dead non-primes there (0x1036d1e0); add it if corpses pile up
auto LiveMinions(const Prime& prime, Unit* boss) noexcept -> int32_t {
	using namespace d2r::rva;
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(boss);
	void** rooms = nullptr;
	uint32_t count = 0;
	if (room != nullptr) {
		d2r::Engine<void (*)(void*, void***, uint32_t*) noexcept>(d2r::sig::NearRooms)(room, &rooms, &count);
	}
	int32_t live = 0;
	for (uint32_t r = 0; rooms != nullptr && r < count; ++r) {
		for (auto* unit = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::RoomFirstUnit)(rooms[r]); unit != nullptr;
		     unit = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::NextUnitInRoom)(unit)) {
			if (unit != boss && At<int32_t>(unit, UnitType) == UnitMonster && At<int32_t>(unit, UnitMode) != ModeDead &&
			    std::find(prime.minions, prime.minions + prime.count, At<int32_t>(unit, UnitClassId)) !=
			        prime.minions + prime.count) {
				++live;
			}
		}
	}
	return live;
}

// The spawn half of PD2's wrappers: a random spot within r of the prime, r = clamp(aidist - target distance, 3, 20),
// a free spot by it, then the minion in mode 8 with no treasure and no experience.
// shortcut: PD2 then calls 0x10339ad0(minion, prime), an import PD2 resolves by ordinal (not read yet; likely ties the
// minion to the prime); read it if the minions act unlike PD2's
auto Summon(Game* game, Unit* boss, const Prime& prime, const uint8_t* tick) noexcept -> void {
	using namespace d2r::rva;
	const int32_t id = prime.minions[static_cast<uint32_t>(Rand()) % prime.count];
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(
		d2r::DataFlag(game), prime.classId);
	const int32_t aidist = record != nullptr ? At<uint8_t>(record, MonAiDist + At<uint8_t>(game, GameDifficulty)) : 0;
	const int32_t r = std::clamp(aidist - At<int32_t>(tick, AiTickDistance), 3, 20);
	int32_t xy[2];
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(boss, xy);
	xy[0] += static_cast<int32_t>(static_cast<uint32_t>(Rand()) % (2 * r)) - r;
	xy[1] += static_cast<int32_t>(static_cast<uint32_t>(Rand()) % (2 * r)) - r;
	void* found = nullptr;
	d2r::Engine<void (*)(Game*, void*, int32_t*, uint32_t, uint32_t, void**, uint64_t, int32_t) noexcept>(d2r::sig::FindFreeSpot)(
		game, d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(boss), xy, 3, 0x400, &found, 5, 100);
	Unit* minion = found != nullptr
		? d2r::Engine<Unit* (*)(Game*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, int16_t) noexcept>(
			  d2r::sig::SpawnMonster)(game, found, xy[0], xy[1], id, ModeSkill1, -1, 0)
		: nullptr;
	if (minion == nullptr) {
		if (plog::Sample(g_failed)) {
			plog::Warn("primes: no minion %d by prime %d (%u failed)", id, prime.classId, g_failed.load());
		}
		return;
	}
	d2r::Engine<void (*)(Unit*, uint32_t, int32_t) noexcept>(d2r::sig::SetUnitFlags)(minion, UnitNoTreasure | UnitNoExperience, 1);
	++g_spawned;
}

constexpr int32_t AiRows[] = {50, 51, 135};

// ai_hooks hands only the prime's class here
template <size_t I>
auto Think(Game* game, Unit* monster, uint8_t* tick) noexcept -> void {
	using namespace d2r::rva;
	const Prime& prime = g_primes[I];
	if (game != nullptr && tick != nullptr && (!prime.needsTarget || At<void*>(tick, AiTickTarget) != nullptr)) {
		++g_ticks;
		const int32_t live = LiveMinions(prime, monster);
		const int32_t roll = Rand() % 100;
		// Mephisto: (60 - n) x 2 percent; Diablo 30, Baal 20
		const int32_t chance = I == 0 ? (60 - live) * 2 : I == 1 ? 30 : 20;
		if (live < prime.cap && roll < chance) {
			Summon(game, monster, prime, tick);
		}
	}
	ai_registry::Vanilla(AiRows[I])(game, monster, tick);
}

constexpr ai_registry::ThinkFn Wrappers[] = {Think<0>, Think<1>, Think<2>};
static_assert(std::size(Wrappers) == std::size(g_primes) && std::size(AiRows) == std::size(g_primes));

}  // namespace

auto InstallPrimeMinions(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	int installed = 0;
	const char* refusal = nullptr;  // the first refusal: a later success clears LastRefusal
	// Resolved at install (after d2r::Bind): Mephisto, Diablo, Baal
	const uint64_t d2rThinks[] = {d2r::sig::AiMephisto.address, d2r::sig::AiDiablo.address, d2r::sig::AiBaalCrab.address};
	for (size_t i = 0; i < std::size(g_primes); ++i) {
		if (ai_registry::RegisterAt(context, AiRows[i], d2rThinks[i], g_primes[i].classId, Wrappers[i])) {
			++installed;
		} else if (refusal == nullptr) {
			refusal = ai_registry::LastRefusal();
		}
	}
	std::snprintf(report, reportSize, "prime minions on AI rows 50, 51, 135%s%s%s", refusal != nullptr ? " FAILED (" : "",
	              refusal != nullptr ? refusal : "", refusal != nullptr ? ")" : "");
	return installed == static_cast<int>(std::size(g_primes)) ? 1 : 0;
}

auto PrimeMinionsCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "primes: %u summon ticks, %u minions summoned, %u failed", g_ticks.load(),
	              g_spawned.load(), g_failed.load());
}
