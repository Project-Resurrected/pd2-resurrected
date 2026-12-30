// Entering an uber area kills the mercenary but keeps it on the player's pet list (#3927): the save writes the mercenary
// and its gear, and the NPCs offer to revive it, only from that list.
#include "../core-events/uber_entry.cpp"

#include <cstdio>

// The rest of core-events, which the pet rule does not reach
std::atomic<uint32_t> g_openFailed {0};
auto OpenCounter(Game*, uint32_t) noexcept -> int32_t* { return nullptr; }
auto PlayerLevelId(Unit*) noexcept -> int32_t { return 0; }
auto OpenPortalAt(Game*, void*, int32_t, int32_t, int32_t, int32_t) noexcept -> Unit* { return nullptr; }
auto MarkBossAlone(Unit*) noexcept -> void {}
auto ArenaSpotAt(int32_t, const char*, placements::Spot*) noexcept -> bool { return false; }
auto LevelRoomAt(Game*, void*, int32_t, int32_t, int32_t) noexcept -> void* { return nullptr; }
auto RathmaArenaPortal(Game*, Unit*, int32_t) noexcept -> bool { return false; }
auto RathmaMoveReentry(Game*, Unit*, int32_t, int32_t) noexcept -> void {}
auto RathmaReentry(Game*, int32_t&, int32_t[2]) noexcept -> bool { return false; }
auto RathmaPlaceAt(Game*, Unit*, const int32_t[2]) noexcept -> void {}
auto native_dungeon::KeepsRoom(Unit*, void*) noexcept -> bool { return false; }

namespace {

constexpr int32_t Skeleton = 4;  // a summon's pet type
struct Pet {
	int32_t id;
	bool dead, listed;
};
struct List {  // D2R's pet type entry: head, count
	void* head;
	int32_t count, max;
	Pet pet;
};
List g_lists[PetTypes] {};
uint8_t* g_tables[d2r::rva::PlayerPets / 8 + 1] {};
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

auto PlayerData(Unit*) noexcept -> uint8_t* { return reinterpret_cast<uint8_t*>(g_tables); }
auto Entry(uint32_t, void*, int32_t type) noexcept -> uint8_t* { return reinterpret_cast<uint8_t*>(&g_lists[type]); }
auto First(Game*, Unit*, int32_t type, int32_t) noexcept -> Unit* {
	return g_lists[type].pet.listed ? reinterpret_cast<Unit*>(&g_lists[type].pet) : nullptr;
}
auto Id(Unit* pet, const char*, int32_t) noexcept -> int32_t { return reinterpret_cast<Pet*>(pet)->id; }
// D2R 0x4ffd30: off the list, then killed
void Remove(Game*, Unit*, int32_t id, int32_t kill) noexcept {
	for (List& list : g_lists) {
		if (list.pet.listed && list.pet.id == id) {
			list.pet.listed = false;
			list.pet.dead = list.pet.dead || kill != 0;
			--list.count;
		}
	}
}
// D2R 0x501120: with `keep` a living pet dies and stays listed; a dead one is left alone
void KillOfType(Game*, Unit*, const uint8_t* entry, int32_t hireling, int32_t keep) noexcept {
	auto& list = *reinterpret_cast<List*>(const_cast<uint8_t*>(entry));
	list.pet.dead = true;
	if (hireling == 0 || keep == 0) {
		list.pet.listed = false;
		--list.count;
	}
}

template <class Fn>
void Use(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

void Give(int32_t type, int32_t id, bool dead) { g_lists[type] = {nullptr, 1, 1, {id, dead, true}}; }

}  // namespace

int main() {
	Use(d2r::sig::UnitPlayerData, &PlayerData);
	Use(d2r::sig::PetEntry, &Entry);
	Use(d2r::sig::FirstPet, &First);
	Use(d2r::sig::UnitId, &Id);
	Use(d2r::sig::RemovePet, &Remove);
	Use(d2r::sig::KillPetsOfType, &KillOfType);
	static uint8_t game[0x2000] {}, player[0x200] {}, pets[8] {};
	g_tables[d2r::rva::PlayerPets / 8] = pets;
	auto* gamePtr = reinterpret_cast<Game*>(game);
	auto* playerPtr = reinterpret_cast<Unit*>(player);

	Give(HirelingPetType, 70, false);
	Give(Skeleton, 40, false);
	Give(KeptPetType, 30, false);
	RemovePets(gamePtr, playerPtr);
	const Pet& mercenary = g_lists[HirelingPetType].pet;
	Check(mercenary.dead, "the mercenary dies on entry");
	Check(mercenary.listed && g_lists[HirelingPetType].count == 1, "it stays the player's, so its gear is saved and it can be revived");
	Check(g_lists[Skeleton].pet.dead && !g_lists[Skeleton].pet.listed, "a summon is killed and removed");
	Check(!g_lists[KeptPetType].pet.dead && g_lists[KeptPetType].pet.listed, "the Iron Golem goes along");

	Give(HirelingPetType, 71, true);
	RemovePets(gamePtr, playerPtr);
	Check(mercenary.dead && mercenary.listed, "a mercenary that was dead already can still be revived");
	return g_failures;
}
