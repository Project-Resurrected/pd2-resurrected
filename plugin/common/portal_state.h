// D2R's town portal look: stat 364 (customization_index) under the owner's state 220 (chronicleportal), which the
// server's portal sender reads (docs/research/cosmetics/portal-vfx-variant.md). Shared by core-rules and core-events.
#pragma once

namespace pd2::portal {

constexpr int State = 220;  // chronicleportal
constexpr int Stat = 364;   // customization_index

}  // namespace pd2::portal
