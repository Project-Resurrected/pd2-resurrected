#include "maps/entrance_look.h"
#include "cosmetics/portal.h"

#include "sig.h"

#include <cstring>
#include <string>
#include <type_traits>

using namespace entrance_look;
using pd2::persistence::PortalChoice;

static_assert(std::is_trivially_copyable_v<Looks> && sizeof(Looks) <= 224);  // one message, even for older loaders
static_assert(Variants == pd2::portal::VariantCount && Invader == pd2::portal::InvaderVariant && Retired == pd2::portal::RetiredVariant);

// the opener's stat 364: gold and Black Invader carry over; blue, none, the retired Angelic (#3537) and anything unknown stay stock red
static_assert(OpenerVariant(true, Gold) == Gold && OpenerVariant(true, Invader) == Invader);
static_assert(OpenerVariant(true, Retired) == 0 && OpenerVariant(true, 0) == 0);
static_assert(OpenerVariant(true, pd2::portal::Variant(PortalChoice::Blue, Variants)) == 0);
static_assert(pd2::portal::Variant(PortalChoice::Retired, Variants) == 0);
static_assert(OpenerVariant(false, Invader) == 0 && OpenerVariant(true, Variants) == 0);
static_assert(OpenerVariant(true, -1) == 0 && OpenerVariant(true, 255) == 0);
static_assert(OpenerVariant(true, pd2::portal::Variant(PortalChoice::Invader, Variants)) == Invader);
// #3541: Archangel's Wake carries over too
static_assert(Wake == pd2::portal::WakeVariant && OpenerVariant(true, Wake) == Wake && OpenerVariant(false, Wake) == 0);
static_assert(OpenerVariant(true, pd2::portal::Variant(PortalChoice::Wake, Variants)) == Wake);

static_assert(OpeningVariant(true, Wake, false) == 0 && OpeningVariant(true, Wake, true) == Wake);
static_assert(OpeningVariant(false, Wake, true) == 0 && OpeningVariant(true, Gold, false) == Gold);
static_assert(OpeningVariant(true, Invader, false) == Invader && OpeningVariant(true, Retired, true) == 0);

constexpr int32_t Map = 177, Other = 150;

constexpr auto Host() -> bool {
	Looks looks;
	looks.Record(Map, Invader);
	looks.Record(Other, 0);  // unequipped: nothing stored
	looks.Record(0, Gold);
	if (looks.count != 1 || looks.Lookup(Harrogath, Map) != Invader || looks.Lookup(Harrogath, Other) != 0) return false;
	// only the entrance in town: its linked return portal (in the map, to Harrogath) and a red portal inside the map
	// that leads back to the map level keep stock red, as does any other red portal from town
	if (looks.Lookup(Map, Harrogath) != 0 || looks.Lookup(Map, Map) != 0 || looks.Lookup(200, Map) != 0) return false;
	if (looks.Lookup(Harrogath, 39) != 0 || looks.Lookup(Harrogath, 133) != 0) return false;
	looks.Record(Map, Gold);  // the newest opening to a level wins
	if (looks.count != 1 || looks.Lookup(Harrogath, Map) != Gold) return false;
	looks.Forget(Map);  // a failed opening leaves nothing behind
	if (looks.count != 0 || looks.Lookup(Harrogath, Map) != 0) return false;
	looks.Record(Map, Variants);
	if (looks.count != 0) return false;
	looks.Record(Map, Retired);  // a stale retired look records nothing
	if (looks.count != 0 || looks.Lookup(Harrogath, Map) != 0) return false;
	for (int32_t level = 137; level < 137 + Capacity + 2; ++level) looks.Record(level, Gold);
	return looks.count == Capacity && !looks.Lookup(Harrogath, 137) && !looks.Lookup(Harrogath, 138) &&
	       looks.Lookup(Harrogath, 137 + Capacity + 1) == Gold;
}
static_assert(Host());

constexpr auto Guest() -> bool {
	Looks host;
	host.Record(Map, Invader);
	host.Record(Other, Gold);
	Looks guest;  // a late joiner, or a guest re-entering town: the records stay for the game
	if (!guest.Accept(host) || guest.Lookup(Harrogath, Map) != Invader || guest.Lookup(Harrogath, Other) != Gold) return false;
	Looks bad = host;
	bad.entries[0].variant = Variants;
	if (guest.Accept(bad) || guest.count != 2) return false;  // refused whole, the old copy stays
	bad = host;
	bad.entries[1].variant = 0;
	if (guest.Accept(bad)) return false;
	bad = host;
	bad.entries[1].level = bad.entries[0].level;
	if (guest.Accept(bad)) return false;
	bad = host;
	bad.count = Capacity + 1;
	if (guest.Accept(bad)) return false;
	bad = host;
	bad.entries[2] = {Map + 1, Gold};  // past count
	if (guest.Accept(bad)) return false;
	bad = {};
	bad.entries[0] = {0, Gold};
	bad.count = 1;
	if (guest.Accept(bad)) return false;
	return guest.Accept(Looks {}) && guest.count == 0 && guest.Lookup(Harrogath, Map) == 0;  // a new game
}
static_assert(Guest());

// a guest's entrance built before its record: kept until the record comes, retried while its effect loads, dropped
// when stale; one slot per entity, the oldest replaced when full
constexpr auto Lateness() -> bool {
	Lates lates;
	lates.Add({0, 1, Map, 0});
	if (!lates.Empty()) return false;
	lates.Add({0x100001, 32, Map, 10});
	lates.Add({0x100001, 32, Map, 20});  // the same entity again
	lates.Add({0x100002, 33, Other, 10});
	Looks looks;
	int visits = 0;
	lates.Take(looks, 100, [&](const auto&, int) { ++visits; return true; });
	if (visits || lates.Empty()) return false;  // no record yet: kept
	looks.Record(Map, Invader);
	lates.Take(looks, 100, [&](const auto& late, int variant) { ++visits; return late.unit == 32 && variant == Invader && false; });
	if (visits != 1) return false;  // not loaded: kept for a later try
	lates.Take(looks, 100, [&](const auto&, int) { ++visits; return true; });
	if (visits != 2) return false;
	lates.Take(looks, 100, [&](const auto&, int) { ++visits; return true; });
	if (visits != 2 || lates.Empty()) return false;  // applied once; the other entrance still waits
	lates.Take(looks, 10 + Lates::MaxAge + 1, [&](const auto&, int) { ++visits; return true; });
	if (visits != 2 || !lates.Empty()) return false;  // stale: dropped unseen
	for (uint32_t i = 1; i <= Capacity + 1; ++i) lates.Add({i, i, Map, i});
	int seen = 0;
	bool first = false;
	looks.Record(Map, Gold);
	lates.Take(looks, 100, [&](const auto& late, int) { ++seen; first |= late.entity == 1; return true; });
	return seen == Capacity && !first && lates.Empty();
}
static_assert(Lateness());

// A guest's entrances set up before LocalPlayerReady survive it and take the host's record that arrives after; GameLeft
// drops them, so the next game never applies the last game's entrances or looks.
constexpr auto Lifecycle() -> bool {
	Looks looks;
	Lates lates;
	auto session = [&](bool ready) {
		if (ClearsOn(ready)) looks = {}, lates = {};
	};
	session(false);  // GameLeft of an earlier game
	lates.Add({7, 32, Map, 10});  // the town's entrance, set up while joining
	session(true);  // LocalPlayerReady
	looks.Record(Map, Invader);  // the host's records, sent on Hello
	int applied = 0;
	lates.Take(looks, 20, [&](const Late& late, int variant) { applied += late.unit == 32 && variant == Invader; return true; });
	if (applied != 1) return false;
	lates.Add({8, 33, Map, 30});  // re-entry before the game ends
	session(false);  // GameLeft
	looks.Record(Map, Gold);  // the next game's host record for the same map level
	lates.Take(looks, 40, [&](const Late&, int) { ++applied; return true; });
	return applied == 1 && lates.Empty() && looks.count == 1;
}
static_assert(Lifecycle());

// The HD block signatures through the real scanner: each parses within sigscan::MaxPattern (the whole 394-byte block
// does not, which turned the hook off at startup), Head finds only the stock copy, and Tail lines up at TailOffset.
auto Signatures() -> bool {
	uint8_t head[sigscan::MaxPattern], tail[sigscan::MaxPattern], registry[sigscan::MaxPattern];
	bool headFixed[sigscan::MaxPattern], tailFixed[sigscan::MaxPattern], fixed[sigscan::MaxPattern];
	const int headSize = sigscan::Parse(Head, head, headFixed), tailSize = sigscan::Parse(Tail, tail, tailFixed);
	if (headSize != TailOffset || tailSize <= 0 || headSize + tailSize != BlockSize) return false;
	if (sigscan::Parse(RegistryCalls, registry, fixed) <= 0) return false;
	if (sigscan::Parse((std::string(Head) + " " + Tail).c_str(), registry, fixed) != -1) return false;
	static uint8_t image[0x1000];
	constexpr size_t At = 0x400, Decoy = 0x100;
	std::memcpy(image + At, head, headSize);
	std::memcpy(image + At + TailOffset, tail, tailSize);
	std::memcpy(image + Decoy, head, headSize);
	image[Decoy + 12] ^= 1;  // a red portal test for another class: not the block
	size_t first = 0;
	if (sigscan::Find(image, sizeof(image), Head, &first) != 1 || first != At) return false;
	for (int i = 0; i < tailSize; ++i) {
		if (tailFixed[i] && image[first + TailOffset + i] != tail[i]) return false;
	}
	return image[At + 12] == 0x3b && headFixed[12];  // the class 60 test is a fixed byte
}

int main() { return Host() && Guest() && Lateness() && Lifecycle() && Signatures() ? 0 : 1; }
