#include "cosmetics/portal.h"
#include "cosmetics/choices.h"

using namespace pd2::portal;

static_assert(Variant(-1, 3) == 0 && Variant(0, 3) == 0 && Variant(1, 3) == 0);
static_assert(Variant(2, 2) == 0 && Variant(2, 3) == 2);
static_assert(Variant(3, 3) == 0 && Variant(255, 3) == 0 && Variant(258, 3) == 0);
static_assert(Next(0, 0, true) == 0 && Next(1, 0, false) == 1);
static_assert(Next(0, Angelic, false) == Angelic && Next(1, Angelic, false) == Angelic);
static_assert(Next(Angelic, 0, false) == 0 && Next(Angelic, 0, true) == 1);

int main() {
	using namespace pd2::persistence;
	pd2::playtime::CosmeticChoices choices;
	char display[sizeof(choices.Message)];
	choices.Update(AuraChoice{4}, std::nullopt);
	if (choices.aura != 4 || choices.portal != -1 || !choices.refresh ||
	    choices.Display(display, false) != sizeof("aura-display 4") ||
	    std::string_view(display) != "aura-display 4") return 2;
	choices.Update(AuraChoice{4}, PortalChoice{Angelic, true, false});
	if (choices.refresh || choices.Display(display, true) != sizeof(display) ||
	    std::string_view(display) != "aura-display 4 2 1") return 3;
	choices.Update(AuraChoice{6}, std::nullopt);
	if (!choices.refresh || choices.portal != Angelic || !choices.unlocked || choices.aura != 6) return 4;
	choices.Update(std::nullopt, PortalChoice{0, true, true});
	if (!choices.refresh || choices.portal != 0 || choices.aura != 6) return 5;
	choices = {};
	choices.Update(std::nullopt, PortalChoice{Angelic, true, true});
	if (choices.portal != Angelic || choices.Display(display, false) != 0) return 6;
	for (int choice = -1; choice <= 256; ++choice) {
		const int index = Variant(choice, VariantCount);
		if (index < 0 || index >= VariantCount) return 1;
	}
	return 0;
}
