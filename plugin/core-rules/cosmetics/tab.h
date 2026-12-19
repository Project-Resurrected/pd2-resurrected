// The inventory Cosmetics tab (tab.cpp).
#pragma once

namespace pd2::cosmetics {

// The cosmetic clock thread: reads the bound character's choices when the open tab asks.
void PollTab() noexcept;
// Season Challenges (#3510): sets persistence::ChallengeGrants from the options and the confirmed track. Call it
// before reading the stored choices; any thread.
void RefreshGrants() noexcept;

}  // namespace pd2::cosmetics
