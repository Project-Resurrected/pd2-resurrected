// The inventory Cosmetics tab (cosmetics_tab.cpp).
#pragma once

namespace pd2::cosmetics {

// The cosmetic clock thread: reads the bound character's choices when the open tab asks.
void PollTab() noexcept;

}  // namespace pd2::cosmetics
