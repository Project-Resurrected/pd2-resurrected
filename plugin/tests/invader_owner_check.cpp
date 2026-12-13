// Exercise the server's death-time roll source with the engine lookups replaced by probes (#3181).
#include "maps/invaders.h"
#include "sig.h"

#include <cstdio>
#include <cstdlib>

namespace {
using d2r::Game;
using d2r::Unit;
using D2RL::Lifecycle::UnitType;

struct Fake {
	int32_t type;
	uint32_t id;
	Fake* owner = nullptr;
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(this); }
};
static_assert(d2r::rva::UnitType == 0);
Fake host {0, 1}, guest {0, 2}, pet {1, 2}, bolt {3, 2}, invader {1, 3};
Fake* units[] = {&host, &guest, &pet, &bolt};
Game* game = reinterpret_cast<Game*>(units);

auto Find(Game* current, int32_t type, uint32_t id) noexcept -> Unit* {
	for (auto* u : units) {
		if (current == game && u->type == type && u->id == id) {
			return u->unit();
		}
	}
	return nullptr;
}

auto Owner(Game* current, Unit* unit) noexcept -> Unit* {
	auto* owner = reinterpret_cast<Fake*>(unit)->owner;
	return current == game && owner != nullptr ? owner->unit() : nullptr;
}

void Check(UnitType type, uint32_t id, Fake& expected, const char* name) {
	D2RL::Lifecycle::MonsterDeathEvent event {};
	event.killer.type = type;
	event.killer.id = id;
	if (InvaderDropSource(game, invader.unit(), event) != expected.unit()) {
		std::printf("FAIL %s\n", name);
		std::exit(1);
	}
}
}  // namespace

int main() {
	d2r::sig::FindUnit.address = reinterpret_cast<uint64_t>(&Find);
	d2r::sig::FindUnit.state = sigscan::State::Ok;
	Check(UnitType::Player, 2, guest, "direct without owner service");
	Check(UnitType::Missile, 2, invader, "missing owner service");
	d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&Owner);
	d2r::sig::MissileOwner.state = sigscan::State::Ok;
	for (auto* player : {&guest, &host}) {
		pet.owner = bolt.owner = player;
		Check(UnitType::Player, player->id, *player, "direct");
		Check(UnitType::Monster, 2, *player, "pet");
		Check(UnitType::Missile, 2, *player, "missile");
		bolt.owner = &pet;
		Check(UnitType::Missile, 2, *player, "summon's missile");
	}
	pet.owner = &bolt;
	Check(UnitType::Missile, 2, invader, "cycle");
	pet.owner = nullptr;
	Check(UnitType::Monster, 2, invader, "ownerless");
	Check(UnitType::Player, 99, invader, "departed player");
	Check(UnitType::Invalid, D2RL::Lifecycle::InvalidUnitId, invader, "debug kill");
}
