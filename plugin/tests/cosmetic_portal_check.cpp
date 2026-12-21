#include "cosmetics/portal.h"
#include "cosmetics/choices.h"

using namespace pd2::portal;

static_assert(Variant(-1, 3) == 0 && Variant(0, 3) == 0 && Variant(1, 3) == 0);
static_assert(Variant(2, 2) == 0 && Variant(2, 3) == 0 && Variant(2, VariantCount) == 0);  // retired Angelic (#3537)
static_assert(Variant(3, 3) == 0 && Variant(255, 3) == 0 && Variant(258, 3) == 0);
static_assert(Next(0, 0) == 0 && Next(1, 0) == 1);  // native gold stays D2R's
static_assert(Next(0, RetiredVariant) == 0 && Next(1, RetiredVariant) == 1);  // never set
static_assert(Next(RetiredVariant, 0) == 0 && Next(RetiredVariant, 1) == 0);  // a stale state is cleared

static_assert(Variant(3, 4) == 0 && Variant(4, 3) == 0 && Variant(4, 4) == InvaderVariant);
static_assert(Next(RetiredVariant, InvaderVariant) == InvaderVariant && Next(InvaderVariant, RetiredVariant) == 0);
static_assert(Next(InvaderVariant, 0) == 0);

int main() {
	using namespace pd2::persistence;
	pd2::playtime::CosmeticChoices choices;
	char display[sizeof(choices.Message)];
	choices.Update(AuraChoice{4, 0, true}, std::nullopt, FootstepsChoice{});
	if (choices.aura != 4 || choices.portal != -1 || !choices.refresh ||
	    choices.Display(display) != sizeof("aura-display 4") ||
	    std::string_view(display) != "aura-display 4") return 2;
	choices.Update(AuraChoice{4}, PortalChoice{PortalChoice::Blue}, FootstepsChoice{FootstepsChoice::Chronicle, true});
	if (choices.refresh || choices.Display(display) != sizeof("aura-display 4 3 0") ||
	    std::string_view(display) != "aura-display 4 3 0" || choices.footsteps != FootstepsChoice::Chronicle ||
	    !choices.footstepsStored) return 3;
	choices.Update(AuraChoice{6}, std::nullopt, FootstepsChoice{});
	if (!choices.refresh || choices.portal != PortalChoice::Blue || choices.aura != 6) return 4;
	choices.Update(std::nullopt, PortalChoice{0}, std::nullopt);
	if (!choices.refresh || choices.portal != 0 || choices.aura != 6) return 5;
	choices.Update(std::nullopt, PortalChoice{PortalChoice::Invader, true}, FootstepsChoice{});
	if (choices.Display(display) != sizeof("aura-display 6 4 0") || std::string_view(display) != "aura-display 6 4 0") return 7;
	choices.Update(std::nullopt, std::nullopt, FootstepsChoice{FootstepsChoice::Genesis, true, true});
	if (choices.Display(display) != sizeof(display) ||
	    choices.DisplayedFootsteps(display, sizeof(display)) != FootstepsChoice::Genesis ||
	    std::string_view(display) != "aura-display 6 4 0 1") return 10;
	display[19] = '3';
	if (choices.DisplayedFootsteps(display, sizeof(display)) != 0) return 11;
	choices.Update(std::nullopt, std::nullopt, FootstepsChoice{});
	if (choices.DisplayedFootsteps(display, choices.Display(display)) != -1) return 12;
	using pd2::playtime::AcceptGuestPortal;
	const int guest = display[15] - '0';
	if (!AcceptGuestPortal(guest, true) || AcceptGuestPortal(guest, false) ||
	    Variant(guest, VariantCount) != InvaderVariant || AcceptGuestPortal(5, true)) return 8;
	for (int c : {PortalChoice::Follow, PortalChoice::Chronicle, PortalChoice::Blue})
		if (!AcceptGuestPortal(c, true) || !AcceptGuestPortal(c, false)) return 9;
	// #3537: a guest's stale retired Angelic display is refused in both modes, and no grant reopens it
	if (AcceptGuestPortal(PortalChoice::Retired, true) || AcceptGuestPortal(PortalChoice::Retired, false) ||
	    PortalChoice{.invader = true}.Allows(PortalChoice::Retired)) return 13;
	choices = {};
	choices.Update(std::nullopt, PortalChoice{}, FootstepsChoice{});
	if (choices.portal != PortalChoice::Follow || choices.Display(display) != 0) return 6;
	for (int choice = -1; choice <= 256; ++choice) {
		const int index = Variant(choice, VariantCount);
		if (index < 0 || index >= VariantCount) return 1;
	}
	return 0;
}
