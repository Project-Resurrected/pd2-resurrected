#include "maps/entrance_look.h"
#include "cosmetics/portal.h"

#include <type_traits>

using namespace entrance_look;
using pd2::persistence::PortalChoice;

static_assert(std::is_trivially_copyable_v<Looks> && sizeof(Looks) <= 224);  // one message, even for older loaders
static_assert(Variants == pd2::portal::VariantCount && Invader == pd2::portal::InvaderVariant);

// the opener's stat 364: gold and Black Invader carry over; blue, Angelic, none and anything unknown stay stock red
static_assert(OpenerVariant(true, Gold) == Gold && OpenerVariant(true, Invader) == Invader);
static_assert(OpenerVariant(true, 0) == 0 && OpenerVariant(true, pd2::portal::Angelic) == 0);
static_assert(OpenerVariant(false, Invader) == 0 && OpenerVariant(true, Variants) == 0);
static_assert(OpenerVariant(true, -1) == 0 && OpenerVariant(true, 255) == 0);
static_assert(OpenerVariant(true, pd2::portal::Variant(PortalChoice::Invader, Variants)) == Invader);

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
	looks.Record(Map, pd2::portal::Angelic);
	if (looks.count != 0) return false;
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
	bad.entries[1].variant = pd2::portal::Angelic;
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

int main() { return Host() && Guest() ? 0 : 1; }
