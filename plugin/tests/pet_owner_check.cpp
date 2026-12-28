// Which monsters are a player's (common/kill_owner.h OwnedByPlayer, #3731): open wounds deal those a quarter.
#include "kill_owner.h"

#include <array>
#include <cstdio>
#include <cstring>

namespace {
using d2r::Game;
using d2r::Unit;
using namespace d2r::rva;

struct Fake {
	std::array<uint8_t, 0x200> unit {}, data {}, ai {};
	Unit* flagged = nullptr;  // the owner a unit's own fields name, when flag-ex 0x400 vouches for them
	auto Get() -> Unit* { return reinterpret_cast<Unit*>(unit.data()); }
};
Fake player, merc, skeleton, minion, valkyrie, wild, fallen;
Fake* const all[] = {&player, &merc, &skeleton, &minion, &valkyrie, &wild, &fallen};
std::array<uint8_t, 16> gameBytes {};
int fail = 0;

template <class T> void Put(std::array<uint8_t, 0x200>& at, int offset, T value) { std::memcpy(at.data() + offset, &value, sizeof(value)); }

void Make(Fake& f, int32_t type, uint32_t id) {
	Put(f.unit, UnitType, type);
	Put(f.unit, UnitIdField, id);
	if (type != 1) return;
	Put(f.unit, UnitData, f.data.data());
	Put(f.data, 0x30, f.ai.data());
	Put(f.ai, 0x60, gameBytes.data());
	Put(f.ai, 0x68, UINT32_MAX);  // no owner, as D2R makes the block (0x4a4f96)
	Put(f.ai, 0x6c, int32_t {1});
}
void Link(Fake& pet, const Fake& owner) {  // D2R's 0x4a5800
	Put(pet.ai, 0x68, d2r::At<uint32_t>(owner.unit.data(), UnitIdField));
	Put(pet.ai, 0x6c, d2r::At<int32_t>(owner.unit.data(), UnitType));
}

auto Find(Game*, int32_t type, uint32_t id) noexcept -> Unit* {
	for (Fake* f : all) {
		if (d2r::At<int32_t>(f->Get(), UnitType) == type && d2r::At<uint32_t>(f->Get(), UnitIdField) == id) return f->Get();
	}
	return nullptr;
}
auto Flagged(Game*, Unit* unit) noexcept -> Unit* {
	for (Fake* f : all) {
		if (f->Get() == unit) return f->flagged;
	}
	return nullptr;
}
void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	fail += ok ? 0 : 1;
}
}  // namespace

int main() {
	d2r::sig::FindUnit.address = reinterpret_cast<uint64_t>(&Find);
	d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&Flagged);
	d2r::sig::FindUnit.state = d2r::sig::MissileOwner.state = sigscan::State::Ok;
	auto* game = reinterpret_cast<Game*>(gameBytes.data());
	Make(player, 0, 1);
	Make(merc, 1, 10);
	Make(skeleton, 1, 11);
	Make(minion, 1, 12);
	Make(valkyrie, 1, 13);
	Make(wild, 1, 14);
	Make(fallen, 1, 15);
	Link(merc, player);
	Link(skeleton, player);
	Link(minion, skeleton);
	Link(fallen, wild);
	valkyrie.flagged = player.Get();

	using pd2::lan::OwnedByPlayer;
	Check(d2r::At<uint32_t>(skeleton.Get(), UnitOwnerId) == 0, "a summon's own owner fields are empty, as D2R leaves them");
	Check(OwnedByPlayer(game, skeleton.Get()), "a summon is its player's");
	Check(OwnedByPlayer(game, merc.Get()), "so is a mercenary");
	Check(OwnedByPlayer(game, minion.Get()), "and a summon's own minion");
	Check(OwnedByPlayer(game, valkyrie.Get()), "and a pet whose own fields name the player");
	Check(!OwnedByPlayer(game, wild.Get()), "a monster without an owner is nobody's");
	Check(!OwnedByPlayer(game, fallen.Get()), "nor is a monster's minion a player's");
	Check(!OwnedByPlayer(game, player.Get()), "a player is not a pet");
	Check(!OwnedByPlayer(game, nullptr), "no unit");
	std::printf("%s\n", fail ? "FAILED" : "ALL PASS");
	return fail ? 1 : 0;
}
