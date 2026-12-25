// Host self-check of core-rules/skill/merc_class_tab_skills.cpp (#3612): the rule's answer, fed to D2RCore's skill bonus,
// gives PD2's (1.13c's) bonus for mercenaries and changes nothing for players or class gear.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "../core-rules/skill/merc_class_tab_skills.cpp"

#include <algorithm>

namespace {

constexpr uint64_t SkillBonus = 0x1000, GearCheck = 0x2000;  // the getter's callers
constexpr int32_t Amazon = 0, Barbarian = 4;

int g_failures = 0;
void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

int32_t g_equivalent = NoClass;  // hireling.txt EquivalentCharClass
auto StockGetter(d2r::Unit*) noexcept -> int32_t { return g_equivalent; }

struct Case {
	bool player;
	int32_t unitClass;   // a player's class, a hireling's EquivalentCharClass
	int32_t skillClass;
	int32_t points;      // the skill's own level
	int32_t all, cls, tab, single, element, granted;  // stats 127, 83, 188, 97, 126, 107
};

// D2RCore 1.4.0 +0x4c3680, from its class pick (+0x4c3720) on. `getter` answers its call at +0x4c373f.
template <typename Getter>
auto CoreBonus(const Case& c, Getter getter) -> int32_t {
	const int32_t owner = c.player ? c.unitClass : getter();
	int32_t bonus = c.all;
	if (owner < NoClass && owner == c.skillClass) {
		bonus += c.cls + c.tab + std::min(c.single, 3);
	} else {
		bonus += owner >= NoClass && c.points > 0 ? std::min(c.single, 3) : c.single;
	}
	return bonus + c.element + c.granted;
}

// 1.13c D2Common +0x4fcb0
auto Pd2Bonus(const Case& c) -> int32_t {
	int32_t bonus = c.all;
	if (c.player) {
		bonus += c.unitClass == c.skillClass ? c.cls + c.tab + std::min(c.single, 3) : c.single;
	} else {
		bonus += c.points > 0 ? std::min(c.single, 3) : c.single;
	}
	return bonus + c.element + c.granted;
}

auto Stock(const Case& c) -> int32_t {
	return CoreBonus(c, [&] { return c.unitClass; });
}

auto Ruled(const Case& c) -> int32_t {
	g_equivalent = c.unitClass;
	return CoreBonus(c, [] { return ClassFor(nullptr, SkillBonus); });
}

}  // namespace

int main() {
	g_hirelingClass = &StockGetter;
	g_bonusReturn = SkillBonus;

	const Case rogue {false, Amazon, Amazon, 5, 0, 2, 3, 0, 0, 0};
	const Case barbarian {false, Barbarian, Barbarian, 5, 0, 2, 2, 0, 0, 0};
	Check(Stock(rogue) == 5 && Stock(barbarian) == 4, "without the rule a hireling gains +class and +tab (the bug)");
	Check(Ruled(rogue) == 0 && Ruled(barbarian) == 0, "a hireling gains no +class and no +tab");
	Check(Ruled({false, Barbarian, Barbarian, 5, 1, 2, 2, 0, 0, 0}) == 1, "a hireling keeps +all skills");
	Check(Ruled({false, Amazon, Amazon, 5, 0, 2, 3, 0, 4, 0}) == 4, "a hireling keeps +element skills");
	Check(Ruled({false, Amazon, Amazon, 0, 0, 2, 3, 6, 0, 0}) == 6, "a hireling keeps an item-granted skill (97)");
	Check(Ruled({false, Amazon, Amazon, 5, 0, 2, 3, 0, 0, 7}) == 7, "a hireling keeps an item-granted skill (107)");
	Check(Ruled({true, Barbarian, Barbarian, 5, 1, 2, 3, 0, 0, 0}) == 6, "a player keeps +class and +tab");

	int differs = 0;
	for (const bool player : {false, true}) {
		for (int32_t unitClass = 0; unitClass <= (player ? 7 : NoClass); ++unitClass) {
			for (int32_t skillClass = -1; skillClass <= 7; ++skillClass) {
				for (const int32_t points : {0, 5}) {
					for (const int32_t single : {0, 2, 3, 6}) {
						const Case c {player, unitClass, skillClass, points, 1, 10, 100, single, 1000, 10000};
						differs += Ruled(c) == Pd2Bonus(c) ? 0 : 1;
					}
				}
			}
		}
	}
	Check(differs == 0, "every unit and skill class matches PD2's bonus");

	g_equivalent = Amazon;
	Check(ClassFor(nullptr, GearCheck) == Amazon, "class gear still sees the Act 1 Rogue as an Amazon");
	g_equivalent = Barbarian;
	Check(ClassFor(nullptr, GearCheck) == Barbarian, "class gear still sees the Act 5 mercenary as a Barbarian");
	Check(HirelingClassHook(nullptr) == Barbarian, "the hook passes any other caller to D2R");
	return g_failures == 0 ? 0 : 1;
}
