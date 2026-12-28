// Clay Golem's slow skips the prime evils (#3988), with D2R's NewStateList and monstats lookup replaced by host probes.
#include "../core-rules/skill/clay_golem_slow.cpp"

#include <array>
#include <cstdlib>

namespace {
constexpr int32_t PrimeEvil = 242, Zombie = 5, StateSlowed = 24;
std::array<uint8_t, 0x400> golemBytes {}, strikerBytes {}, primeRow {}, plainRow {};
Unit* golem = reinterpret_cast<Unit*>(golemBytes.data());
Unit* striker = reinterpret_cast<Unit*>(strikerBytes.data());
d2r::StateListRequest* made = nullptr;  // the request D2R's NewStateList got
int list = 0;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
auto Record(uint32_t, int32_t id) noexcept -> const uint8_t* {
	return id == PrimeEvil ? primeRow.data() : id == Zombie ? plainRow.data() : nullptr;
}
auto NewList(d2r::StateListRequest* request) noexcept -> void* {
	made = request;
	return &list;
}
// The list event 27 gets for a striker of this type and class
auto Struck(int32_t type, int32_t classId) noexcept -> void* {
	made = nullptr;
	Put(striker, d2r::rva::UnitType, type);
	Put(striker, d2r::rva::UnitClassId, classId);
	d2r::StateListRequest request {golem, striker, 0, 0, 1500, -1, -25, StateSlowed, nullptr};
	void* answer = SlowList(&request);
	Check(made == nullptr || made == &request, "D2R's own request goes on unchanged");
	return answer;
}
}  // namespace

// The part of core-rules the rule's install calls
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

int main() {
	using namespace d2r::rva;
	d2r::sig::MonStatsRecord.address = reinterpret_cast<uint64_t>(&Record);
	d2r::sig::MonStatsRecord.state = sigscan::State::Ok;
	d2r::api.unitDataFlag = [](Unit*) noexcept -> uint8_t { return 0; };
	g_newList = NewList;
	Put(primeRow.data(), MonFlags, uint32_t {MonPrimeEvil});

	Check(Struck(UnitMonster, PrimeEvil) == nullptr && made == nullptr, "a prime evil that strikes the golem is not slowed");
	Check(Struck(UnitMonster, Zombie) == &list, "any other monster is");
	Check(Struck(UnitMonster, 9999) == &list, "a monster with no monstats row keeps D2R's rule");
	Check(Struck(0, PrimeEvil) == &list, "a player's class number is not read as a monster's");
	return 0;
}
