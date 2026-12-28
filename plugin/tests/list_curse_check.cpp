// Attract and Confuse follow PD2's curse slots and gate (#3974). D2R's NewStateList is played by a stand-in with its rules:
// a curse is refused on a unit with attract, and takes off the first curse list it finds.
#include "../core-rules/item/curses.cpp"

#include <array>
#include <cstdlib>
#include <map>
#include <vector>

namespace itemrules {
auto DataTables(uint32_t) noexcept -> const uint8_t* { return nullptr; }  // only Dark Pact asks
}
namespace pd2r::skills {
// curses.cpp asks this for a curse's first stat since #3919; Attract and Confuse name none
auto TargetStatValue(d2r::Game*, d2r::Unit*, int32_t, int32_t value) noexcept -> int32_t { return value; }
}

namespace {
using namespace d2r::rva;
constexpr int32_t StateAmplify = 9, StateConfuse = 59, StateNoCurse = 100, SkillAttract = 86, SkillConfuse = 81;

struct Curse {
	alignas(16) std::array<uint8_t, 0x100> bytes {};
	int32_t state = 0, frames = 0;
	std::map<int32_t, int32_t> stats;
};
std::array<uint8_t, 0x400> gameBytes {}, casterBytes {}, targetBytes {};
std::array<uint8_t, 0x1000> ownerBytes {};
Unit* caster = reinterpret_cast<Unit*>(casterBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
std::vector<Curse*> chain;  // newest first
int32_t extraCurses = 0, shorter = 0;

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
void SetBit(int32_t state, bool on) {
	auto* word = reinterpret_cast<uint32_t*>(ownerBytes.data() + ListOwnerStates + (state >> 5) * 4);
	*word = on ? *word | 1u << (state & 31) : *word & ~(1u << (state & 31));
}
auto HasState(Unit*, int32_t state) noexcept -> uint32_t {
	return *reinterpret_cast<uint32_t*>(ownerBytes.data() + ListOwnerStates + (state >> 5) * 4) >> (state & 31) & 1u;
}
void Link() {
	Put(ownerBytes.data(), ListOwnerFirst, chain.empty() ? nullptr : chain[0]->bytes.data());
	for (size_t i = 0; i < chain.size(); ++i) {
		Put(chain[i]->bytes.data(), ListNext, i + 1 < chain.size() ? chain[i + 1]->bytes.data() : nullptr);
	}
}
auto Find(int32_t state) -> Curse* {
	for (Curse* c : chain) {
		if (c->state == state) {
			return c;
		}
	}
	return nullptr;
}
auto Of(void* list) -> Curse* {
	for (Curse* c : chain) {
		if (c->bytes.data() == list) {
			return c;
		}
	}
	return nullptr;
}
auto StateList(Unit*, int32_t state) noexcept -> uint8_t* { Curse* c = Find(state); return c != nullptr ? c->bytes.data() : nullptr; }
auto IsCurse(uint32_t, int32_t state) noexcept -> uint32_t { return state != StateNoCurse ? 1 : 0; }
auto StatValue(Unit* unit, int32_t stat, int32_t) noexcept -> int32_t {
	if (unit == caster) {
		return stat == StatMaxCurses ? extraCurses : 0;
	}
	int32_t sum = stat == StatCurseDuration ? shorter : 0;
	for (Curse* c : chain) {
		sum += c->stats[stat];
	}
	return sum;
}
auto ListValue(uint32_t, void* list, int32_t stat, int32_t) noexcept -> int32_t {
	Curse* c = Of(list);
	return c != nullptr ? c->stats[stat] : stat == StatCurseDuration ? shorter : 0;
}
void SetStat(uint32_t, void* list, int32_t stat, int32_t value, int32_t) noexcept { Of(list)->stats[stat] = value; }
void SetUnit(Unit*, uint32_t stat, int32_t value, uint32_t) noexcept {
	if (stat == StatCurseDuration) {
		shorter = value;
	}
}
// D2R's 0x433d20
auto NewList(d2r::StateListRequest* r) noexcept -> void* {
	const bool curse = IsCurse(0, r->state) != 0;
	int32_t frames = r->frames;
	if (curse) {
		if (shorter >= 100 || HasState(target, StateAttract) != 0) {
			return nullptr;
		}
		frames -= frames * shorter / 100;
	}
	for (size_t i = 0; i < chain.size(); ++i) {
		const bool cursed = (At<uint32_t>(chain[i]->bytes.data(), ListFlags) & ListFlagCurse) != 0;
		if (curse ? cursed : chain[i]->state == r->state) {
			SetBit(chain[i]->state, false);
			delete chain[i];
			chain.erase(chain.begin() + static_cast<ptrdiff_t>(i));
			break;
		}
	}
	auto* made = new Curse;
	made->state = r->state;
	made->frames = frames;
	Put(made->bytes.data(), ListFlags, static_cast<uint32_t>(ListFlagTimed | (curse ? ListFlagCurse : 0)));
	chain.insert(chain.begin(), made);
	SetBit(r->state, true);
	Link();
	return made->bytes.data();
}

auto Cast(int32_t skill, int32_t state) -> void* {
	d2r::StateListRequest r {caster, target, skill, 1, 200, -1, 0, state, nullptr};
	return CurseList(&r);
}
void Start(int32_t extra, int32_t first) {
	for (Curse* c : chain) {
		SetBit(c->state, false);
		delete c;
	}
	chain.clear();
	Link();
	extraCurses = extra;
	shorter = 0;
	d2r::StateListRequest r {caster, target, 66, 1, 200, -1, 0, first, nullptr};
	NewList(&r);
}
}  // namespace

int main() {
	Bind(d2r::sig::UnitStateList, StateList);
	Bind(d2r::sig::UnitStat, StatValue);
	Bind(d2r::sig::StateIsCurse, IsCurse);
	Bind(d2r::sig::SetListStat, SetStat);
	Bind(d2r::sig::ListStatValue, ListValue);
	Bind(d2r::sig::UnitHasState, HasState);
	Bind(d2r::sig::SetUnitStat, SetUnit);
	Bind(d2r::sig::NewStateList, NewList);
	Put(targetBytes.data(), UnitListOwner, ownerBytes.data());
	Put(targetBytes.data(), UnitType, int32_t {1});
	Put(targetBytes.data(), UnitGame, gameBytes.data());
	Put(ownerBytes.data(), ListOwnerMark, int32_t {-1});

	Start(0, StateAmplify);
	Check(Cast(SkillConfuse, StateConfuse) != nullptr && Find(StateConfuse) != nullptr && Find(StateAmplify) == nullptr,
	      "without an extra curse, Confuse replaces Amplify Damage");
	Start(1, StateAmplify);
	Check(Cast(SkillConfuse, StateConfuse) != nullptr && Find(StateConfuse) != nullptr && Find(StateAmplify) != nullptr,
	      "with an extra curse, Confuse joins Amplify Damage");
	Check(StatValue(target, StatCurseSlots, 0) == 2, "the new curse keeps the caster's two slots");
	Check(Cast(SkillAttract, StateAttract) != nullptr && chain.size() == 2 && Find(StateAmplify) == nullptr,
	      "a third curse takes the oldest one's place");
	Start(1, StateAmplify);
	Check(Cast(SkillAttract, StateAttract) != nullptr && Find(StateAttract) != nullptr && Find(StateAmplify) != nullptr,
	      "with an extra curse, Attract joins Amplify Damage");
	Start(1, StateAttract);
	Check(Cast(SkillConfuse, StateConfuse) != nullptr && Find(StateConfuse) != nullptr && Find(StateAttract) != nullptr &&
	          HasState(target, StateAttract) != 0,
	      "Confuse lands on a monster under Attract, which stays");
	Start(0, StateAttract);
	Check(Cast(SkillConfuse, StateConfuse) != nullptr && Find(StateAttract) == nullptr && HasState(target, StateAttract) == 0,
	      "without an extra curse it replaces Attract");
	Start(0, StateAmplify);
	shorter = 50;
	Check(Cast(SkillConfuse, StateConfuse) != nullptr && Find(StateConfuse)->frames == 100 && shorter == 50,
	      "50% shorter curses halve Confuse once");
	shorter = 100;
	Check(Cast(SkillAttract, StateAttract) == nullptr && Find(StateConfuse) != nullptr,
	      "100% refuses the curse and leaves the target's own alone");
	Start(0, StateAmplify);
	Check(Cast(SkillConfuse, StateNoCurse) != nullptr && Find(StateNoCurse) != nullptr && Find(StateAmplify) != nullptr,
	      "a state that is no curse goes to D2R as it is");
}
