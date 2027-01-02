// The Torajan nest's cap (#3300, #2141): runs its skill in two games with the same unit ids.
#include "../core-rules/skill/monster_kits.cpp"
#include "two_games.h"

auto ArenaSpotAt(int, const char*, placements::Spot*) noexcept -> bool { return false; }  // Uber Diablo's, not reached here
namespace pd2r::skills {
void PutOverlay(Unit*, int32_t) noexcept {}
}  // namespace pd2r::skills

namespace {
using namespace d2r::rva;
constexpr int32_t Cap = 3;
alignas(8) std::array<uint8_t, 0x400> skill {}, used {}, egg {};
bool full = false;  // no free spot for the egg

auto Skill(uint32_t, int32_t) noexcept -> uint8_t* { return skill.data(); }
auto Used(Unit*) noexcept -> const uint8_t* { return used.data(); }
auto Room(Unit*) noexcept -> void* { return egg.data(); }
auto RoomAt(void* room, int32_t, int32_t) noexcept -> void* { return room; }
auto Spawn(Game*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, int16_t) noexcept -> Unit* {
	return full ? nullptr : reinterpret_cast<Unit*>(egg.data());
}
}  // namespace

int main() {
	using namespace two_games;
	Bind(d2r::sig::GameCounter, Counter);
	Bind(d2r::sig::CurrentSkill, Used);
	Bind(d2r::sig::RemoveUnitEvent, +[](Game*, Unit*, int32_t, int32_t) noexcept {});
	Bind(d2r::sig::NestHold, +[](Unit*, int32_t) noexcept {});
	Bind(d2r::sig::UnitRoom, Room);
	Bind(d2r::sig::RoomAtXY, RoomAt);
	Bind(d2r::sig::ClearSpawnSpot, +[](void*, int32_t, int32_t, int32_t, int32_t) noexcept {});
	Bind(d2r::sig::SpawnMonster, Spawn);
	d2r::api.getSkillRecord = Skill;
	const auto put = [](auto& bytes, int at, int32_t value) { std::memcpy(bytes.data() + at, &value, sizeof(value)); };
	put(skill, SkParam1, Cap);
	put(used, USkillSpawnX, 50);
	put(used, USkillSpawnY, 60);

	TestUnit a(first, UnitMonster, 42), sister(first, UnitMonster, 43), b(second, UnitMonster, 42);
	const auto lays = [](TestGame& game, Unit* nest, int casts) {
		int eggs = 0;
		for (int i = 0; i < casts; ++i) {
			eggs += SrvDoTorajanNest(game, nest, TorajanBossNest, 1) != 0 ? 1 : 0;
		}
		return eggs;
	};
	full = true;
	Check(lays(first, a, 5) == 0, "no egg without room");
	full = false;
	Check(lays(first, a, 2) == 2, "such a cast does not count");
	Check(lays(second, b, 1) == 1, "the other game's nest lays too");
	Check(lays(first, a, 5) == Cap - 2, "the nest stops at its cap");
	Check(lays(first, sister, 5) == Cap, "another nest has its own cap");
	for (int i = 0; i < 3; ++i) {
		first.Recreate();
		Check(lays(first, a, 5) == Cap, "a game made again starts its nest at zero");
	}
	Check(lays(second, b, 5) == Cap - 1, "the other game's nest went on counting");
}
