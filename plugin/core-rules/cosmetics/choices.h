#pragma once

#include "account_appearance.h"
#include "player_store.h"
#include <cstring>

namespace pd2::playtime {

// Validate the request, not ownership. Wake may arrive before its signed presentation.
// The mode gate for Black Invader and the retired choice still apply.
inline auto AcceptGuestPortal(int choice, bool alpha) noexcept -> bool {
	return choice == persistence::PortalChoice::Wake || persistence::PortalChoice{.invader = alpha}.Allows(choice);
}

// Only a successful read can change a live selection. A missing row reads as the
// default choice, whereas a failed query must leave the last known look alone.
struct CosmeticChoices {
	int aura = -1;
	bool auraStored = false;  // false: never chosen; the Chronicle sync records the first choice
	int portal = -1;
	bool portalStored = false;
	int footsteps = -1;  // only an account look (Genesis, Angelic) travels to the host
	bool footstepsStored = false;
	int back = -1;  // a guest sends Wings in the sixth display field; the host shows it only with a verified presentation
	bool refresh = true;

	void Update(std::optional<persistence::AuraChoice> marker, std::optional<persistence::PortalChoice> reward,
	            std::optional<persistence::FootstepsChoice> steps, std::optional<persistence::BackChoice> worn = persistence::BackChoice{}) noexcept {
		if (marker) {
			aura = marker->selected;
			auraStored = marker->stored;
		}
		if (reward) {
			portal = reward->Preference();
			portalStored = reward->stored;
		}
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

	// A cached preference survives a failed read, but never substitutes for a current grant.
	auto LocalPortal(int64_t now) const noexcept -> int {
		using persistence::PortalChoice;
		return portal == PortalChoice::Wake && !appearance::Owns(appearance::ArchangelsWake, now)
		           ? PortalChoice::Blue : portal;
	}

	// The original short message updates the aura alone. An unknown portal must
	// never be sent as an explicit request to restore the native portal.
	// The fifth field names an account footsteps look: 1 Genesis, 2 Angelic. The host shows it only with a verified
	// presentation that lists the look (#3540); without one the rest of the display still applies.
	// The sixth field, sent only while Wings is chosen, is always 1: Angelic Wings, gated the same way. Its fifth
	// field may then be 0, no account footsteps. Without Wings the shorter forms stay, so a removal clears it.
	static constexpr char Message[] = "aura-display 0 0 0 0 1";
	static constexpr uint32_t FootstepsSize = sizeof("aura-display 0 0 0 1");
	// Genesis or Angelic for a five- or six-field display, 0 for an unknown code, -1 for the shorter forms or a six-field
	// display without account footsteps.
	static auto DisplayedFootsteps(const char* text, uint32_t size) noexcept -> int {
		const bool wings = size == sizeof(Message);
		if (size != FootstepsSize && !wings) return -1;
		if (text[18] != ' ' || (wings ? text[20] != ' ' || text[21] != '1' || text[22] : text[20])) return 0;
		if (wings && text[19] == '0') return -1;
		return text[19] == '1' ? persistence::FootstepsChoice::Genesis : text[19] == '2' ? persistence::FootstepsChoice::Angelic : 0;
	}
	// Wings for a well-formed six-field display, None for the shorter forms, 0 for a malformed six-field one.
	static auto DisplayedBack(const char* text, uint32_t size) noexcept -> int {
		if (size != sizeof(Message)) return persistence::BackChoice::None;
		return DisplayedFootsteps(text, size) != 0 ? persistence::BackChoice::Wings : 0;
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
		const char steps = footsteps == persistence::FootstepsChoice::Genesis ? '1'
		                 : footsteps == persistence::FootstepsChoice::Angelic ? '2' : '0';
		if (back == persistence::BackChoice::Wings) return text[19] = steps, sizeof(text);
		text[20] = '\0';
		if (steps != '0') return text[19] = steps, FootstepsSize;
		text[18] = '\0';  // the original full display also clears an earlier account footsteps selection
		return sizeof("aura-display 0 0 0");
	}
};

}  // namespace pd2::playtime
