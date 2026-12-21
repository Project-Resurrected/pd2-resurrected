// core-rules, core-events: D2R's town portal look, stat 364 (customization_index) under the owner's state 220
// (chronicleportal), which the server's portal sender reads (docs/research/cosmetics/portal-vfx-variant.md).
#pragma once

namespace d2r { struct Game; struct Unit; }

namespace pd2::portal {

constexpr int State = 220;  // chronicleportal
constexpr int Stat = 364;   // customization_index

// Host game thread only. core-events must recheck a Wake stat at map opening:
// a presentation or account grant can lapse between two player samples.
inline constexpr char WakeServiceName[] = "pd2r.wake-opener";
struct WakeService {
	bool (*allowed)(d2r::Game*, d2r::Unit*) noexcept;
};

}  // namespace pd2::portal
