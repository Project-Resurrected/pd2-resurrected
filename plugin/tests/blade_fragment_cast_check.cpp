// Blade Fury's split blades keep the cast of the blade that hit (#4020): D2R's Next Hit Delay is kept per cast and
// target, and the Assassin has started her next throw, a new cast, by the time a blade lands. Engine calls are host probes.
#include "../core-rules/missile/fragments.cpp"

#include <array>
#include <cstdlib>
#include <vector>

namespace missiles {
auto CltMissileRecord(Unit*) noexcept -> const uint8_t* { return nullptr; }  // client_hits.cpp's, not reached here
}  // namespace missiles

namespace {
using namespace d2r::rva;
constexpr int32_t BladeRow = 77, Skill = 266, Level = 20;
constexpr int32_t BladeCast = 1001, NextCast = 1002;  // the blade was thrown in one cast, the owner is in the next
std::array<uint8_t, 0x400> gameBytes {}, bladeBytes {}, ownerBytes {}, targetBytes {}, childBytes {}, row {};
Unit* blade = reinterpret_cast<Unit*>(bladeBytes.data());
Unit* owner = reinterpret_cast<Unit*>(ownerBytes.data());
int32_t generation = 0;
uint32_t seed[2] = {0, 0};
int32_t directions[64] {};
std::vector<d2r::MissileParams> made;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Row(uint32_t, int32_t) noexcept -> const uint8_t* { return row.data(); }
auto Rows(uint32_t) noexcept -> int32_t { return BladeRow + 1; }
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
auto Generation(Unit*) noexcept -> int32_t { return generation; }
auto SkillOf(Unit*) noexcept -> int32_t { return Skill; }
auto LevelOf(Unit*) noexcept -> int32_t { return Level; }
auto Frames(Unit*) noexcept -> int32_t { return 20; }
auto CastOf(Unit* unit) noexcept -> int32_t { return unit == blade ? BladeCast : NextCast; }
auto Seed(Unit*) noexcept -> uint32_t* { return seed; }
void SetInt(Unit*, int32_t) noexcept {}
auto Create(Game*, d2r::MissileParams* params) noexcept -> Unit* {
	made.push_back(*params);
	return reinterpret_cast<Unit*>(childBytes.data());
}
}  // namespace

int main() {
	Bind(d2r::sig::MissileRecord, Row);
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::MissileBounces, Generation);
	Bind(d2r::sig::MissileSkill, SkillOf);
	Bind(d2r::sig::MissileLevel, LevelOf);
	Bind(d2r::sig::MissileSrvFrames, Frames);
	Bind(d2r::sig::UnitStateKey, CastOf);
	Bind(d2r::sig::UnitSeed, Seed);
	Bind(d2r::sig::SetMissileBounces, SetInt);
	Bind(d2r::sig::SetMissileFramesLeft, SetInt);
	Bind(d2r::sig::DirectionX, directions);
	Bind(d2r::sig::DirectionY, directions);
	d2r::api.missileCount = Rows;
	d2r::api.createMissile = Create;
	Put(row.data(), MsHitSubMissile1, int16_t {BladeRow});
	Put(row.data(), MsParam1, int32_t {100});  // always split
	Put(row.data(), MsHitPar1, int32_t {3});
	Put(row.data(), MsHitPar2, int32_t {5});
	Put(row.data(), MsHitPar3, int32_t {2});
	Put(row.data(), MsCltHitPar2, int32_t {5});
	Put(row.data(), MsCltHitPar3, int32_t {3});

	Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
	const auto hit = [&] { return SrvHitBladeFragment(reinterpret_cast<Game*>(gameBytes.data()), blade, target); };
	Check(hit() == 3 && made.size() == 2, "a hit splits into two blades and deals its damage");
	for (const d2r::MissileParams& p : made) {
		Check(p.owner == owner && p.origin == blade && p.missile == BladeRow && p.skill == Skill && p.skillLevel == Level,
		      "a split blade is the owner's, from the blade that hit");
		Check(p.sourceKey == BladeCast, "a split blade keeps the cast of the blade that hit");
	}
	made.clear();
	generation = 3;
	Check(hit() == 3 && made.empty(), "the third generation splits no more");
}
