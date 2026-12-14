// The inventory Cosmetics picker view (core-rules/cosmetics/tab_view.h): a locked cell is shown, disabled and names its
// unlock rule; Default is always equippable; a missing read equips nothing; the box shows the equipped icon.
#include "cosmetics/tab_view.h"

#include <string_view>

int main() {
	using namespace pd2::cosmetics;
	using pd2::persistence::AuraChoice;
	using pd2::persistence::PortalChoice;
	const auto fresh = Snapshot {true, AuraChoice {0, 0}, PortalChoice {0, false, false}};
	auto angelic = Cell(fresh, 0, 0, 1);
	if (!angelic.shown || angelic.unlocked || angelic.equipped) return 1;
	if (std::string_view(angelic.tooltip) != "Angelic\nRequires 1,000,000 account monster kills") return 2;
	auto def = Cell(fresh, 1, 0, 0);
	if (!def.unlocked || !def.equipped || std::string_view(def.tooltip) != "Default") return 3;
	if (Cell(fresh, 0, 0, 2).shown || Cell(fresh, 1, 0, 4).shown || Cell(fresh, 1, 1, 0).shown) return 4;
	if (Pages(0) != 1 || Pages(1) != 1) return 5;
	auto box = Box(fresh, 0);
	if (std::string_view(box.icon) != PortalOptions[0].icon || std::string_view(box.tooltip) != "Town Portal: Default") return 6;

	const auto earned = Snapshot {true, AuraChoice {6, (1 << 4) | (1 << 6)}, PortalChoice {PortalChoice::Angelic, true, true}};
	angelic = Cell(earned, 0, 0, 1);
	if (!angelic.unlocked || !angelic.equipped || std::string_view(angelic.tooltip) != "Angelic") return 7;
	const auto lucion = Cell(earned, 1, 0, 3);
	if (lucion.unlocked || std::string_view(lucion.tooltip) != "Lucion\nRequires a solo Tier 2 Lucion kill") return 8;
	if (!Cell(earned, 1, 0, 2).equipped || Cell(earned, 1, 0, 0).equipped) return 9;
	box = Box(earned, 1);
	if (std::string_view(box.icon) != BacklightOptions[2].icon || std::string_view(box.tooltip) != "Backlight: Rathma") return 10;

	for (size_t c = 0; c < std::size(Categories); ++c) {
		if (*Box({}, c).icon) return 11;
		for (size_t i = 0; i < PageSize; ++i) {
			const auto cell = Cell({}, c, 0, i);
			if (cell.unlocked || cell.equipped) return 12;
		}
	}
	// An unknown stored value equips no cell and shows no icon rather than a wrong one.
	const auto odd = Snapshot {true, AuraChoice {5, 0}, {}};
	if (*Box(odd, 1).icon) return 13;
	for (size_t i = 0; i < PageSize; ++i)
		if (Cell(odd, 1, 0, i).equipped) return 14;
	return 0;
}
