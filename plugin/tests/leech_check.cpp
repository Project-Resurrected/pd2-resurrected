// What life and mana steal is left of a hit (#2009), and that Eldritch Blast keeps its own (#4103), with D2R's hit events
// and leech replaced by host probes.
#include "../core-rules/skill/leech.cpp"

#include <array>

namespace {
std::array<uint8_t, 0x200> block {};
std::array<uint8_t, 8> units {};  // only addresses are compared
Unit* const attacker = reinterpret_cast<Unit*>(&units[0]);
Unit* const victim = reinterpret_cast<Unit*>(&units[1]);
uint32_t lifeSeen = 0, manaSeen = 0;
int failed = 0;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	failed += ok ? 0 : 1;
}
void StockLeech(Game*, Unit*, Unit*, uint8_t* damage) noexcept {
	lifeSeen = Field(damage, d2r::rva::DamageLifeLeech);
	manaSeen = Field(damage, d2r::rva::DamageManaLeech);
}
// D2R's 0x44ce80 calls its leech once, with the block it was given
void StockHitEvents(Game* game, Unit* unit, Unit* target, int32_t, void* damage) noexcept {
	Leech(game, unit, target, static_cast<uint8_t*>(damage));
}
auto Steals(int32_t missile, uint32_t hitFlags, uint32_t life, uint32_t mana, uint32_t lifeLeft, uint32_t manaLeft) noexcept -> bool {
	block = {};
	Field(block.data(), 0) = hitFlags;
	Field(block.data(), d2r::rva::DamageLifeLeech) = life;
	Field(block.data(), d2r::rva::DamageManaLeech) = mana;
	HitEvents(nullptr, attacker, victim, missile, block.data());
	return lifeSeen == lifeLeft && manaSeen == manaLeft;
}
}  // namespace

auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

int main() {
	g_hitEvents = StockHitEvents;
	g_leech = StockLeech;
	constexpr int32_t Melee = 0, Area = 1;
	// 0x523690 ors 0x20 to the row's HitFlags 64, and its nova calls the hit events as an area hit (0x523c9a)
	Check(Steals(Area, 64 | 0x20, 5, 5, 5, 5), "Eldritch Blast's nova steals the 5% of its tooltip");
	Check(Steals(Area, 0x20, 12, 7, 6, 3), "another area or missile hit steals half, rounded down");
	Check(Steals(Area, 0, 12, 7, 6, 3), "also with no hit flags");
	Check(Steals(Melee, 0, 12, 7, 12, 7), "a melee hit steals in full");
	LeapAttackLeech(attacker, victim);
	Check(Steals(Melee, 0, 12, 7, 4, 7), "a Leap Attack landing steals a third of the life");
	return failed == 0 ? 0 : 1;
}
