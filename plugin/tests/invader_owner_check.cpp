// Exercise the real invader resolver against separate AI and flag-gated owner records (#3181).
#include "maps/invaders.h"
#include "quantity_drops.h"
#include "host_game.h"
#include "sig.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using d2r::Game;
using d2r::Unit;
using D2RL::Lifecycle::UnitType;

struct Ai {
	uint8_t pad[0x60] {};
	Game* game;
	uint32_t id;
	int32_t type;
};
struct MonsterData {
	uint8_t pad[0x30] {};
	Ai* ai;
};
struct Fake {
	int32_t type;
	uint32_t row = 0;
	uint32_t id;
	uint32_t mode = 0;
	MonsterData* data = nullptr;
	uint8_t pad[0xe8 - 0x18] {};
	int32_t ownerType = -1;
	uint32_t ownerId = UINT32_MAX;
	uint32_t flagsEx = 0;  // probe input only, not a unit offset
	uint8_t tail[d2r::rva::UnitMainFlags - 0xf4] {};
	uint32_t flags = 0;

	Fake(int32_t kind, uint32_t uid) : type(kind), id(uid) {}
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(this); }
};
static_assert(offsetof(Fake, flags) == d2r::rva::UnitMainFlags &&
              offsetof(Fake, type) == d2r::rva::UnitType && offsetof(Fake, id) == d2r::rva::UnitIdField &&
              offsetof(Fake, data) == d2r::rva::UnitData && offsetof(Fake, ownerType) == d2r::rva::UnitOwnerType &&
              offsetof(Fake, ownerId) == d2r::rva::UnitOwnerId);
Fake host {0, 1}, guest {0, 135}, wolf {1, 2}, bolt {3, 2}, invader {1, 99};
Fake* units[] = {&host, &guest, &wolf, &bolt};
Game* game = reinterpret_cast<Game*>(units);
int failures = 0;

auto Find(Game* current, int32_t type, uint32_t id) noexcept -> Unit* {
	for (auto* u : units) {
		if (current == game && u->type == type && u->id == id) {
			return u->unit();
		}
	}
	return nullptr;
}

// MissileOwner checks flag-ex 0x400 before using the handle. It never reads monster AI.
auto Owner(Game* current, Unit* unit) noexcept -> Unit* {
	const auto* u = reinterpret_cast<Fake*>(unit);
	return (u->flagsEx & 0x400) ? Find(current, u->ownerType, u->ownerId) : nullptr;
}

Unit* statSource = nullptr;
int rolls = 0;

auto Stat(Unit* unit, int32_t stat, int32_t layer) noexcept -> int32_t {
	if (stat != d2r::rva::StatItemQuantity || layer != 0) ++failures;
	statSource = unit;
	return unit == guest.unit() ? 100 : 0;
}

void Drop(Game* current, Unit* victim, int32_t, void* request) noexcept {
	if (current != game || victim != invader.unit() || d2r::At<Unit*>(request, 2 * sizeof(void*)) != guest.unit()) {
		++failures;
	}
	++rolls;
}

void Check(UnitType type, uint32_t id, Fake& expected, const char* name) {
	D2RL::Lifecycle::MonsterDeathEvent event {};
	event.monster.type = UnitType::Monster;
	event.monster.classId = 1200;
	event.monster.id = invader.id;
	event.killer.type = type;
	event.killer.id = id;
	auto* actual = InvaderDropSource(game, invader.unit(), event);
	if (actual != expected.unit()) {
		std::printf("FAIL %s victim %u expected %d/%u got %d/%u\n", name, invader.id, expected.type, expected.id,
		            actual ? d2r::At<int32_t>(actual, d2r::rva::UnitType) : -1,
		            actual ? d2r::At<uint32_t>(actual, d2r::rva::UnitIdField) : UINT32_MAX);
		++failures;
	}
	if (d2r::sig::MissileOwner.state != sigscan::State::Ok) return;
	uint32_t seed[2] {1, 2};
	const DeathContext death {game, invader.unit(), &event, 2, seed};
	for (bool excluded : {false, true}) {
		invader.flags = excluded ? d2r::rva::UnitNoTreasure : 0;
		// Unlike invaders, both extra loot paths skip a kill with no player.
		auto* source = !excluded && expected.type == 0 ? expected.unit() : nullptr;
		statSource = nullptr;
		rolls = 0;
		QuantityDrops(death);
		if (KillerPlayer(death) != source || statSource != source || rolls != (source == guest.unit() ? 1 : 0)) {
			std::printf("FAIL extra loot %s excluded=%d\n", name, excluded);
			++failures;
		}
	}
	invader.flags = 0;
}

// An event's game id finds the game only while that game still holds the id (#3588).
void GameLookup() {
	alignas(8) static uint8_t live[0x10] {};
	const uint16_t held = 7;
	std::memcpy(live + d2r::rva::GameIdField, &held, sizeof(held));
	const auto check = [](const char* label, bool ok) {
		if (ok) return;
		std::printf("FAIL game lookup %s\n", label);
		++failures;
	};
	check("unresolved entries", d2r::HostGameById(7).game == nullptr);
	d2r::sig::GameKey.address = reinterpret_cast<uint64_t>(
		+[](uint16_t id) noexcept -> uint64_t { return id == 7 || id == 8 ? 99 : 0; });
	d2r::sig::GameById.address = reinterpret_cast<uint64_t>(
		+[](uint64_t key) noexcept -> Game* { return key == 99 ? reinterpret_cast<Game*>(live) : nullptr; });
	d2r::sig::GameKey.state = d2r::sig::GameById.state = sigscan::State::Ok;
	const auto found = d2r::HostGameById(7);
	check("live", found.game == reinterpret_cast<Game*>(live) && found.id == 7 && found.key == 99);
	check("empty slot", d2r::HostGameById(9).game == nullptr);
	check("another game's id", d2r::HostGameById(8).game == nullptr);
	check("scan", d2r::FindHostGame().id == 7);
}
}  // namespace

int main() {
	GameLookup();
	d2r::sig::FindUnit.address = reinterpret_cast<uint64_t>(&Find);
	d2r::sig::FindUnit.state = sigscan::State::Ok;
	Check(UnitType::Player, guest.id, guest, "direct without owner service");
	Check(UnitType::Missile, bolt.id, invader, "missing owner service");
	d2r::sig::UnitStat.address = reinterpret_cast<uint64_t>(&Stat);
	d2r::sig::MonsterTcDrop.address = reinterpret_cast<uint64_t>(&Drop);
	d2r::sig::UnitStat.state = d2r::sig::MonsterTcDrop.state = sigscan::State::Ok;
	d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&Owner);
	d2r::sig::MissileOwner.state = sigscan::State::Ok;

	// LAN victims 99 and 103, guest Druid 135. The wolf ID and missing native handle are modeled.
	Ai ai {{}, game, guest.id, 0};
	MonsterData data {{}, &ai};
	wolf.data = &data;
	// #3336: the old native-only lookup lost this kill despite a valid AI owner.
	if (Owner(game, wolf.unit()) != nullptr) ++failures;
	for (uint32_t victim : {99U, 103U}) {
		invader.id = victim;
		Check(UnitType::Monster, wolf.id, guest, "Dire Wolf without native handle");
	}
	bolt.ownerType = 1;
	bolt.ownerId = wolf.id;
	Check(UnitType::Missile, bolt.id, invader, "unflagged missile with stale fields");
	bolt.flagsEx = 0x400;
	Check(UnitType::Missile, bolt.id, guest, "missile to AI-owned wolf");
	wolf.ownerType = 0;
	wolf.ownerId = host.id;
	wolf.flagsEx = 0x400;
	Check(UnitType::Monster, wolf.id, guest, "AI owner precedes generic handle");
	wolf.flagsEx = 0;
	ai.game = reinterpret_cast<Game*>(&host);
	Check(UnitType::Monster, wolf.id, invader, "different game");
	ai.game = game;
	ai.id = 108;
	Check(UnitType::Monster, wolf.id, invader, "departed AI owner");
	ai.id = D2RL::Lifecycle::InvalidUnitId;
	Check(UnitType::Monster, wolf.id, invader, "invalid AI owner");
	ai.type = 3;
	ai.id = bolt.id;
	Check(UnitType::Monster, wolf.id, invader, "unsupported AI owner type");
	ai.type = 1;
	ai.id = wolf.id;
	Check(UnitType::Monster, wolf.id, invader, "AI cycle");
	data.ai = nullptr;
	Check(UnitType::Monster, wolf.id, invader, "no AI and unflagged native handle");
	wolf.data = nullptr;
	wolf.flagsEx = 0x400;
	Check(UnitType::Monster, wolf.id, host, "native-only pet");
	for (auto* player : {&guest, &host}) {
		Check(UnitType::Player, player->id, *player, "direct");
		bolt.ownerType = 0;
		bolt.ownerId = player->id;
		Check(UnitType::Missile, bolt.id, *player, "missile");
	}
	Check(UnitType::Player, 108, invader, "departed player");
	Check(UnitType::Invalid, D2RL::Lifecycle::InvalidUnitId, invader, "debug kill");
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
