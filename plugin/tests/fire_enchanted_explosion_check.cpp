// Host self-check of plugin/common/fire_enchanted_explosion.h: the Fire Enchanted death explosion's difficulty step.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target fire_enchanted_explosion_check
#include "fire_enchanted_explosion.h"

#include <cstdint>
#include <cstdio>

namespace fe = pd2::fire_enchanted;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

namespace {

// difficultylevels (D2R and PD2 alike): MonsterCEDamagePercent; D2R's MonsterFireEnchantExplosionDamagePercent
constexpr int32_t CorpsePercent[] = {50, 35, 20};
constexpr int32_t ExplosionPercent[] = {75, 50, 13};

// The explosion before the 60% split, from the monster's level-based life
auto Before(int32_t life, int32_t difficulty) -> int32_t {
	return fe::Ratio(fe::Ratio(life, CorpsePercent[difficulty]), ExplosionPercent[difficulty]);
}
auto After(int32_t life, int32_t difficulty) -> int32_t {
	return fe::Scaled(fe::Ratio(life, CorpsePercent[difficulty]), difficulty, ExplosionPercent[difficulty]);
}

// 1.13c D2Game +0x267dd..+0x267ef as PD2 runs it, emulated register by register (shr eax,0x20 shifts by 0 on x86)
auto Pd2Registers(int32_t esi) -> int32_t {
	const int64_t product = int64_t{0x55555555} * esi;
	uint32_t edx = static_cast<uint32_t>(static_cast<uint64_t>(product) >> 32);
	edx -= static_cast<uint32_t>(esi);
	edx = static_cast<uint32_t>(static_cast<int32_t>(edx) >> 1);
	uint32_t eax = edx >> (0x20 & 0x1f);
	eax += edx;
	return static_cast<int32_t>(static_cast<uint32_t>(esi) + eax);
}

}  // namespace

int main() {
	// Nightmare: D2R's 50% of the corpse share before, PD2's integer third after
	struct Row { int32_t life, before, after; };
	constexpr Row NightmareRows[] = {{0, 0, 0}, {100, 17, 11}, {1000, 175, 116}, {4321, 756, 502}, {20000, 3500, 2332}, {250000, 43750, 29166}};
	for (const Row& row : NightmareRows) {
		char name[96];
		std::snprintf(name, sizeof(name), "nightmare life %d: %d -> %d", row.life, row.before, row.after);
		CHECK(name, Before(row.life, fe::Nightmare) == row.before && After(row.life, fe::Nightmare) == row.after);
	}
	// Tiny values: PD2's rounding goes to -1 (no damage, as D2R's random roll of <= 0 is 0)
	CHECK("x = 1 gives -1", fe::Pd2Nightmare(1) == -1);
	CHECK("x = 3 gives -1", fe::Pd2Nightmare(3) == -1);
	CHECK("x = 5 gives 1", fe::Pd2Nightmare(5) == 1);
	CHECK("x = 1001 gives 333", fe::Pd2Nightmare(1001) == 333);

	// The formula is PD2's instructions over every value the explosion can take, and some it cannot
	bool same = true;
	for (int32_t x = -5000; x <= 2000000 && same; ++x) {
		same = fe::Pd2Nightmare(x) == Pd2Registers(x);
	}
	CHECK("matches PD2's registers from -5000 to 2000000", same);
	CHECK("matches PD2's registers at INT32_MAX", fe::Pd2Nightmare(INT32_MAX) == Pd2Registers(INT32_MAX));

	// Normal and Hell keep D2R's percent step
	constexpr int32_t Lives[] = {0, 3, 100, 1000, 4321, 20000, 250000, 0x200000};
	bool kept = true;
	for (const int32_t life : Lives) {
		kept = kept && After(life, 0) == Before(life, 0) && After(life, 2) == Before(life, 2);
	}
	CHECK("normal and hell unchanged", kept);
	CHECK("normal life 1000 stays 375", After(1000, 0) == 375);
	CHECK("hell life 1000 stays 26", After(1000, 2) == 26);

	// The ratio helper splits large values as the engine does
	CHECK("ratio 0x200000 x 50", fe::Ratio(0x200000, 50) == 0x200000 / 100 * 50);
	CHECK("ratio small", fe::Ratio(350, 50) == 175);

	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
