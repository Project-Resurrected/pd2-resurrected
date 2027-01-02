// Lucion's Royal Fire rings (#4005): a client that missed some casts sees the next ring where the server made it.
#include "../core-rules/skill/royal_fire.cpp"
#include "../core-rules/skill/lucion_client.cpp"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
constexpr int32_t ControllerId = 0x45678, Level = 21, Maker = 1055, Step = 21;
constexpr int32_t CentreX = 25124, CentreY = 6113;
std::array<uint8_t, 0x400> gameBytes {}, controllerBytes {}, bossBytes {}, skillRow {};
std::array<uint16_t, 16> bossPath {};
std::array<int32_t, 64> directionX {}, directionY {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* controller = reinterpret_cast<Unit*>(controllerBytes.data());
Unit* boss = reinterpret_cast<Unit*>(bossBytes.data());

struct Missile {
	int32_t row, x, y, targetX, targetY;
	bool operator==(const Missile&) const = default;
};
std::vector<Missile> server, client;
std::vector<pd2::lucion::Cast> sent;  // what the host sends every client for the cast
int refused = -1;                     // the server's create that fails, -1 none

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Of(const d2r::MissileParams* p) -> Missile { return {p->missile, p->x, p->y, p->targetX, p->targetY}; }
auto Create(Game*, d2r::MissileParams* p) noexcept -> Unit* {
	if (refused == static_cast<int>(server.size())) {
		refused = -1;
		return nullptr;
	}
	server.push_back(Of(p));
	return controller;
}
auto ClientCreate(d2r::MissileParams* p, int32_t) noexcept -> Unit* {
	client.push_back(Of(p));
	return controller;
}
auto Bank(Unit*) noexcept -> uint8_t { return 0; }
auto Skill(uint32_t, int32_t) noexcept -> uint8_t* { return skillRow.data(); }
auto Calc(uint32_t, Unit*, int32_t calc, int32_t, int32_t) noexcept -> int32_t { return calc; }
auto Missiles(uint32_t) noexcept -> int32_t { return 2000; }
auto Find(uint32_t id, int32_t type) noexcept -> Unit* { return id == ControllerId && type == 1 ? controller : nullptr; }

// One cast of `unit`: the server's do, then, on a client that is there, its own do and the server's record
void Cast(Unit* unit, int32_t skill, bool watching) {
	server.clear();
	client.clear();
	sent.clear();
	Check(SrvDoRoyalFire(game, unit, skill, Level) == 1, "the server casts");
	if (watching) {
		CltDoRoyalFire(unit, skill, Level);
		for (const auto& cast : sent) {
			pd2::lucion::draw(cast);
		}
	}
}
}  // namespace

// The parts of core-rules the rings do not reach (Lucion's dash)
namespace pd2r::skills {
auto UnitSkillOf(Unit*, int32_t) noexcept -> UnitSkill* { return nullptr; }
auto Flags(UnitSkill*) noexcept -> uint32_t& {
	static uint32_t flags = 0;
	return flags;
}
void SetSkillVelocity(Unit*, UnitSkill*, int32_t) noexcept {}
}  // namespace pd2r::skills

void pd2::lucion::deliver(d2r::Game*, const Cast& cast) noexcept {
	if (cast.valid()) {
		sent.push_back(cast);
	}
}
auto ArenaSpotOf(const char*, const char*, placements::Spot* out) noexcept -> bool {
	*out = {CentreX, CentreY};
	return true;
}
auto InstallArenaSpots(const D2RL::PluginContext*, char*, size_t) noexcept -> int { return 0; }

int main() {
	using namespace d2r::rva;
	for (int i = 0; i < 64; ++i) {
		directionX[i] = i + 1;
		directionY[i] = -i;
	}
	d2r::sig::DirectionX.address = reinterpret_cast<uint64_t>(directionX.data());
	d2r::sig::DirectionY.address = reinterpret_cast<uint64_t>(directionY.data());
	Bind(d2r::sig::ClientFindUnit, Find);
	d2r::api.createMissile = Create;
	d2r::api.clientCreateMissile = ClientCreate;
	d2r::api.unitDataFlag = Bank;
	d2r::api.missileCount = Missiles;
	d2r::api.getSkillRecord = Skill;
	d2r::api.evalSkillCalc = Calc;
	Put(skillRow.data(), SkSrvMissileA, int16_t {Maker});
	Put(skillRow.data(), SkCltMissileA, int16_t {Maker});
	Put(skillRow.data(), SkCalc1, Step);
	Put(controllerBytes.data(), UnitType, int32_t {1});
	Put(controllerBytes.data(), UnitClassId, LucionControl);
	Put(controllerBytes.data(), UnitIdField, ControllerId);
	Put(bossBytes.data(), UnitType, int32_t {1});
	Put(bossBytes.data(), UnitClassId, int32_t {229});
	bossPath[1] = 500, bossPath[3] = 600;
	Put(bossBytes.data(), UnitPath, bossPath.data());

	Cast(controller, LucionRoyalFire, true);
	Check(server.size() == 4 && client == server, "a client there from the first cast sees the server's ring, once");
	for (int i = 0; i < 3; ++i) {
		Cast(controller, LucionRoyalFire, false);  // dead or not in the game yet
	}
	Cast(controller, LucionRoyalFire, true);
	Check(server.size() == 4 && client == server, "after three missed casts the next ring is still the server's");
	refused = 1;
	Cast(controller, LucionRoyalFire, true);
	Check(server.size() == 3 && client == server, "a missile the server could not make is not drawn");
	Cast(boss, RadamentBossRoyalFire, true);
	Check(server.size() == 4 && client == server && sent.empty() && server[0].x == 500 && server[0].y == 600,
	      "Radament's ring stays the client's own, from where he stands");
}
