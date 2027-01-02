// A missile that passes through its targets hits each of them once (#3406): the server's test and store of the last target
// (missile/target_history.cpp) against D2R's own one-unit memory. D2R's functions and its Next Hit Delay table are fakes
// written from its code; the steps follow srvdo 1 (0x463100): one collision a frame, with the first unit the search takes.
#include "../core-rules/missile/target_history.cpp"

#include <array>
#include <cstdlib>
#include <tuple>
#include <vector>

auto missiles::MissileInt(const sigscan::Entry& getter, Unit* missile) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*) noexcept>(getter)(missile);
}
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

namespace {
using namespace d2r::rva;
std::array<uint8_t, missiles::GameHitDelays + 32> gameBytes {};
std::array<uint8_t, 0x200> row {};
using Bytes = std::array<uint8_t, 0x200>;
Bytes missileBytes {}, secondBytes {}, a {}, b {};
int32_t framesLeft = 0;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <class Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
auto U(Bytes& bytes) noexcept -> Unit* { return reinterpret_cast<Unit*>(bytes.data()); }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}

// 0x3bd580 / 0x3be5b0: one unit, kept in the missile; +0x20 / +0x24 of its data, here in the unit's own bytes
void Keep(Unit* missile, Unit* unit) noexcept { Put(missile, 0x1f0, unit != nullptr ? At<uint32_t>(unit, UnitIdField) : ~0u); }
auto Last(Unit* missile, Unit* unit) noexcept -> int32_t { return At<uint32_t>(missile, 0x1f0) == At<uint32_t>(unit, UnitIdField); }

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

using Test = int32_t (*)(Unit*, Unit*) noexcept;
using Store = void (*)(Unit*, Unit*) noexcept;
// A standing missile of `range` frames over the units: hits on each
auto Stand(Test blocked, Store store, Bytes& missile, int range, std::vector<Bytes*> under) -> std::vector<int> {
	std::vector<int> hits(under.size());
	Keep(U(missile), nullptr);
	for (framesLeft = range - 1; framesLeft > 0; --framesLeft) {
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
}  // namespace

int main() {
	missiles::g_lastTarget = Last;
	missiles::g_keepTarget = Keep;
	Bind(d2r::sig::HitDelayOpen, Open);
	Bind(d2r::sig::HitDelayAdd, Add);
	Bind(d2r::sig::MissileRecord, Row);
	Bind(d2r::sig::MissileSrvFrames, Frames);
	Bind(d2r::sig::MissileSkill, Skill);
	uint32_t id = 1;
	for (Bytes* unit : {&a, &b, &missileBytes, &secondBytes}) {
		Put(unit->data(), UnitType, int32_t {id < 3 ? 1 : 3});
		Put(unit->data(), UnitIdField, id++);
		Put(unit->data(), UnitGame, gameBytes.data());
	}
	Put(gameBytes.data(), GameFrame, int32_t {1000});
	row[0x24] = 1;  // LastCollide

	// Fissure's crack: 84 frames, two monsters on it
	Check(Stand(Last, Keep, missileBytes, 84, {&a, &b}) == std::vector<int>({42, 41}), "D2R's one unit: A, B, A, B on every frame");
	Check(Stand(missiles::AlreadyHit, missiles::RememberHit, missileBytes, 84, {&a, &b}) == std::vector<int>({1, 1}),
	      "the crack hits each of the two once");
	Check(Stand(missiles::AlreadyHit, missiles::RememberHit, secondBytes, 84, {&a, &b}) == std::vector<int>({1, 1}),
	      "another crack hits them too");
	Check(table.size() == 4 && (table[0].key & 0x80000000u) != 0 && table[0].key != table[2].key, "one entry for each missile and unit");
	Check(table[0].until == 1000 + 83 + 84, "the entry lasts as long as the missile");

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
