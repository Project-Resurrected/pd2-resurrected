// Sigil: Death's threshold is its owner's, whoever hits (#3992), with the engine calls replaced by host probes.
#include "../core-rules/skill/sigil_death.cpp"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace pd2r::skills;
struct Probe {
	std::array<uint8_t, 0x400> bytes {};
	Probe(int32_t type, uint32_t id) noexcept {
		std::memcpy(bytes.data() + d2r::rva::UnitType, &type, sizeof(type));
		std::memcpy(bytes.data() + d2r::rva::UnitIdField, &id, sizeof(id));
	}
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(bytes.data()); }
};
Probe warlock {0, 1}, friendly {0, 2}, mercenary {1, 3}, demon {1, 4}, victim {1, 5}, sigil {3, 6};
std::array<uint8_t, 0x400> gameBytes {};
std::array<uint8_t, 0x40> list {};
bool marked = false, sigilThere = true;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
void ListOwner(int32_t type, uint32_t id) {
	std::memcpy(list.data() + 0x8, &type, sizeof(type));
	std::memcpy(list.data() + 0xc, &id, sizeof(id));
}
auto StateList(Unit* unit, int32_t state) noexcept -> void* {
	return marked && unit == victim.unit() && state == 194 ? list.data() : nullptr;
}
auto Find(Game*, int32_t type, uint32_t id) noexcept -> Unit* {
	return type == 3 && id == 6 && sigilThere ? sigil.unit() : type == 0 && id == 1 ? warlock.unit() : nullptr;
}
auto Owner(Game*, Unit* unit) noexcept -> Unit* { return unit == sigil.unit() ? warlock.unit() : nullptr; }
// D2R's 0x51f7b0: calc1, 5+blvl*2/5, with the skills of the attacker it is given. Only the Warlock has the skill, at 20.
auto Slay(Game*, int32_t event, Unit* unit, Unit* attacker, void* damage, int32_t skill, int32_t level) noexcept -> int32_t {
	Check(event == 7 && unit == victim.unit() && damage == &list && skill == 400 && level == 25, "the event's other values pass through");
	return 5 + (attacker == warlock.unit() ? 20 : 0) * 2 / 5;
}
auto Threshold(Probe& attacker) noexcept -> int32_t {
	return SigilDeathSlay(reinterpret_cast<Game*>(gameBytes.data()), 7, victim.unit(), attacker.unit(), &list, 400, 25);
}
}  // namespace

int main() {
	Bind(d2r::sig::UnitStateList, StateList);
	Bind(d2r::sig::FindUnit, Find);
	Bind(d2r::sig::MissileOwner, Owner);
	g_sigilSlay = Slay;
	marked = true;
	ListOwner(3, 6);  // the sigil's missile
	Check(Threshold(warlock) == 13, "the Warlock's own hit slays at 13%");
	Check(Threshold(demon) == 13 && Threshold(mercenary) == 13 && Threshold(friendly) == 13,
	      "and so do the hits of a demon, a mercenary and a party member");
	ListOwner(0, 1);
	Check(Threshold(demon) == 13, "a list that names the Warlock works too");
	ListOwner(3, 6);
	sigilThere = false;
	Check(Threshold(warlock) == 13 && Threshold(demon) == 5, "a sigil that is gone leaves D2R's own rule");
	marked = false;
	Check(Threshold(demon) == 5, "and so does a victim without the sigil's state");
}
