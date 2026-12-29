// Exploding Arrow's extra explosions are sent to the clients (#4021): the server makes them at the hit, and D2R's own
// unit assign skips a missile's owner, so the archer would not see them. Engine calls are host probes.
#include "../core-rules/missile/amazon.cpp"
#include "../core-rules/missile/sub_missiles.cpp"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
using namespace d2r::rva;
constexpr int32_t Damage = 60, Drawn = 61;  // srvmissile a (no picture) and b (fireexplosion3)
constexpr int32_t Count = 5, Depth = 10, Start = 2;
std::array<uint8_t, 0x400> gameBytes {}, arrowBytes {}, ownerBytes {}, targetBytes {}, ownerPath {}, targetPath {}, row {}, skillRow {};
std::array<uint8_t, 0x40> damageUnit {}, drawnUnit {};
Unit* owner = reinterpret_cast<Unit*>(ownerBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
Unit* thrower = owner;  // whom the arrow finds as its owner
int32_t explosions = Count;
bool full = false;  // the game has no room for another missile
uint32_t seed[2] = {1, 666};
std::vector<int32_t> made;
std::vector<Unit*> sent;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto SubMissiles(Game*, Unit*, Unit*) noexcept -> int32_t { return 3; }
auto Owner(Game*, Unit*) noexcept -> Unit* { return thrower; }
auto Row(uint32_t, int32_t) noexcept -> const uint8_t* { return row.data(); }
auto Level(Unit*) noexcept -> int32_t { return 20; }
auto Seed(Unit*) noexcept -> uint32_t* { return seed; }
auto Skill(uint32_t, int32_t) noexcept -> uint8_t* { return skillRow.data(); }
auto Calc(uint32_t, Unit*, int32_t calc, int32_t, int32_t) noexcept -> int32_t {
	return calc == 2 ? explosions : calc == 3 ? Depth : Start;
}
auto Rows(uint32_t) noexcept -> int32_t { return Drawn + 1; }
auto Create(Game*, d2r::MissileParams* params) noexcept -> Unit* {
	if (full) {
		return nullptr;
	}
	made.push_back(params->missile);
	return reinterpret_cast<Unit*>(params->missile == Drawn ? drawnUnit.data() : damageUnit.data());
}
}  // namespace

auto missiles::SendToWatchers(Game*, Unit* missile) noexcept -> uint32_t {  // fragments.cpp's
	sent.push_back(missile);
	return 1;
}

int main() {
	Bind(d2r::sig::SrvHitSubMissiles, SubMissiles);
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::MissileRecord, Row);
	Bind(d2r::sig::MissileLevel, Level);
	Bind(d2r::sig::UnitSeed, Seed);
	d2r::api.getSkillRecord = Skill;
	d2r::api.evalSkillCalc = Calc;
	d2r::api.missileCount = Rows;
	d2r::api.createMissile = Create;
	Put(targetBytes.data(), UnitType, int32_t {1});
	Put(targetBytes.data(), UnitPath, targetPath.data());
	Put(ownerBytes.data(), UnitPath, ownerPath.data());
	Put(targetPath.data(), 0x2, uint16_t {120});
	Put(targetPath.data(), 0x6, uint16_t {100});
	Put(ownerPath.data(), 0x2, uint16_t {100});
	Put(ownerPath.data(), 0x6, uint16_t {100});
	Put(row.data(), MsSkill, int16_t {ExplodingArrow});
	Put(skillRow.data(), SkCalc2, int32_t {2});
	Put(skillRow.data(), SkCalc3, int32_t {3});
	Put(skillRow.data(), SkCalc4, int32_t {4});
	Put(skillRow.data(), SkParam4, int32_t {25});
	Put(skillRow.data(), SkSrvMissileA, int16_t {Damage});
	Put(skillRow.data(), SkSrvMissileA + 2, int16_t {Drawn});

	const auto hit = [&](Unit* unit) {
		made.clear();
		sent.clear();
		return SrvHitExplodeSpread(reinterpret_cast<Game*>(gameBytes.data()), reinterpret_cast<Unit*>(arrowBytes.data()), unit);
	};
	Check(hit(target) == 3 && made.size() == 2 * Count, "a hit makes calc2 explosions, each with its drawn half");
	Check(sent == std::vector<Unit*>(Count, reinterpret_cast<Unit*>(drawnUnit.data())), "each drawn half is sent to the clients, once");
	Check(hit(nullptr) == 3 && made.empty() && sent.empty(), "a wall makes no extra explosions");
	explosions = 0;
	Check(hit(target) == 3 && made.empty() && sent.empty(), "Fire Arrow, without calc2, makes none");
	explosions = Count;
	thrower = nullptr;
	Check(hit(target) == 1 && made.empty() && sent.empty(), "an archer who left the game makes none");
	thrower = owner;
	full = true;
	Check(hit(target) == 3 && sent.empty(), "a missile that was not made is not sent");
}
