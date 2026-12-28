// Sigil: Death's threshold is its caster's, whoever hits (#3992), with the engine calls replaced by host probes.
#include "../core-rules/skill/sigil_death.cpp"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace pd2r::skills;
struct Probe {
	std::array<uint8_t, 0x400> bytes {};
	int32_t points = 0;  // hard points in Sigil: Death
	Probe(int32_t type, uint32_t id, int32_t hardPoints = 0) noexcept : points(hardPoints) {
		std::memcpy(bytes.data() + d2r::rva::UnitType, &type, sizeof(type));
		std::memcpy(bytes.data() + d2r::rva::UnitIdField, &id, sizeof(id));
	}
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(bytes.data()); }
};
// Two Warlocks (20 points and 1 point), another player, and the units that can land a hit. An object and a missile cannot.
Probe warlock {0, 1, 20}, second {0, 2, 1}, partyMember {0, 3}, mercenary {1, 4}, pet {1, 5}, object {2, 6};
Probe sigil {3, 7}, monsterCaster {1, 8, 5}, victim {1, 9};
Probe* const all[] = {&warlock, &second, &partyMember, &mercenary, &pet, &object, &sigil, &monsterCaster, &victim};

std::array<uint8_t, 0x400> gameBytes {};
struct Damage { uint32_t hit; uint16_t flags; } damage {};
bool casterThere = true;
SigilEventOwner owner {0, 1};  // the state's event names the Warlock, as D2R's 0x55ab52 writes it
// What D2R's function saw and did.
int32_t threshold = 0, kills = 0;
bool passed = false;
Unit* killer = nullptr;
constexpr int32_t DamagedInMelee = 1, DamagedByMissile = 2, Install = 14;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
int failed = 0;
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	failed += ok ? 0 : 1;
}
void OwnedBy(Probe& unit) {
	owner = {At<int32_t>(unit.unit(), d2r::rva::UnitType), At<uint32_t>(unit.unit(), d2r::rva::UnitIdField)};
}
auto Find(Game*, int32_t type, uint32_t id) noexcept -> Unit* {
	for (Probe* probe : all) {
		if (At<int32_t>(probe->unit(), d2r::rva::UnitType) == type && At<uint32_t>(probe->unit(), d2r::rva::UnitIdField) == id) {
			return probe == &warlock && !casterThere ? nullptr : probe->unit();
		}
	}
	return nullptr;
}
// D2R's 0x51f7b0 on a normal monster at 10% life: the attacker's type, calc1 `5+blvl*2/5` with the attacker's hard points, then the
// hit's flag, or with no damage a killing hit of its own from the attacker.
auto Slay(Game*, int32_t event, Unit* unit, Unit* attacker, void* hit, int32_t skill, int32_t level, int32_t flag,
          const SigilEventOwner* by) noexcept -> int32_t {
	passed = event != 0 && unit == victim.unit() && skill == 400 && level == 25 && flag == 3 && by == &owner;
	const int32_t type = attacker != nullptr ? At<int32_t>(attacker, d2r::rva::UnitType) : -1;
	if (unit == nullptr || (type != 0 && type != 1)) {
		return 0;
	}
	for (Probe* probe : all) {
		if (probe->unit() == attacker) {
			threshold = 5 + probe->points * 2 / 5;
		}
	}
	if (threshold < 10) {
		return 1;
	}
	if (hit != nullptr) {
		static_cast<Damage*>(hit)->flags |= 0x400;
	} else {
		killer = attacker;
		++kills;
	}
	return 1;
}
auto Run(Unit* attacker, int32_t event, bool hit = true) noexcept -> int32_t {
	threshold = kills = 0;
	killer = nullptr;
	damage = {};
	return SigilDeathSlay(reinterpret_cast<Game*>(gameBytes.data()), event, victim.unit(), attacker, hit ? &damage : nullptr, 400, 25, 3, &owner);
}
auto Slain(Probe& attacker, int32_t event = DamagedInMelee) noexcept -> bool {
	return Run(attacker.unit(), event) == 1 && threshold == 13 && damage.flags == 0x400 && kills == 0 && passed;
}
// The hit counts as many points as make this threshold; the monster, at 10% life, lives.
auto Lives(Probe& attacker, int32_t percent) noexcept -> bool {
	return Run(attacker.unit(), DamagedInMelee) == 1 && threshold == percent && damage.flags == 0 && kills == 0;
}
}  // namespace

int main() {
	Bind(d2r::sig::FindUnit, Find);
	g_sigilSlay = Slay;

	Check(Slain(warlock), "the Warlock's own hit slays at 13%, and the event's other values pass through");
	Check(Slain(pet) && Slain(pet, DamagedByMissile), "a pet's hit slays at the Warlock's 13%, in melee and by missile");
	Check(Slain(mercenary), "a mercenary's hit too");
	Check(Slain(partyMember), "a party member's hit too");
	Check(Slain(second), "another Warlock's hit counts the caster's 20 points, not its own 1");

	Check(Run(object.unit(), DamagedInMelee) == 0 && damage.flags == 0, "a hit D2R refuses (an object's) stays refused");
	Check(Run(sigil.unit(), DamagedByMissile) == 0 && damage.flags == 0, "and so does a bare missile's");
	Check(Run(nullptr, DamagedInMelee) == 0 && damage.flags == 0, "and a hit with no attacker");

	Check(Run(warlock.unit(), Install, false) == 1 && kills == 1 && killer == warlock.unit(), "install slays for the caster D2R hands it");
	Check(Run(sigil.unit(), Install, false) == 0 && kills == 0, "install from a unit D2R refuses does nothing");
	Check(Run(partyMember.unit(), Install, false) == 1 && threshold == 5 && kills == 0, "without damage the attacker keeps its own points");
	monsterCaster.points = 20;
	Check(Run(monsterCaster.unit(), DamagedInMelee, false) == 1 && kills == 1 && killer == monsterCaster.unit(), "and its own kill");
	monsterCaster.points = 5;

	OwnedBy(second);
	Check(Lives(pet, 5) && Lives(warlock, 5), "a second Warlock's sigil counts that Warlock's 1 point, for every hit");
	OwnedBy(monsterCaster);
	Check(Lives(pet, 7), "a state put on by a monster counts that monster's points");
	OwnedBy(object);
	Check(Lives(pet, 5) && Slain(warlock), "a state owned by a unit D2R would refuse leaves D2R's own rule");
	OwnedBy(warlock);
	casterThere = false;
	Check(Lives(pet, 5), "and so does a Warlock who left");
	return failed == 0 ? 0 : 1;
}
