// Vengeance's waiting chain hits (#3306, #2141): runs the marker and its expiry in two games with the same unit ids.
#include "../core-rules/skill/vengeance.cpp"
#include "two_games.h"

namespace pd2r::skills {
auto TeleportCore(Game*, Unit*, int32_t, int32_t) noexcept -> bool { return true; }
}

namespace {
Game* askedIn = nullptr;
int32_t askedFor = 0, expired = 0;
uint32_t seed[2] {1, 2};
alignas(8) std::array<uint8_t, 0x100> path {};

// A link that is due looks its caster up first; with none it ends there
auto Find(Game* game, int32_t, int32_t id) noexcept -> Unit* {
	askedIn = game;
	askedFor = id;
	return nullptr;
}
}  // namespace

int main() {
	using namespace two_games;
	Bind(d2r::sig::GameCounter, Counter);
	Bind(d2r::sig::FindUnit, Find);
	Bind(d2r::sig::SkillStateExpired, +[](void*, Unit*, int32_t) noexcept { ++expired; });
	Bind(d2r::sig::AreaApply, +[](Game*, Unit*, Unit*, void*) noexcept {});
	Bind(d2r::sig::UnitHasState, +[](Unit*, int32_t) noexcept -> int32_t { return 0; });
	Bind(d2r::sig::NewStateList, +[](d2r::StateListRequest*) noexcept -> void* { return path.data(); });
	Bind(d2r::sig::SetStateGfxFlag, +[](Unit*, int32_t, int32_t) noexcept {});
	Bind(d2r::sig::UnitSeed, +[](Unit*) noexcept -> uint32_t* { return seed; });
	d2r::api.getSkillRecord = +[](uint32_t, int32_t) noexcept -> uint8_t* { return nullptr; };

	TestUnit target(first, 1, 7), elsewhere(second, 1, 7);
	// A burst of `caster` marks the unit, and it links on (chance 100)
	const auto mark = [&](TestGame& game, TestUnit& unit, uint32_t caster) {
		TestUnit from(game, 0, caster);
		from.Put(d2r::rva::UnitPath, path.data());
		unit.Put(d2r::rva::UnitPath, path.data());
		VengeanceBurst burst {.origin = nullptr, .skillId = Vengeance, .level = 20, .link = 0, .damage = {}, .chance = 100, .delay = 4, .reach = 24, .hit = 0, .linked = 0};
		d2r::AreaContext area {};
		area.game = static_cast<Game*>(game);
		area.unit = from;
		area.arg = &burst;
		VengeanceOne(&area, unit);
		return burst.linked == 1;
	};
	// The marker goes: the caster whose link is due, 0 for none
	const auto due = [&](TestGame& game, Unit* unit) {
		askedIn = nullptr;
		askedFor = 0;
		const int32_t before = expired;
		VengeanceLinkDue(nullptr, unit, JustHit);
		Check(expired == before + 1 && (askedFor == 0 || askedIn == game), "the marker ends in its own game");
		return askedFor;
	};

	Check(mark(first, target, 11), "a marked unit links on with no event of a local player");
	Check(due(first, target) == 11 && due(first, target) == 0, "its link is due once");
	Check(mark(first, target, 11) && mark(second, elsewhere, 12), "two games at once");
	Check(due(second, elsewhere) == 12 && due(first, target) == 11, "each takes its own link");

	Check(mark(second, elsewhere, 12), "a link waits in the other game");
	for (int i = 0; i < 3; ++i) {
		Check(mark(first, target, 11), "a link waits when the game ends");
		first.Recreate();
		target = TestUnit(first, 1, 7);  // the same address and unit id
		Check(due(first, target) == 0, "a game made again does not take it");
		Check(mark(first, target, 13) && due(first, target) == 13, "and has links of its own");
	}
	Check(due(second, elsewhere) == 12, "the other game's link still waits");

	// The ring by itself: the newest of a unit's links wins, also after it wraps
	d2r::Unit* const unit = target;
	d2r::Unit* const filler = elsewhere;
	VengeanceLinks links;
	for (uint32_t id : {7u, 8u}) {
		for (int i = 0; i < 254; ++i) links.Add({filler, 9, 2, 0, 10, 111, 5, 1});
		links.Add({unit, id, 1, 0, 11, 111, 1, 1});
		links.Add({unit, id, 2, 0, 12, 111, 1, 1});
		links.Add({unit, 7, 2, 0, 42, 111, 20, 2});
		const auto newest = links.Take(2, unit, 7);
		Check(newest.casterId == 42 && newest.level == 20 && newest.link == 2, "the newest link of the unit");
		Check(!links.Take(2, unit, 7).unit && !links.Take(2, unit, id).unit, "its older ones are gone");
		Check(links.Take(2, filler, 9).casterId == 10, "another unit's link stays");
		Check(links.Take(1, unit, id).casterId == 11, "and another game's");
		links.Add({unit, 7, 2, 0, 42, 111, 20, 2});
		Check(!links.Take(2, unit, 8).unit, "a unit with another id takes none");
	}
}
