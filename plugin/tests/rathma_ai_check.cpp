// Rathma's death path calls rathma_ai.cpp from the key-drop listener, which no signature list gates (#3588): with any
// shared AI entry missing, the two outside calls must do nothing instead of calling address 0.
#include "../core-events/rathma_ai.cpp"
#include "boss_resists.h"

namespace {

alignas(8) uint8_t g_game[0x2630 + 128 * 8], g_monster[0x400];
int g_deaths = 0;

template <class T> void Put(void* base, size_t at, T value) { std::memcpy(static_cast<uint8_t*>(base) + at, &value, sizeof(value)); }

auto Alive(Unit*) noexcept -> int32_t { return 0; }
void Flags(Unit*, uint32_t, int32_t) noexcept {}
void CmdInit(Unit*, int32_t, void*) noexcept {}
auto Owner(Game*, Unit*) noexcept -> void* { return nullptr; }
auto CmdRun(Game*, void*, int32_t) noexcept -> uint64_t { return ++g_deaths; }
auto Room(Unit*) noexcept -> void* { return g_game; }
auto Level(void*) noexcept -> int32_t { return 226; }

template <class Fn> void Bind(sigscan::Entry& entry, Fn* fn) { entry.address = reinterpret_cast<uint64_t>(fn); }

}  // namespace

// What the thinks need from other files; this check runs no think.
auto OpenPortalAt(Game*, void*, int32_t, int32_t, int32_t, int32_t) noexcept -> Unit* { return nullptr; }
auto IdleWindow(Game*, Unit*, bool) noexcept -> bool { return false; }
auto ImmunityStates(Game*, Unit*, bool, bool) noexcept -> int { return 0; }

int main() {
	auto* game = reinterpret_cast<Game*>(g_game);
	auto* monster = reinterpret_cast<Unit*>(g_monster);
	Put(g_game, d2r::rva::GameMonsters, monster);
	for (auto* e : ai_common::AiCommonEntries) e->state = sigscan::State::Ok;
	Bind(d2r::sig::UnitDead, Alive);
	Bind(d2r::sig::SetUnitFlags, Flags);
	Bind(d2r::sig::ModeCmdInit, CmdInit);
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::ModeCmdRun, CmdRun);
	Bind(d2r::sig::UnitRoom, Room);
	Bind(d2r::sig::RoomLevelId, Level);

	int failures = 0;
	const auto check = [&](const char* label, bool ok) {
		if (!ok) std::printf("FAIL %s\n", label);
		failures += !ok;
	};
	Put(g_monster, d2r::rva::UnitClassId, Totem);
	check("resolved: the add dies", KillRathmaAdds(game) == 1 && g_deaths == 1);
	for (auto* e : ai_common::AiCommonEntries) {
		e->state = sigscan::State::Unresolved;
		Put(g_monster, d2r::rva::UnitClassId, Totem);
		check(e->name, KillRathmaAdds(game) == 0 && g_deaths == 1);
		Put(g_monster, d2r::rva::UnitClassId, PoisonClone);
		uint8_t dead[0x400] {};
		Put(dead, d2r::rva::UnitClassId, BoneClone);
		BuffRathmaSurvivor(game, reinterpret_cast<Unit*>(dead));  // the live clone reached a null call before the guard
		e->state = sigscan::State::Ok;
	}
	Put(g_monster, d2r::rva::UnitIdField, uint32_t {7});
	failures += boss_resists::Failures("Rathma", [&](bool on) { SetImmune(game, monster, on, true); });
	if (!failures) std::puts("rathma ai: OK");
	return failures;
}
