#pragma once

#include "account_appearance.h"
#include "player_store.h"
#include <cstring>

namespace pd2::playtime {

// The guest owns its cosmetic unlocks. The host accepts only known display choices for its own mode.
inline auto AcceptGuestPortal(int choice, bool alpha) noexcept -> bool {
	return persistence::PortalChoice{.invader = alpha}.Allows(choice);
}

// Only a successful read can change a live selection. A missing row reads as the
// default choice, whereas a failed query must leave the last known look alone.
struct CosmeticChoices {
	int aura = -1;
	bool auraStored = false;  // false: never chosen; the Chronicle sync records the first choice
	int portal = -1;
	int footsteps = -1;  // only the Genesis display bit travels to the host
	bool footstepsStored = false;
	int back = -1;  // local display only, as Angelic Footprints: a guest's Back choice does not reach the host yet
	bool refresh = true;

	void Update(std::optional<persistence::AuraChoice> marker, std::optional<persistence::PortalChoice> reward,
	            std::optional<persistence::FootstepsChoice> steps, std::optional<persistence::BackChoice> worn = persistence::BackChoice{}) noexcept {
		if (marker) {
			aura = marker->selected;
			auraStored = marker->stored;
		}
		if (reward) portal = reward->selected;
		if (steps) {
			footsteps = steps->selected;
			footstepsStored = steps->stored;
		}
		if (worn) back = worn->selected;
		refresh = !marker || !reward || !steps || !worn;
	}
	// A timed look or the v1 window can lapse mid-session: every sample checks the owned look in memory, so the
	// wings go at once while the stored choice stays for a renewal.
	auto Wings(int64_t now) const noexcept -> bool {
		return back == persistence::BackChoice::Wings && appearance::Owns(appearance::AngelicWings, now);
	}

	// The original short message updates the aura alone. An unknown portal must
	// never be sent as an explicit request to restore the native portal.
	static constexpr char Message[] = "aura-display 0 0 0 1";
	static auto GenesisDisplay(const char* text, uint32_t size) noexcept -> bool {
		return size == sizeof(Message) && text[18] == ' ' && text[19] == '1' && !text[20];
	}
	// The fourth field was the retired Angelic unlock notice (#3537): always 0, the host ignores it.
	auto Display(char (&text)[sizeof(Message)]) const noexcept -> uint32_t {
		if (aura < 0) return 0;
		std::memcpy(text, Message, sizeof(text));
		text[13] = static_cast<char>('0' + aura);
		if (portal < 0) {
			text[14] = '\0';
			return sizeof("aura-display 0");
		}
		text[15] = static_cast<char>('0' + portal);
		if (footsteps == persistence::FootstepsChoice::Genesis) return sizeof(text);
		text[18] = '\0';  // the original full display also clears an earlier Genesis selection
		return sizeof("aura-display 0 0 0");
	}
};

}  // namespace pd2::playtime
