// The inventory Cosmetics tab view (core-rules/cosmetics/tab_view.h): locked options stay disabled, Default is always
// open, and a missing read disables every option.
#include "cosmetics/tab_view.h"

#include <string_view>

int main() {
	using namespace pd2::cosmetics;
	using pd2::persistence::AuraChoice;
	using pd2::persistence::PortalChoice;
	const auto fresh = Snapshot {true, AuraChoice {0, 0}, PortalChoice {0, false, false}};
	auto portal = PortalView(fresh);
	if (!portal.enabled[0] || portal.enabled[1] || portal.selected != 0) return 1;
	if (std::string_view(portal.current) != "Current: Default" || !*portal.note) return 2;
	auto backlight = BacklightView(fresh);
	if (!backlight.enabled[0] || backlight.enabled[1] || backlight.enabled[2] || backlight.enabled[3]) return 3;
	if (std::string_view(backlight.note) != "Locked: Diablo Clone, Rathma, Lucion. Defeat the boss solo on Tier 2.") return 4;

	const auto earned = Snapshot {true, AuraChoice {6, (1 << 4) | (1 << 6)}, PortalChoice {PortalChoice::Angelic, true, true}};
	portal = PortalView(earned);
	if (!portal.enabled[1] || portal.selected != 1 || *portal.note || std::string_view(portal.current) != "Current: Angelic") return 5;
	backlight = BacklightView(earned);
	if (!backlight.enabled[1] || !backlight.enabled[2] || backlight.enabled[3] || backlight.selected != 2) return 6;
	if (std::string_view(backlight.current) != "Current: Rathma" ||
	    std::string_view(backlight.note) != "Locked: Lucion. Defeat the boss solo on Tier 2.") return 7;

	for (const auto& view : {PortalView({}), BacklightView({})}) {
		for (bool on : view.enabled)
			if (on) return 8;
		if (view.selected != -1 || std::string_view(view.current) != "Current: unavailable") return 9;
	}
	// An unknown stored value shows no selection rather than a wrong one.
	if (BacklightView({true, AuraChoice {5, 0}, {}}).selected != -1) return 10;
	return 0;
}
