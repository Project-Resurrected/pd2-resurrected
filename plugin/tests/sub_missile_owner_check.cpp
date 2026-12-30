// A missile whose owner left the game starts no sub-missiles, with the engine calls replaced by host probes. The probe for
// srvhit 4 fails the check when it runs without an owner, as the game's assertion does.
#include "../core-rules/missile/return_missiles.cpp"
#include "../core-rules/missile/sub_missiles.cpp"

#include <array>
#include <cstdlib>

namespace {
std::array<uint8_t, 0x400> gameBytes {}, missileBytes {}, ownerBytes {}, hitBytes {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* missile = reinterpret_cast<Unit*>(missileBytes.data());
Unit* target = reinterpret_cast<Unit*>(hitBytes.data());
Unit* owner = nullptr;
int calls = 0;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
auto Stock(Game*, Unit*, Unit*) noexcept -> int32_t {
	Check(owner != nullptr, "srvhit 4 runs only for a missile with an owner");
	++calls;
	return 3;
}
}  // namespace

namespace missiles {
auto CltMissileRecord(Unit*) noexcept -> const uint8_t* { return nullptr; }
auto MissileInt(const sigscan::Entry&, Unit*) noexcept -> int32_t { return 0; }
}  // namespace missiles

int main() {
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::SrvHitSubMissiles, Stock);
	const uint32_t before = g_returnSpawns.load();

	owner = reinterpret_cast<Unit*>(ownerBytes.data());
	Check(HitSubMissiles(game, missile, target) == 3 && calls == 1, "with an owner it is D2R's");
	Check(SrvHitSpawnReturn(game, missile, nullptr) == 3 && calls == 2 && g_returnSpawns.load() == before + 1,
	      "and a thrown weapon starts its return");
	owner = nullptr;
	Check(HitSubMissiles(game, missile, target) == 1 && calls == 2, "without one the missile just ends");
	Check(SrvHitSpawnReturn(game, missile, nullptr) == 1 && calls == 2 && g_returnSpawns.load() == before + 1,
	      "and a weapon whose thrower left starts no return");
	return 0;
}
