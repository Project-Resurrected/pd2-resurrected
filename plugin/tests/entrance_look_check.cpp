#include "maps/entrance_look.h"
#include "cosmetics/portal.h"

#include "sig.h"

#include <cstring>
#include <string>
#include <type_traits>

using namespace entrance_look;
using pd2::persistence::PortalChoice;

static_assert(std::is_trivially_copyable_v<Looks> && sizeof(Looks) == 4 + Capacity * 24);  // one message, far below the SDK's 4096 bytes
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

// #3603: the opener's name travels with the look, whole or not at all
constexpr auto Openers() -> bool {
	if (OpenerOf("Alpha")[4] != 'a' || OpenerOf("Alpha")[5] || OpenerOf("FifteenLetterss")[14] != 's') return false;
	if (OpenerOf("SixteenLettersss") != Opener {} || OpenerOf("") != Opener {}) return false;
	Looks looks;
	looks.Record(Map, Wake, OpenerOf("Alpha"));
	Opener opener {};
	if (looks.Lookup(Harrogath, Map, &opener) != Wake || opener != OpenerOf("Alpha")) return false;
	Looks bad = looks, guest;
	bad.entries[0].opener.back() = 'x';  // no terminator
	if (guest.Accept(bad)) return false;
	bad = looks;
	bad.entries[1].opener[0] = 'x';  // past count
	if (guest.Accept(bad) || !guest.Accept(looks) || guest.Lookup(Harrogath, Map, &opener) != Wake) return false;
	// a portal once shown keeps its look, for that opener and unit only, and only while it is remembered
	Shown shown;
	shown.Add({40, OpenerOf("Alpha")});
	shown.Add({41, {}});
	if (!shown.Has({40, OpenerOf("Alpha")}) || shown.Has({40, OpenerOf("Beta")}) || shown.Has({42, OpenerOf("Alpha")}) || shown.Has({41, {}}) ||
	    shown.Has({0, {}})) return false;
	for (uint32_t u = 100; u < 100 + shown.portals.size(); ++u) shown.Add({u, OpenerOf("Alpha")});
	return !shown.Has({40, OpenerOf("Alpha")}) && shown.Has({100, OpenerOf("Alpha")});
}
static_assert(Openers());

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

// a portal built before its record or its opener's proof: kept until the look can be drawn, dropped when stale; one slot
// per entity, the oldest replaced when full
constexpr auto Lateness() -> bool {
	Lates lates;
	const auto waits = [&](uint32_t entity) {
		for (const auto& late : lates.slots)
			if (entity && late.entity == entity) return true;
		return false;
	};
	lates.Add({0, 1, Map, 0});
	if (!lates.Empty()) return false;
	lates.Add({0x100001, 32, Map, 10});
	lates.Add({0x100001, 32, Map, 20});  // the same entity again
	lates.Add({0x100002, 33, 0, 10});    // a town portal
	lates.Expire(10 + Lates::MaxAge);
	if (!waits(0x100001) || !waits(0x100002)) return false;
	lates.Expire(11 + Lates::MaxAge);
	if (!waits(0x100001) || waits(0x100002)) return false;  // stale: dropped
	lates.Remove(0x100001);  // applied
	if (!lates.Empty()) return false;
	for (uint32_t i = 1; i <= Capacity + 1; ++i) lates.Add({i, i, Map, i});
	return !waits(1) && waits(2) && waits(Capacity + 1);
}
static_assert(Lateness());

// A guest's entrances set up before LocalPlayerReady survive it and take the host's record that arrives after; GameLeft
// drops them, so the next game never applies the last game's entrances or looks.
static_assert(!ClearsOn(true) && ClearsOn(false));

// The HD block signatures through the real scanner: each parses within sigscan::MaxPattern (the whole 394-byte block
// does not, which turned the hook off at startup), Head finds only the stock copy, and Tail lines up at TailOffset.
auto Signatures() -> bool {
	uint8_t head[sigscan::MaxPattern], tail[sigscan::MaxPattern], close[sigscan::MaxPattern];
	bool headFixed[sigscan::MaxPattern], tailFixed[sigscan::MaxPattern], fixed[sigscan::MaxPattern];
	const int headSize = sigscan::Parse(Head, head, headFixed), tailSize = sigscan::Parse(Tail, tail, tailFixed);
	if (headSize != TailOffset || tailSize <= 0 || headSize + tailSize != BlockSize) return false;
	// the frame step's end: the call taken over sits between calls the loot filter checks, all five bytes clear of them (#3633)
	if (sigscan::Parse(FrameClose, close, fixed) <= 25 || close[WaitCall] != 0xe8 || fixed[WaitCall + 1]) return false;
	for (const int call : FilterCalls)
		if (close[call] != 0xe8 || fixed[call + 1] || (WaitCall < call + 5 && call < WaitCall + 5)) return false;
	if (sigscan::Parse((std::string(Head) + " " + Tail).c_str(), close, fixed) != -1) return false;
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

int main() { return Host() && Guest() && Openers() && Lateness() && Signatures() ? 0 : 1; }
