// The Oblivion Knights' close-range curse (#3879), with D2R's think and engine calls replaced by host probes.
#include "../core-rules/skill/oblivion_knight_curse.cpp"

#include <array>
#include <cstdlib>
#include <utility>

namespace {
constexpr int16_t CurseCast = 212, LowerRes = 654;
constexpr int32_t Frame = 1000;
std::array<uint8_t, 0x400> gameBytes {}, knightBytes {}, targetBytes {}, monster {}, control {}, tick {};
std::array<uint8_t, 0x400> curseRow {}, lowerResRow {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* knight = reinterpret_cast<Unit*>(knightBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
uint32_t seed[2] {};
int32_t state = -1;  // the one state the target has
int casts = 0, thinks = 0;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
void PutAip(int n, int16_t normal, int16_t nightmare, int16_t hell) {
	int offset = d2r::rva::MonAiParams + 6 * (n - 1);
	for (const int16_t value : {normal, nightmare, hell}) {
		Put(monster.data(), offset, value);
		offset += 2;
	}
}
auto HasState(Unit* unit, int32_t s) noexcept -> int32_t { return unit == target && s == state ? 1 : 0; }
auto UseSkill(Game*, Unit* unit, uint8_t mode, int32_t skill, Unit* at, int32_t, int32_t, uint8_t) noexcept -> int32_t {
	casts += unit == knight && at == target && mode == 11 && skill == CurseCast ? 1 : 1000;
	return 1;
}
void StockThink(Game*, Unit*, uint8_t*) noexcept { ++thinks; }

// One think; true: the curse and not D2R's think, false: D2R's think and no curse
auto Curses(int32_t distance, uint8_t difficulty) noexcept -> bool {
	casts = thinks = 0;
	Put(tick.data(), d2r::rva::AiTickDistance, distance);
	Put(tick.data(), d2r::rva::AiTickDifficulty, difficulty);
	KnightThink(game, knight, tick.data());
	if (casts + thinks != 1) {
		Check(false, "a think is the curse or D2R's own, never both");
	}
	return casts == 1;
}
// How many of 10000 thinks curse
auto Rolled() noexcept -> int {
	int n = 0;
	for (int i = 0; i < 10000; ++i) {
		casts = 0;
		KnightThink(game, knight, tick.data());
		n += casts;
	}
	return n;
}
}  // namespace

int main() {
	using namespace d2r::rva;
	const auto bind = [](sigscan::Entry& entry, auto function) {
		entry.address = reinterpret_cast<uint64_t>(function);
		entry.state = sigscan::State::Ok;
	};
	bind(d2r::sig::UnitHasState, &HasState);
	bind(d2r::sig::AiUseSkill, &UseSkill);
	d2r::api.unitSeed = [](Unit*) noexcept -> uint32_t* { return seed; };
	d2r::api.getSkillRecord = [](uint32_t, int32_t id) noexcept -> uint8_t* {
		return id == CurseCast ? curseRow.data() : id == LowerRes ? lowerResRow.data() : nullptr;
	};
	g_knightThink = StockThink;
	Put(gameBytes.data(), GameFrame, Frame);
	Put(tick.data(), AiTickControl, control.data());
	Put(tick.data(), AiTickTarget, target);
	Put(tick.data(), AiTickMonStats, monster.data());
	Put(curseRow.data(), SkAuraTargetState, int16_t {-1});
	Put(lowerResRow.data(), SkAuraTargetState, int16_t {61});
	PutAip(1, 6, 7, 8);
	PutAip(2, 25, 26, 27);
	PutAip(3, 500, 350, 200);
	PutAip(4, 100, 100, 100);
	Put(monster.data(), MonSkills + 6, CurseCast);
	Put(monster.data(), MonSkillModes + 3, uint8_t {11});

	for (const auto& [difficulty, near, wait] : {std::array {0, 6, 500}, std::array {1, 7, 350}, std::array {2, 8, 200}}) {
		const auto d = static_cast<uint8_t>(difficulty);
		Check(Curses(near - 1, d) && Curses(0, d), "a knight nearer than 6/7/8 curses");
		Check(At<int32_t>(control.data(), AiControlParams) == Frame + wait, "and notes frame + 500/350/200");
		Check(!Curses(near, d) && !Curses(20, d), "at 6/7/8 and in the ranged branch D2R's think runs");
	}

	Put(control.data(), AiControlParams, int32_t {Frame + 100000});
	Check(Curses(3, 2) && Curses(3, 2), "the noted time is not asked: it curses before it, and twice in a row");

	for (const int32_t s : {9, 19, 61, 60}) {
		state = s;
		Check(!Curses(3, 2), "Amplify Damage, Weaken, Lower Resist or Decrepify on the target: no curse");
	}
	state = 55;
	Check(Curses(3, 2), "another state does not stop it");
	state = -1;

	Curses(3, 2);
	seed[0] = 12345, seed[1] = 666;
	Check(Rolled() == 10000, "aip4 100 curses every time");
	PutAip(4, 0, 0, 50);
	const int half = Rolled();
	Check(half > 4700 && half < 5300, "aip4 50 curses half the time");
	Check(!Curses(3, 0) && !Curses(3, 1), "the chance is the difficulty's own");
	PutAip(4, 100, 100, 100);

	Put(monster.data(), MonSkills + 6, LowerRes);
	Check(!Curses(3, 2), "a Skill4 that names its state stays D2R's");
	Put(monster.data(), MonSkills + 6, int16_t {-1});
	Check(!Curses(3, 2), "no Skill4, no curse");
	Put(monster.data(), MonSkills + 6, CurseCast);
	Put(tick.data(), AiTickTarget, static_cast<Unit*>(nullptr));
	Check(!Curses(3, 2), "no target, no curse");
	return 0;
}
