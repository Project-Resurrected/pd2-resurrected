// PD2's no-avoid window (#1482) per game and player (#3304, #2141): runs the avoid hook in two games with the same unit ids.
#include "../core-rules/skill/holy_sword_parry.cpp"
#include "two_games.h"

auto HandStatSum(Unit*, uint32_t) noexcept -> int32_t { return 0; }
namespace pd2r::skills {
auto ChargeUpQueueHit(Game*, Unit*, Unit*, uint8_t*, uint8_t, uint64_t) noexcept -> bool { return false; }
std::atomic<uint32_t> g_smiteEvents {0};
}  // namespace pd2r::skills

namespace {
uint32_t d2r_result = 8;  // what D2R's own avoid answers: an evade
auto Stock(Unit*, Unit*, int32_t) noexcept -> uint32_t { return d2r_result; }
auto NoData(Unit*, const char*, int32_t) noexcept -> void* { return nullptr; }  // no weapon class: D2R's avoid only
}  // namespace

int main() {
	using namespace two_games;
	Bind(d2r::sig::GameCounter, Counter);
	Bind(d2r::sig::UnitInventory, NoData);
	g_avoidOriginal = Stock;
	TestUnit a(first, 0, 7), other(first, 0, 8), b(second, 0, 7), monster(first, 1, 7);
	const auto avoids = [](TestGame& game, Unit* unit, int32_t frame) {
		game.Frame(frame);
		return AvoidWithParry(nullptr, unit, 0) != 0;
	};
	Check(avoids(first, a, 100), "the first avoid");
	Check(!avoids(first, a, 100) && !avoids(first, a, 101) && !avoids(first, a, 103), "no other in its frame and the next three");
	Check(avoids(first, other, 101), "another player avoids");
	Check(avoids(first, monster, 101) && avoids(first, monster, 101), "a monster has no window, also with a player's unit id");
	Check(avoids(second, b, 101), "the same player id avoids in the other game");
	Check(avoids(first, a, 104) && !avoids(first, a, 107) && avoids(first, a, 108), "the next avoid is four frames later");
	d2r_result = 0;
	Check(!avoids(first, a, 112), "a roll that fails");
	d2r_result = 0x10;
	Check(avoids(first, a, 113) && !avoids(first, a, 114), "starts no window, a block does");

	Check(avoids(second, b, 200), "the other game avoids");
	for (int i = 0; i < 3; ++i) {
		first.Recreate();
		Check(avoids(first, a, 114) && !avoids(first, a, 117), "a game made again starts without a window");
		Check(!avoids(second, b, 203), "the other game keeps its own");
	}
	int others = 0;
	for (uint32_t id = 101; id <= 140; ++id) {
		TestUnit player(second, 0, id);
		others += avoids(second, player, 203) ? 1 : 0;
	}
	Check(others == 40 && !avoids(second, b, 203), "and 40 more players take no window away");
}
