// Host self-check of plugin/common/missile_to_hit.h (#3610): the attack rating a missile brings to the to-hit roll. The
// fake missiles carry the stat 19 D2R's createMissile would store, so a formula that read it would double-count here.
// The to-hit numbers are skills.txt's; tools/tests/test_hit_rules.py holds the table to them.
//   cmake --build plugin/build --config Release --target missile_to_hit_check
#include "missile_to_hit.h"

#include <cstdint>
#include <cstdio>

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

namespace {

struct Unit {
	int32_t ar = 0;            // an owner's stat 19, or what createMissile stored on a missile
	int32_t base = 0, perLevel = 0, level = 0;  // a missile's skill (ToHit, LevToHit) and level
	int32_t throwMastery = 0;  // an owner's passive_mastery_throw_th for the weapon in hand
};

struct Engine {
	mutable const Unit* skillOf = nullptr;
	auto Skill(Unit* missile) const noexcept -> int32_t { skillOf = missile; return 1; }
	auto Level(Unit* missile) const noexcept -> int32_t { return missile->level; }
	auto SkillToHit(Unit*, int32_t, int32_t level) const noexcept -> int32_t {  // D2R 0x339040
		return level > 0 ? skillOf->base + (level - 1) * skillOf->perLevel : 0;
	}
	auto ThrowMastery(Unit* owner) const noexcept -> int32_t { return owner->throwMastery; }
};

auto Rating(Unit missile, Unit owner) noexcept -> int32_t {
	return pd2::missile_to_hit::AttackRating(Engine {}, &missile, &owner);
}
// D2R's roll 0x44ba60 on a monster owner: its own stat 19 + the rating the collision passes (dexterity 0)
auto MonsterRoll(Unit missile, Unit owner) noexcept -> int32_t { return owner.ar + Rating(missile, owner); }

}  // namespace

int main() {
	constexpr Unit archer {.ar = 1000};
	constexpr Unit thrower {.ar = 1000, .throwMastery = 220};
	constexpr Unit magicArrow {.base = 10, .perLevel = 9, .level = 20};
	constexpr Unit fireArrow {.base = 10, .perLevel = 10, .level = 20};  // Cold Arrow has the same cells
	constexpr Unit multipleShot {.base = 8, .perLevel = 6, .level = 20};
	constexpr Unit splitThrow {.base = 40, .perLevel = 15, .level = 20};
	CHECK("Magic Arrow 20: +181", Rating(magicArrow, archer) == 181);
	CHECK("Fire and Cold Arrow 20: +200", Rating(fireArrow, archer) == 200);
	CHECK("Multiple Shot 20: +122", Rating(multipleShot, archer) == 122);
	CHECK("Split Throw 20: +325", Rating(splitThrow, archer) == 325);
	CHECK("Split Throw 20 with Throwing Mastery: +325 +220", Rating(splitThrow, thrower) == 545);
	CHECK("level 1 gives the base", Rating({.base = 10, .perLevel = 9, .level = 1}, archer) == 10);

	// Missiles that already store the skill's to-hit (creation flag 0x1000): it counts once
	CHECK("Double Throw 20 stores 320, +320 +220", Rating({.ar = 320, .base = 35, .perLevel = 15, .level = 20}, thrower) == 540);
	CHECK("Strafe 20 stores 194, +194", Rating({.ar = 194, .base = 80, .perLevel = 6, .level = 20}, archer) == 194);
	CHECK("Blade Fury 20 stores 345, +345", Rating({.ar = 345, .base = 60, .perLevel = 15, .level = 20}, archer) == 345);
	CHECK("any srvmissile stores its skill's to-hit, counted once", Rating({.ar = 200, .base = 10, .perLevel = 10, .level = 20}, archer) == 200);

	// A monster's or pet's missile stores the monster's own stat 19, which the roll adds from the owner
	constexpr Unit monster {.ar = 800};
	CHECK("a monster's attack rating counts once", MonsterRoll({.ar = 800, .level = 5}, monster) == 800);
	CHECK("a monster skill's to-hit counts on top", MonsterRoll({.ar = 800, .base = 20, .perLevel = 5, .level = 5}, monster) == 840);

	CHECK("a throw with no skill level: the mastery alone", Rating({}, thrower) == 220);
	Unit unit {.ar = 500, .base = 10, .level = 1, .throwMastery = 5};
	CHECK("no owner or no missile: 0", pd2::missile_to_hit::AttackRating(Engine {}, &unit, static_cast<Unit*>(nullptr)) == 0 &&
	                                       pd2::missile_to_hit::AttackRating(Engine {}, static_cast<Unit*>(nullptr), &unit) == 0);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
