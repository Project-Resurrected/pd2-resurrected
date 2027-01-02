// Poison Strike (Poison Dagger, #4150): the client draws one cloud for each cloud the server makes, in the same direction.
// The Spider Boss' version has no Param3 and keeps PD2's 7. Engine calls are host probes.
#include "../core-rules/skill/poison_dagger.cpp"

#include <array>
#include <cstdlib>
#include <utility>
#include <vector>

namespace {
constexpr int32_t Level = 20, Cloud = 772;
std::array<uint8_t, 0x400> gameBytes {}, casterBytes {}, targetBytes {}, cloudBytes {}, skillRow {};
std::array<uint16_t, 16> path {};
std::array<int32_t, 64> dirX {}, dirY {};
std::array<uint64_t, 200> srvDo {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* caster = reinterpret_cast<Unit*>(casterBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
std::vector<std::pair<int32_t, int32_t>> server, client;  // each cloud's direction
bool placed = true;                                       // every cloud starts at the target

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Made(std::vector<std::pair<int32_t, int32_t>>& clouds, const d2r::MissileParams* p) noexcept -> Unit* {
	placed = placed && p->missile == Cloud && p->x == 510 && p->y == 610;
	clouds.emplace_back(p->targetX, p->targetY);
	return reinterpret_cast<Unit*>(cloudBytes.data());
}
auto Create(Game*, d2r::MissileParams* p) noexcept -> Unit* { return Made(server, p); }
auto ClientCreate(d2r::MissileParams* p, int32_t) noexcept -> Unit* { return Made(client, p); }
auto Bank(Unit*) noexcept -> uint8_t { return 0; }
auto Missiles(uint32_t) noexcept -> int32_t { return 2000; }
auto Skill(uint32_t, int32_t) noexcept -> uint8_t* { return skillRow.data(); }
auto Target(Game*, Unit*) noexcept -> Unit* { return target; }
auto ClientTarget(Unit*) noexcept -> Unit* { return target; }
auto Melee(Game*, Unit*, int32_t, int32_t) noexcept -> int64_t { return 1; }
void Poison(Unit*, uint8_t*, int32_t, int32_t) noexcept {}
auto Stat(Unit*, int32_t, int32_t) noexcept -> int32_t { return 0; }
void SetStat(Unit*, int32_t, int32_t, int32_t) noexcept {}

void Stab(int32_t skillId, int32_t clouds) {
	server.clear();
	client.clear();
	Put(skillRow.data(), d2r::rva::SkParam3, clouds);
	Check(SrvDoPoisonDagger(game, caster, skillId, Level) == 1 && CltDoPoisonDagger(caster, skillId, Level) == 1, "a stab");
}
}  // namespace

int main() {
	using namespace d2r::rva;
	d2r::api.createMissile = Create;
	d2r::api.clientCreateMissile = ClientCreate;
	d2r::api.unitDataFlag = Bank;
	d2r::api.missileCount = Missiles;
	d2r::api.getSkillRecord = Skill;
	Bind(d2r::sig::SkillTargetUnit, Target);
	Bind(d2r::sig::ClientSkillTargetUnit, ClientTarget);
	Bind(d2r::sig::ElementalDamage, Poison);
	Bind(d2r::sig::UnitStat, Stat);
	Bind(d2r::sig::SetUnitStat, SetStat);
	srvDo.fill(reinterpret_cast<uint64_t>(&Melee));
	d2r::sig::SrvDoTable.address = reinterpret_cast<uint64_t>(srvDo.data());
	for (int32_t i = 0; i < 64; ++i) {
		dirX[i] = i;
		dirY[i] = -i;
	}
	d2r::sig::DirectionX.address = reinterpret_cast<uint64_t>(dirX.data());
	d2r::sig::DirectionY.address = reinterpret_cast<uint64_t>(dirY.data());
	path[1] = 510, path[3] = 610;
	Put(targetBytes.data(), UnitType, int32_t {1});
	Put(targetBytes.data(), UnitPath, path.data());
	Put(skillRow.data(), SkSrvMissileA, int16_t {Cloud});
	Put(skillRow.data(), SkCltMissileA, int16_t {Cloud});

	Stab(PoisonDagger, 10);
	Check(server.size() == 11 && client == server, "Poison Strike's 11 clouds are drawn where they fly");
	Stab(PoisonDaggerSpiderBoss, 0);
	Check(server.size() == 64 && client.size() == 7, "the Spider Boss keeps his 64 clouds and the client's 7");
	Check(placed, "and they all start at the target");
}
