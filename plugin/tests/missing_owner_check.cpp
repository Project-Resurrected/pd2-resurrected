// A missile whose owner left the game never reaches D2R's functions that need one (#4063), with the engine calls replaced
// by host probes. Each probe fails the check when it runs without an owner, as the game's assertion does.
#include "../core-rules/missile/missing_owner.cpp"

#include <array>
#include <cstdlib>

namespace {
std::array<uint8_t, 0x400> gameBytes {}, missileBytes {}, ownerBytes {}, hitBytes {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* missile = reinterpret_cast<Unit*>(missileBytes.data());
Unit* target = reinterpret_cast<Unit*>(hitBytes.data());
Unit* owner = nullptr;
int calls = 0, runsOut = 0;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
auto StockDo(Game*, Unit*) noexcept -> int64_t {
	Check(owner != nullptr, "srvdo 39 runs only for an Abyss with an owner");
	++calls;
	return 7;
}
auto StockHit(Game*, Unit*, Unit*) noexcept -> int32_t {
	Check(owner != nullptr, "the srvhit runs only for a missile with an owner");
	++calls;
	return 3;
}
auto RunOut(Game*, Unit*) noexcept -> int64_t { ++runsOut; return 5; }
}  // namespace

int main() {
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::MissileSrvDoDefault, RunOut);
	g_abyss = StockDo;
	for (MissileSrvHitFn& hit : g_hits) {
		hit = StockHit;
	}

	owner = reinterpret_cast<Unit*>(ownerBytes.data());
	Check(SrvDoAbyss(game, missile) == 7 && calls == 1 && runsOut == 0, "with a caster the Abyss is D2R's");
	for (const MissileSrvHitFn guard : Guards) {
		Check(guard(game, missile, target) == 3, "with an owner the hit is D2R's");
	}
	Check(calls == 1 + static_cast<int>(std::size(Hits)), "every hit ran once");

	owner = nullptr;
	Check(SrvDoAbyss(game, missile) == 5 && runsOut == 1, "without a caster the Abyss only runs out");
	for (const MissileSrvHitFn guard : Guards) {
		Check(guard(game, missile, target) == 1 && guard(game, missile, nullptr) == 1, "without an owner the missile just ends");
	}
	Check(calls == 1 + static_cast<int>(std::size(Hits)), "and no stock function ran");
	return 0;
}
