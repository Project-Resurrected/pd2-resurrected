// Firestorm and Fire Claws (#4004): the client's maker i takes the seed the server's maker i took, so the flames are drawn
// where the ground burns, and they are back in step after a pause when one side missed a cast (#4070).
#define NOMINMAX
#include <windows.h>

#include <cstdint>

static uint64_t g_now = 100000;
#define GetTickCount64() g_now

#include "../core-rules/skill/walls.cpp"
#include "../core-rules/skill/fire_claws.cpp"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
constexpr int32_t FireClaws = 239, Level = 20, Maker = 458, Makers = 5;
std::array<uint8_t, 0x400> gameBytes {}, druidBytes {}, otherBytes {}, demonBytes {}, targetBytes {}, skillRow {};
std::array<uint16_t, 16> path {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* druid = reinterpret_cast<Unit*>(druidBytes.data());
Unit* other = reinterpret_cast<Unit*>(otherBytes.data());
Unit* demon = reinterpret_cast<Unit*>(demonBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
std::vector<int32_t> server, client;  // each maker's seed
int32_t clientStep = 0;               // how far the client sees the target from where the server has it

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
// What D2R's callback 1 seeds the maker with: its argument plus the target X
auto SeedOf(const d2r::MissileParams* p) noexcept -> int32_t { return static_cast<int32_t>(static_cast<uint32_t>(p->callbackArg) + p->targetX); }
auto Create(Game*, d2r::MissileParams* p) noexcept -> Unit* {
	server.push_back(SeedOf(p));
	return druid;
}
auto ClientCreate(d2r::MissileParams* p, int32_t) noexcept -> Unit* {
	client.push_back(SeedOf(p));
	return druid;
}
auto Bank(Unit*) noexcept -> uint8_t { return 0; }
auto Missiles(uint32_t) noexcept -> int32_t { return 2000; }
auto Skill(uint32_t, int32_t) noexcept -> uint8_t* { return skillRow.data(); }
auto Calc(uint32_t, Unit*, int32_t calc, int32_t, int32_t) noexcept -> int32_t { return calc; }
auto Aim(Game*, Unit*, int32_t* x, int32_t* y) noexcept -> int32_t { return *x = 510, *y = 610, 1; }
auto ClientAim(Unit*, int32_t* x, int32_t* y) noexcept -> int32_t { return *x = 510 + clientStep, *y = 610, 1; }
auto Target(Game*, Unit*) noexcept -> Unit* { return target; }
auto ClientTarget(Unit*) noexcept -> Unit* { return target; }
auto NoHit(Unit*, Unit*) noexcept -> uint8_t* { return nullptr; }
auto Melee(Game*, Unit*, int32_t, int32_t) noexcept -> int64_t { return 1; }
bool clawDone = false;
void SkillFlag(Unit* unit, int32_t done) noexcept { clawDone = unit == druid && done == 1; }
std::array<uint64_t, 200> srvDo {};

void Reset() {
	server.clear();
	client.clear();
}
void Storm(Unit* unit) {
	Reset();
	Check(SrvDoWall(game, unit, Firestorm, Level) == 1 && CltDoWall(unit, Firestorm, Level) == 1, "a Firestorm");
}
auto Same() -> bool { return server.size() == Makers && client == server; }
void Caster(uint8_t* unit, int32_t type, uint32_t id) {
	Put(unit, d2r::rva::UnitType, type);
	Put(unit, d2r::rva::UnitIdField, id);
	Put(unit, d2r::rva::UnitPath, path.data());
}
}  // namespace

int main() {
	using namespace d2r::rva;
	d2r::api.createMissile = Create;
	d2r::api.clientCreateMissile = ClientCreate;
	d2r::api.unitDataFlag = Bank;
	d2r::api.missileCount = Missiles;
	d2r::api.getSkillRecord = Skill;
	d2r::api.evalSkillCalc = Calc;
	d2r::api.skillTargetXY = Aim;
	d2r::api.clientSkillTargetXY = ClientAim;
	d2r::api.setUnitSkillFlag = SkillFlag;
	Bind(d2r::sig::SkillTargetUnit, Target);
	Bind(d2r::sig::ClientSkillTargetUnit, ClientTarget);
	Bind(d2r::sig::QueuedHit, NoHit);
	srvDo.fill(reinterpret_cast<uint64_t>(&Melee));
	d2r::sig::SrvDoTable.address = reinterpret_cast<uint64_t>(srvDo.data());
	path[1] = 500, path[3] = 600;
	Caster(druidBytes.data(), 0, 1);
	Caster(otherBytes.data(), 0, 2);
	Caster(demonBytes.data(), 1, 1);  // a monster with the Druid's id
	Caster(targetBytes.data(), 1, 7);
	Put(skillRow.data(), SkSrvMissileA, int16_t {Maker});
	Put(skillRow.data(), SkCltMissileA, int16_t {Maker});
	Put(skillRow.data(), SkCalc1, int32_t {Makers});
	Put(skillRow.data(), SkCalc2, int32_t {Makers});

	Storm(druid);
	Check(Same(), "the client's makers take the server's seeds");
	const auto first = server;
	Storm(druid);
	Check(Same() && server != first, "the next cast walks new paths, the same on both sides");
	for (size_t i = 1; i < server.size(); ++i) {
		Check(server[i] != server[i - 1], "each maker has its own seed");
	}

	clientStep = 1;
	Storm(druid);
	Check(Same(), "also at a monster the client sees one step away");
	clientStep = 0;

	// Two Druids and a demon's fire wall in the same moment: the server casts all three, then the client draws the Druids'
	Reset();
	SrvDoWall(game, druid, Firestorm, Level);
	SrvDoWall(game, demon, DiabWall, Level);
	SrvDoWall(game, other, Firestorm, Level);
	const std::vector<int32_t> ours(server.begin(), server.begin() + Makers), theirs(server.end() - Makers, server.end());
	for (int32_t i = 0; i < Makers; ++i) {  // the review of #4012: the monster walls' seeds are the ones they had
		Check(server[Makers + i] == 510 + i, "the demon's wall keeps its own counter, from 0");
	}
	CltDoWall(other, Firestorm, Level);
	Check(client == theirs, "another Druid's flames are his own");
	client.clear();
	CltDoWall(druid, Firestorm, Level);
	Check(client == ours, "and a cast by someone else does not move ours");
	Storm(druid);
	Check(Same(), "nor does a monster with the same id");

	Reset();
	Check(SrvDoFireClaws(game, druid, FireClaws, Level) == 1, "Fire Claws");
	clawDone = false;
	Check(CltDoFireClaws(druid, FireClaws, Level) == 1 && clawDone, "the client marks the claw done to prevent a second draw");
	Check(Same(), "Fire Claws' makers too");
	Storm(druid);
	Check(Same(), "Firestorm after Fire Claws stays in step");

	// A cast that only the server ran: a hit cut it off on the screen, or that client was elsewhere or had not joined
	g_now += 1000;
	SrvDoWall(game, druid, Firestorm, Level);
	g_now += 1000;
	Storm(druid);
	Check(!Same(), "a missed cast sets the two sides apart");
	g_now += 2000;
	Storm(druid);
	Check(Same(), "a pause brings them back in step");
	const auto afterPause = server;
	g_now += 1999;
	Storm(druid);
	Check(Same() && server != afterPause, "casts in a row still walk new paths");

	// A client that counts fewer makers, as it may for another Druid's skill level
	for (int cast = 0; cast < 2; ++cast) {
		Reset();
		SrvDoWall(game, druid, Firestorm, Level);
		Put(skillRow.data(), SkCalc1, int32_t {Makers - 2});
		CltDoWall(druid, Firestorm, Level);
		Put(skillRow.data(), SkCalc1, int32_t {Makers});
		Check(client.size() == Makers - 2 && std::equal(client.begin(), client.end(), server.begin()),
		      "the makers both sides have stay in step");
	}
}
