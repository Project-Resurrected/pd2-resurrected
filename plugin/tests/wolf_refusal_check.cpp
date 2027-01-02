// A refused Spirit Wolf or Fenris start has the Druid say "I can't" (#4079), by D2R's message id and, as in PD2, to every client
// that gets the Druid (no target).
#include "../core-rules/skill/wolves.cpp"

#include <array>
#include <cstdlib>

namespace {
using namespace d2r::rva;
constexpr int32_t Impossible = 0x14;  // D2R's client table (0x106b70): `druid_impossible_1`; 0x13 has no player's line
alignas(8) std::array<uint8_t, 0x400> gameBytes {}, druidBytes {}, playerData {}, skillRow {}, pet {};
Unit* const druid = reinterpret_cast<Unit*>(druidBytes.data());
int32_t petMax = 0;
int said = 0, other = 0;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn* fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Start() noexcept -> int64_t {
	said = other = 0;
	return SrvStWolves(reinterpret_cast<Game*>(gameBytes.data()), druid, 227, 20);
}
}  // namespace

int main() {
	static std::array<uint8_t, 0x40> entry {};
	Bind(d2r::sig::UnitPlayerData, +[](Unit*) noexcept -> uint8_t* { return playerData.data(); });
	Bind(d2r::sig::PetEntry, +[](uint32_t, void*, int32_t) noexcept -> uint8_t* { return entry.data(); });
	Bind(d2r::sig::FirstPet, +[](Game*, Unit*, int32_t, int32_t) noexcept -> Unit* { return reinterpret_cast<Unit*>(pet.data()); });
	Bind(d2r::sig::UnitId, +[](Unit*, const char*, int32_t) noexcept -> int32_t { return 5; });
	Bind(d2r::sig::RemovePet, +[](Game*, Unit*, int32_t, int32_t) noexcept {
		Put(entry.data(), PetHead, static_cast<void*>(nullptr));
		Put(entry.data(), PetCount, int32_t {0});
	});
	Bind(d2r::sig::ClientMessage, +[](Unit* unit, int32_t message, Unit* to) noexcept { ++(message == Impossible && unit == druid && to == nullptr ? said : other); });
	d2r::api.getSkillRecord = [](uint32_t, int32_t) noexcept -> uint8_t* { return skillRow.data(); };
	d2r::api.evalSkillCalc = [](uint32_t, Unit*, int32_t, int32_t, int32_t) noexcept -> int32_t { return petMax; };
	Put(playerData.data(), PlayerPets, static_cast<void*>(playerData.data()));
	Put(skillRow.data(), SkPetType, int8_t {PetSpiritWolf});

	Put(entry.data(), PetMax, int32_t {6});
	Check(Start() == 0 && said == 1 && other == 0, "no wolves allowed (Denmother): refused, \"I can't\" once");
	Put(entry.data(), PetHead, static_cast<void*>(pet.data()));
	Put(entry.data(), PetCount, int32_t {1});
	Check(Start() == 0 && said == 1 && other == 0, "the last wolf goes, then the same");
	petMax = 6;
	Check(Start() == 1 && said == 0 && other == 0, "a start that goes is silent");
}
