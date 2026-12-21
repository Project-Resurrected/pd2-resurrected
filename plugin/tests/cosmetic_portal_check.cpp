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
// #3541: Archangel's Wake is choice 5 and variant 4, after Black Invader; the host sets and clears it
static_assert(Variant(5, VariantCount) == WakeVariant && Variant(5, WakeVariant) == 0 && WakeVariant == VariantCount - 1);
static_assert(Next(0, WakeVariant) == WakeVariant && Next(InvaderVariant, WakeVariant) == WakeVariant);
static_assert(Next(WakeVariant, 0) == 0 && Next(WakeVariant, 1) == 0 && Next(WakeVariant, InvaderVariant) == InvaderVariant);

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
	if (choices.Display(display) != choices.FootstepsSize ||
	    choices.DisplayedFootsteps(display, choices.FootstepsSize) != FootstepsChoice::Genesis ||
	    std::string_view(display) != "aura-display 6 4 0 1") return 10;
	display[19] = '3';
	if (choices.DisplayedFootsteps(display, choices.FootstepsSize) != 0) return 11;
	choices.Update(std::nullopt, std::nullopt, FootstepsChoice{});
	if (choices.DisplayedFootsteps(display, choices.Display(display)) != -1) return 12;
	using pd2::playtime::AcceptGuestPortal;
	const int guest = display[15] - '0';
	if (!AcceptGuestPortal(guest, true) || AcceptGuestPortal(guest, false) ||
	    Variant(guest, VariantCount) != InvaderVariant || AcceptGuestPortal(6, true)) return 8;
	// Wake is a request in either mode. Only a verified presentation can authorize it.
	if (!AcceptGuestPortal(PortalChoice::Wake, true) || !AcceptGuestPortal(PortalChoice::Wake, false) ||
	    PortalChoice{.invader = true}.Allows(PortalChoice::Wake) || !PortalChoice{.wake = true}.Allows(PortalChoice::Wake))
		return 14;
	choices.Update(std::nullopt, PortalChoice{PortalChoice::Wake, false, true}, FootstepsChoice{});
	if (choices.Display(display) != sizeof("aura-display 6 5 0") || std::string_view(display) != "aura-display 6 5 0" ||
	    Variant(display[15] - '0', VariantCount) != WakeVariant) return 15;
	// A fresh local sample checks both expiry windows even without another store read.
	namespace appearance = pd2::appearance;
	appearance::Unpublish();
	if (choices.LocalPortal(100) != PortalChoice::Blue) return 16;
	auto owned = appearance::Parse(R"({"genesis_footsteps":false,"appearance":{"version":1,"revision":1,"issued_at":100,"valid_until":300,"looks":[{"id":"archangels_wake","until":200}],"title":null,"badge":null}})");
	appearance::Publish(owned);
	if (choices.LocalPortal(99) != PortalChoice::Blue || choices.LocalPortal(199) != PortalChoice::Wake ||
	    choices.LocalPortal(200) != PortalChoice::Blue) return 17;
	owned.valid = 150;
	appearance::Publish(owned);
	if (choices.LocalPortal(150) != PortalChoice::Blue) return 18;
	appearance::Publish({});
	choices.Update(std::nullopt, PortalChoice{.selected = PortalChoice::Blue, .dormantWake = true}, std::nullopt);
	if (choices.LocalPortal(110) != PortalChoice::Blue || choices.portal != PortalChoice::Wake) return 19;
	appearance::Publish(owned);
	if (choices.LocalPortal(110) != PortalChoice::Wake) return 20;
	appearance::Unpublish();
	for (int c : {PortalChoice::Follow, PortalChoice::Chronicle, PortalChoice::Blue})
		if (!AcceptGuestPortal(c, true) || !AcceptGuestPortal(c, false)) return 9;
	// #3537: a guest's stale retired Angelic display is refused in both modes, and no grant reopens it
	if (AcceptGuestPortal(PortalChoice::Retired, true) || AcceptGuestPortal(PortalChoice::Retired, false) ||
	    PortalChoice{.invader = true}.Allows(PortalChoice::Retired)) return 13;
	// #3539: Wings show only while the look holds, checked per sample; a lapse keeps the choice for a renewal
	pd2::appearance::Account account;
	account.issued = 100, account.valid = 200;
	account.looks[2] = 150;  // angelic_wings until 150
	pd2::appearance::Publish(account);
	choices.Update(std::nullopt, std::nullopt, std::nullopt, BackChoice{BackChoice::Wings, true});
	if (!choices.Wings(149) || choices.Wings(150) || choices.Wings(99) || choices.back != BackChoice::Wings) return 21;
	if (choices.portal != PortalChoice::Wake || choices.LocalPortal(149) != PortalChoice::Blue) return 22;
	account.looks[2] = pd2::appearance::Permanent;  // renewed without a new choice
	account.looks[3] = pd2::appearance::Permanent;  // Wake returns independently
	pd2::appearance::Publish(account);
	if (!choices.Wings(150) || choices.Wings(200) || choices.aura != 6 || choices.LocalPortal(150) != PortalChoice::Wake ||
	    choices.LocalPortal(200) != PortalChoice::Blue) return 23;
	if (choices.Display(display) != sizeof(display) || std::string_view(display) != "aura-display 6 5 0 0 1")
		return 24;  // #3540: a guest requests Wings in the sixth field; the host checks its verified presentation
	choices.Update(std::nullopt, std::nullopt, std::nullopt, BackChoice{});
	if (choices.Wings(150) || choices.LocalPortal(150) != PortalChoice::Wake) return 25;  // None is never worn
	if (choices.Display(display) != sizeof("aura-display 6 5 0") || std::string_view(display) != "aura-display 6 5 0")
		return 26;  // removing Wings sends the shorter form, which clears the request
	pd2::appearance::Unpublish();
	choices = {};
	choices.Update(std::nullopt, PortalChoice{}, FootstepsChoice{});
	if (choices.portal != PortalChoice::Follow || choices.Display(display) != 0) return 6;
	for (int choice = -1; choice <= 256; ++choice) {
		const int index = Variant(choice, VariantCount);
		if (index < 0 || index >= VariantCount) return 1;
	}
	return 0;
}
