// The uber bosses keep PD2's resistances (#3980): D2R's fixed modifiers for each class (3.4 0x494a60) run through the
// rule, onto a model of what the modifiers' handlers do to the resistances (0x38e430).
#include "../core-rules/skill/uber_boss_mods.cpp"

#include <array>
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace {

struct Resists {
	int32_t fire, lightning, cold, poison;
	auto operator==(const Resists&) const -> bool = default;
};
std::array<uint8_t, 0x400> gameBytes {}, monsterBytes {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* monster = reinterpret_cast<Unit*>(monsterBytes.data());
Resists resists {};
std::vector<int32_t> added;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}

// 0x4995e0 with the handlers of 8, 17, 18 and 23: no change once two resistances are at 100
void D2RAddMod(Game* g, Unit* unit, int32_t mod, int32_t first) noexcept {
	Check(g == game && unit == monster && first == 1, "D2R's function gets its own arguments");
	added.push_back(mod);
	const auto immunities = [] {
		return (resists.fire >= 100) + (resists.lightning >= 100) + (resists.cold >= 100) + (resists.poison >= 100);
	};
	if (immunities() >= 2) {
		return;
	}
	if (mod == 8) {
		for (int32_t* resist : {&resists.cold, &resists.fire, &resists.lightning}) {
			if (*resist < 100 && immunities() < 2) {
				*resist += 40;
			}
		}
	}
	(mod == 17 ? resists.lightning : mod == 18 ? resists.cold : resists.poison) += mod == 17 || mod == 18 || mod == 23 ? 75 : 0;
}

auto Spawn(int32_t classId, Resists own, std::initializer_list<int32_t> mods) -> Resists {
	*reinterpret_cast<int32_t*>(monsterBytes.data() + d2r::rva::UnitType) = d2r::rva::UnitMonster;
	*reinterpret_cast<int32_t*>(monsterBytes.data() + d2r::rva::UnitClassId) = classId;
	resists = own;
	added.clear();
	for (const int32_t mod : mods) {
		AddMod(game, monster, mod, 1);
	}
	return resists;
}

}  // namespace

int main() {
	g_addMod = D2RAddMod;
	constexpr Resists Prime {60, 60, 60, 60}, Lilith {90, 90, 90, 90}, Mini {90, 90, 90, 95};  // monstats, Hell

	Check(Spawn(704, Prime, {22, 30, 17, 8, 6}) == Prime, "Uber Mephisto keeps 60 to all four");
	Check(added == std::vector<int32_t> {22, 30, 6}, "and his aura and Extra Fast");
	Check(Spawn(705, Prime, {22, 8, 6}) == Prime, "Uber Diablo keeps 60 to all four");
	Check(added == std::vector<int32_t> {22, 6}, "and Extra Fast");
	Check(Spawn(709, Prime, {22, 18, 8, 6}) == Prime, "Uber Baal keeps 60 to all four");
	Check(added == std::vector<int32_t> {22, 6}, "and Extra Fast");
	Check(Spawn(706, Mini, {6, 18}) == Mini && Spawn(708, Mini, {6, 18}) == Mini, "Uber Izual and Uber Duriel are not immune to cold");
	Check(Spawn(707, Lilith, {23, 6, 29}) == Lilith, "Lilith is not immune to poison");
	Check(added == std::vector<int32_t> {6, 29}, "and keeps Extra Fast and Multishot");

	Check(Spawn(703, Prime, {8}) == Resists {100, 60, 100, 60} && Spawn(710, Prime, {17, 18, 23}) != Prime,
	      "other monsters still get every modifier");
}
