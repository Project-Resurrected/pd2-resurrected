// A throwing potion whose thrower left the game bursts without new missiles (#4063), with the engine calls replaced by host
// probes. createMissile fails the check when it gets no owner, as the game's assertion does.
#include "../core-rules/missile/potions.cpp"

#include <array>
#include <cstdlib>
#include <cstring>

// Defined in client_hits.cpp and fragments.cpp.
namespace missiles {
auto CltMissileRecord(Unit*) noexcept -> const uint8_t* { return nullptr; }
auto MissileInt(const sigscan::Entry&, Unit*) noexcept -> int32_t { return 1; }
}  // namespace missiles

namespace {
constexpr int16_t Burst = 7;
std::array<uint8_t, 0x400> gameBytes {}, missileBytes {}, ownerBytes {}, rowBytes {}, pathBytes {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* missile = reinterpret_cast<Unit*>(missileBytes.data());
Unit* owner = nullptr;
int made = 0;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
template <typename T> void Put(uint8_t* at, int offset, T value) { std::memcpy(at + offset, &value, sizeof(value)); }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
auto Row(uint32_t, int32_t id) noexcept -> const uint8_t* { return id == 0 || id == Burst ? rowBytes.data() : nullptr; }
auto Count(uint32_t) noexcept -> int32_t { return 8; }
auto Create(Game*, d2r::MissileParams* params) noexcept -> Unit* {
	Check(params->owner != nullptr, "createMissile never runs without an owner");
	++made;
	return missile;
}
}  // namespace

int main() {
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::MissileRecord, Row);
	d2r::api.createMissile = Create;
	d2r::api.missileCount = Count;
	Put<int32_t>(missileBytes.data(), d2r::rva::UnitType, 3);
	Put<const uint8_t*>(missileBytes.data(), d2r::rva::UnitPath, pathBytes.data());
	Put<int16_t>(rowBytes.data(), d2r::rva::MsHitSubMissile1, Burst);
	Put<int16_t>(rowBytes.data(), MsHitSubMissile2, -1);

	owner = reinterpret_cast<Unit*>(ownerBytes.data());
	Check(SrvHitThrowPotion(game, missile, nullptr) == 1 && made == 1, "with a thrower the potion bursts");
	owner = nullptr;
	Check(SrvHitThrowPotion(game, missile, nullptr) == 1 && made == 1, "without one it just ends");
	return 0;
}
