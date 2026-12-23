// Slow's hide/re-show around nested hit dispatches (#2004), and its restore after a node is replaced mid-dispatch (#2849).
#include "../core-rules/skill/slow_prime_evil.cpp"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
std::array<uint8_t, 0x200> attacker {}, primeEvil {}, plain {}, gameBytes {}, primeRow {}, plainRow {};
std::array<uint8_t, 0x40> slowNode {};
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
auto Record(uint32_t, int32_t id) noexcept -> const uint8_t* { return id == 1 ? primeRow.data() : plainRow.data(); }
std::array<uint8_t, 0x40> spare {};  // another slow registration
auto Event(const std::array<uint8_t, 0x40>& n = slowNode) -> uint16_t { return At<uint16_t>(n.data(), d2r::rva::EventNodeEvent); }
void Slow(std::array<uint8_t, 0x40>& n, uint8_t* next = nullptr) {
	n = {};
	Put(n.data(), d2r::rva::EventNodeEvent, uint16_t {5});
	Put(n.data(), d2r::rva::EventNodeStat, int32_t {StatSlow});
	Put(n.data(), d2r::EventNodeLayer, uint16_t {7});
	Put(n.data(), d2r::EventNodeHandler, uint64_t {0xaaaa});
	Put(n.data(), d2r::rva::EventNodeNext, next);
}
}  // namespace

int main() {
	using namespace d2r::rva;
	d2r::sig::MonStatsRecord.address = reinterpret_cast<uint64_t>(&Record);
	d2r::sig::MonStatsRecord.state = sigscan::State::Ok;
	auto* game = reinterpret_cast<Game*>(gameBytes.data());
	auto* unit = reinterpret_cast<Unit*>(attacker.data());
	auto* prime = reinterpret_cast<Unit*>(primeEvil.data());
	auto* other = reinterpret_cast<Unit*>(plain.data());
	for (auto* u : {prime, other}) {
		Put(u, UnitType, int32_t {UnitMonster});
	}
	Put(prime, UnitClassId, int32_t {1});
	Put(primeRow.data(), MonFlags, uint32_t {MonPrimeEvil});
	Put(unit, UnitEventNodes, slowNode.data());
	const uint16_t hidden = 0x05ff;

	Slow(slowNode);
	SlowNodes outer, inner;
	SlowPrimeEvilBegin(game, 5, unit, prime, outer);
	Check(Event() == hidden && (Event() & 0xff) != 5, "a prime evil hides the slow node from a byte or word compare");
	SlowPrimeEvilBegin(game, 5, unit, other, inner);
	Check(Event() == 5, "a nested splash on another monster shows it again");
	SlowPrimeEvilEnd(inner);
	Check(Event() == hidden, "the nested end hides it for the rest of the prime evil's dispatch");
	SlowPrimeEvilEnd(outer);
	Check(Event() == 5, "the outer end shows it");

	// The nested dispatch frees the node and registers Slow again at the same address, same stat, layer and handler
	Slow(slowNode);
	SlowPrimeEvilBegin(game, 5, unit, prime, outer);
	SlowPrimeEvilBegin(game, 5, unit, other, inner);
	Slow(slowNode);
	SlowPrimeEvilEnd(inner);
	Check(Event() == hidden, "a registration made mid-dispatch is hidden from the prime evil like any slow node");
	SlowPrimeEvilEnd(outer);
	Check(Event() == 5, "and shown at the outer end, not left hidden (#2849)");

	// A second Slow registration appears before another prime-evil hit by the same attacker.
	Slow(slowNode);
	SlowPrimeEvilBegin(game, 5, unit, prime, outer);
	Slow(spare);
	Put(slowNode.data(), EventNodeNext, spare.data());
	SlowPrimeEvilBegin(game, 5, unit, prime, inner);
	Check(Event() == hidden && Event(spare) == hidden, "a nested prime hit hides newly registered Slow");
	SlowPrimeEvilEnd(inner);
	Check(Event() == hidden && Event(spare) == hidden, "both Slow nodes stay hidden through the inner end");
	SlowPrimeEvilEnd(outer);
	Check(Event() == 5 && Event(spare) == 5, "both nodes end on event 5");
	Put(slowNode.data(), EventNodeNext, static_cast<uint8_t*>(nullptr));

	// The node is unlinked during the dispatch: nothing is written to it
	Slow(slowNode);
	SlowPrimeEvilBegin(game, 5, unit, prime, outer);
	Put(unit, UnitEventNodes, static_cast<uint8_t*>(nullptr));
	SlowPrimeEvilEnd(outer);
	Check(Event() == hidden, "an unlinked node is not written (#2849)");
	Put(unit, UnitEventNodes, slowNode.data());

	// A nested hit by another attacker on a plain target leaves this unit's hidden nodes alone
	Slow(slowNode);
	std::array<uint8_t, 0x200> second {};
	auto* attacker2 = reinterpret_cast<Unit*>(second.data());
	Slow(spare);
	Put(attacker2, UnitEventNodes, spare.data());
	SlowPrimeEvilBegin(game, 5, unit, prime, outer);
	SlowPrimeEvilBegin(game, 5, attacker2, other, inner);
	SlowPrimeEvilEnd(inner);
	Check(Event() == hidden && Event(spare) == 5, "another attacker's splash changes neither unit");
	SlowNodes splash;
	SlowPrimeEvilBegin(game, 5, attacker2, prime, inner);
	SlowPrimeEvilBegin(game, 5, unit, other, splash);
	Check(Event() == 5 && Event(spare) == hidden, "a splash finds its outer scope across another attacker");
	SlowPrimeEvilEnd(splash);
	SlowPrimeEvilEnd(inner);
	Check(Event() == hidden && Event(spare) == 5, "each attacker restores its own Slow nodes");
	SlowPrimeEvilBegin(game, 6, unit, prime, inner);  // a nested missile hit: event 6 nodes only
	SlowPrimeEvilEnd(inner);
	SlowPrimeEvilEnd(outer);
	Check(Event() == 5, "a nested event 6 dispatch leaves the event 5 node to its own end");
	return 0;
}
