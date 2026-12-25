// core-rules, core-events: D2R's town portal look, stat 364 (customization_index) under the owner's state 220
// (chronicleportal), which the server's portal sender reads (docs/research/cosmetics/portal-vfx-variant.md).
#pragma once

namespace d2r { struct Game; struct Unit; }

namespace pd2::portal {

constexpr int State = 220;  // chronicleportal
constexpr int Stat = 364;   // customization_index

constexpr int PlayerName = 0;   // char[], in a player's unit data: the assign-player handler writes it (0x34eba0)
constexpr int OwnerName = 0x34;  // char[], in a town portal's unit data: packet 0x82's handler writes it (0x1cb070)
constexpr int NameSize = 0x3c;   // the most either holds, its terminator aside

inline constexpr char WakeServiceName[] = "pd2r.wake-opener";
inline constexpr unsigned WakeServiceVersion = 2;
struct WakeService {
	// Host game thread only. core-events must recheck a Wake stat at map opening:
	// a presentation or account grant can lapse between two player samples.
	bool (*allowed)(d2r::Game*, d2r::Unit*) noexcept;
	// UI thread: whether this client may draw the Wake for the player of that name, from its own account for its own
	// player and else from a record it verified (#3603). The host's portal byte is only a request.
	bool (*shown)(const char* opener) noexcept;
};

}  // namespace pd2::portal
