// A missile that passes through its targets leaves each of them alone for the time of its row's range (#3406): the server's
// test and store of the last target (missile/target_history.cpp) against D2R's own one-unit memory. D2R's functions and its
// Next Hit Delay table are fakes written from its code; the steps follow srvdo 1 (0x463100): one collision a frame, with the
// first unit the search takes.
#include "../core-rules/missile/target_history.cpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <tuple>
#include <vector>

auto missiles::MissileInt(const sigscan::Entry& getter, Unit* missile) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*) noexcept>(getter)(missile);
}
// Each call goes in by itself, in the order of the install; the failAt-th one fails and ends it
std::vector<uint64_t> redirected;
size_t failAt = 0;
uint64_t nativeTest = 0, nativeStore = 0;
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t to, uint64_t* original) noexcept -> bool {
	if (redirected.size() + 1 == failAt) {
		return false;
	}
	redirected.push_back(to);
	*original = original == reinterpret_cast<uint64_t*>(&missiles::g_keepTarget) ? nativeStore : nativeTest;
	return true;
}

namespace {
using namespace d2r::rva;
std::array<uint8_t, missiles::GameHitDelays + 32> gameBytes {};
std::array<uint8_t, 0x200> row {};
using Bytes = std::array<uint8_t, 0x200>;
Bytes missileBytes {}, secondBytes {}, a {}, b {};
int32_t framesLeft = 0, level = 1, range = 84, levRange = 0;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <class Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
auto U(Bytes& bytes) noexcept -> Unit* { return reinterpret_cast<Unit*>(bytes.data()); }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}

// 0x3bd580 / 0x3be5b0: one unit, its type and id at +0x20 / +0x24 of the missile's data. No unit takes only the id away.
void Keep(Unit* missile, Unit* unit) noexcept {
	auto* data = At<uint8_t*>(missile, UnitData);
	if (unit != nullptr) Put(data, 0x20, At<int32_t>(unit, UnitType));
	Put(data, 0x24, unit != nullptr ? At<uint32_t>(unit, UnitIdField) : ~0u);
}
auto Last(Unit* missile, Unit* unit) noexcept -> int32_t {
	const auto* data = At<uint8_t*>(missile, UnitData);
	return At<int32_t>(data, 0x20) == At<int32_t>(unit, UnitType) && At<uint32_t>(data, 0x24) == At<uint32_t>(unit, UnitIdField);
}

// 0x324820 / 0x324a50: an entry blocks its unit while the frame is not past its expiry
struct Entry { uint32_t key, id; int32_t type, until; };
std::vector<Entry> table;
auto Open(void* at, uint32_t key, uint32_t id, int32_t type, int32_t frame) noexcept -> int32_t {
	if (at != gameBytes.data() + 0x1aa80) {
		Check(false, "the game's own table");
	}
	for (const Entry& e : table) {
		if (e.key == key && e.id == id && e.type == type && e.until >= frame) {
			return 0;
		}
	}
	return 1;
}
auto Add(void*, uint32_t key, uint32_t id, int32_t type, int32_t frame, int32_t delay, int32_t, uint32_t, int32_t) noexcept -> int32_t {
	table.push_back({key, id, type, frame + delay});
	return 1;
}
auto Row(uint32_t, int32_t) noexcept -> const uint8_t* { return row.data(); }
auto Frames(Unit*) noexcept -> int32_t { return framesLeft; }
auto Skill(Unit*) noexcept -> int32_t { return 234; }
auto Level(Unit*) noexcept -> int32_t { return level; }
Unit* owner = nullptr;
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
// 0x3b4a90 on the row's Range cell (+0xbc), "range + (lvl * levRange)"
auto Eval(uint32_t, Unit*, Unit* by, int32_t cell, int32_t skill, int32_t lvl) noexcept -> int32_t {
	if (by == nullptr || cell != 77 || skill != 234) {
		Check(false, "the Range cell, with the missile's owner and skill");
	}
	return range + lvl * levRange;
}

using Test = int32_t (*)(Unit*, Unit*) noexcept;
using Store = void (*)(Unit*, Unit*) noexcept;
// A standing missile of `life` frames over the units: hits on each
auto Stand(Test blocked, Store store, Bytes& missile, int life, std::vector<Bytes*> under) -> std::vector<int> {
	std::vector<int> hits(under.size());
	Keep(U(missile), nullptr);
	for (framesLeft = life - 1; framesLeft > 0; --framesLeft) {
		Put(gameBytes.data(), GameFrame, At<int32_t>(gameBytes.data(), GameFrame) + 1);
		for (size_t i = 0; i < under.size(); ++i) {
			if (blocked(U(missile), U(*under[i])) == 0) {
				store(U(missile), U(*under[i]));
				++hits[i];
				break;
			}
		}
	}
	return hits;
}
// The frames after a first hit until the missile may hit the unit again, with a hit on another unit between or without
auto Reopens(Bytes& missile, Bytes& unit, Bytes* between) -> int {
	table.clear();
	Keep(U(missile), nullptr);
	const int32_t start = At<int32_t>(gameBytes.data(), GameFrame);
	missiles::RememberHit(U(missile), U(unit));
	for (int32_t after = 1; after < 1000; ++after) {
		Put(gameBytes.data(), GameFrame, start + after);
		if (between != nullptr && after == 3) {
			missiles::RememberHit(U(missile), U(*between));
		}
		if (missiles::AlreadyHit(U(missile), U(unit)) == 0) {
			return after;
		}
	}
	return 0;
}
}  // namespace

int main() {
	nativeTest = reinterpret_cast<uint64_t>(&Last);
	nativeStore = reinterpret_cast<uint64_t>(&Keep);
	Bind(d2r::sig::HitDelayOpen, Open);
	Bind(d2r::sig::HitDelayAdd, Add);
	Bind(d2r::sig::MissileRecord, Row);
	Bind(d2r::sig::MissileSrvFrames, Frames);
	Bind(d2r::sig::MissileSkill, Skill);
	Bind(d2r::sig::MissileLevel, Level);
	Bind(d2r::sig::MissileOwner, Owner);
	Bind(d2r::sig::EvalMissileCalc, Eval);
	owner = U(a);
	uint32_t id = 1;
	for (Bytes* unit : {&a, &b, &missileBytes, &secondBytes}) {
		Put(unit->data(), UnitType, int32_t {id < 3 ? 1 : 3});
		Put(unit->data(), UnitIdField, id++);
		Put(unit->data(), UnitGame, gameBytes.data());
	}
	std::array<uint8_t, 0x40> data {}, secondData {};
	Put(missileBytes.data(), UnitData, data.data());
	Put(secondBytes.data(), UnitData, secondData.data());
	Put(row.data(), 0xbc, int32_t {77});
	Put(gameBytes.data(), GameFrame, int32_t {1000});
	row[0x24] = 1;  // LastCollide

	// An install that stops at any of the three calls leaves D2R's rule, whichever of them are in by then
	const auto in = [](auto* fn) { return std::find(redirected.begin(), redirected.end(), reinterpret_cast<uint64_t>(fn)) != redirected.end(); };
	char report[200] = "";
	for (failAt = 1; failAt <= 3; ++failAt) {
		redirected.clear();
		Check(!InstallMissileTargetHistory(nullptr, report, sizeof(report)) && redirected.size() == failAt - 1, "a redirect fails");
		const Store store = in(&missiles::RememberHit) ? missiles::RememberHit : Keep;
		for (const Test test : {Test {Last}, in(&missiles::AlreadyHit) ? Test {missiles::AlreadyHit} : Test {Last}}) {
			Check(Stand(test, store, missileBytes, 84, {&a}) == std::vector<int>({1}), "one unit alone is hit once, as in D2R");
			Check(Stand(test, store, missileBytes, 84, {&a, &b}) == std::vector<int>({42, 41}) && table.empty(), "two units as in D2R");
		}
	}
	failAt = 0;
	redirected.clear();
	Check(InstallMissileTargetHistory(nullptr, report, sizeof(report)) && redirected.size() == 3, "all three go in");
	Put(gameBytes.data(), GameFrame, int32_t {1000});

	// Fissure's crack: 84 frames, two monsters on it
	Check(Stand(Last, Keep, missileBytes, 84, {&a, &b}) == std::vector<int>({42, 41}), "D2R's one unit: A, B, A, B on every frame");
	Check(Stand(missiles::AlreadyHit, missiles::RememberHit, missileBytes, 84, {&a, &b}) == std::vector<int>({1, 1}),
	      "the crack hits each of the two once");
	Check(Stand(missiles::AlreadyHit, missiles::RememberHit, secondBytes, 84, {&a, &b}) == std::vector<int>({1, 1}),
	      "another crack hits them too");
	Check(table.size() == 4 && (table[0].key & 0x80000000u) != 0 && table[0].key != table[2].key, "one entry for each missile and unit");

	// PD2's time: hit frame + Range + level x LevRange, whatever the missile has left. A missile that lives on may hit again.
	for (int left : {5, 500}) {
		framesLeft = left;
		range = 90, levRange = 0;
		Check(Reopens(missileBytes, a, nullptr) == 90, "the last target is open again 90 frames after its hit, not before");
		Check(Reopens(missileBytes, a, &b) == 90, "and so with another target hit between");
		range = 20, levRange = 3, level = 7;
		Check(Reopens(missileBytes, a, nullptr) == 41, "the missile's level counts: 20 + 7 x 3");
		Check(Reopens(missileBytes, a, &b) == 41, "and so with another target hit between");
	}
	range = 30, levRange = 0;
	table.clear();
	Check(Stand(missiles::AlreadyHit, missiles::RememberHit, missileBytes, 100, {&a, &b}) == std::vector<int>({4, 4}),
	      "99 frames over two units with a range of 30: a hit on each every 30 frames");
	range = 0;
	Check(Reopens(missileBytes, a, nullptr) == 1, "no range: open on the next frame, as an event made for the same frame");
	range = 30;
	owner = nullptr;
	framesLeft = 12;
	Check(Reopens(missileBytes, a, nullptr) == 12, "without an owner the time the missile has left");
	owner = U(a);

	// A unit the missile was made to skip stays out until it hits another one, as in D2R
	table.clear();
	Keep(U(missileBytes), U(b));
	Check(missiles::AlreadyHit(U(missileBytes), U(b)) == 1 && missiles::AlreadyHit(U(missileBytes), U(a)) == 0, "the unit it was made on");
	missiles::RememberHit(U(missileBytes), U(a));
	Check(missiles::AlreadyHit(U(missileBytes), U(b)) == 0 && At<uint32_t>(data.data(), 0x24) == At<uint32_t>(a.data(), UnitIdField),
	      "the id of the last hit stays readable");

	// NextHit and plain rows keep D2R's rule
	table.clear();
	row[0x1b0] = 1;
	Stand(missiles::AlreadyHit, missiles::RememberHit, missileBytes, 10, {&a, &b});
	Check(table.empty(), "a row with NextHit keeps D2R's rule");
	row[0x1b0] = 0;
	row[0x24] = 0xfe;
	Stand(missiles::AlreadyHit, missiles::RememberHit, missileBytes, 10, {&a, &b});
	Check(table.empty(), "a row without LastCollide keeps D2R's rule");
	Keep(U(missileBytes), U(b));
	Check(missiles::AlreadyHit(U(missileBytes), U(b)) == 1 && missiles::AlreadyHit(U(missileBytes), U(a)) == 0,
	      "such a row still skips the last unit, and only that one");
}
