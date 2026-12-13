#pragma once

#include <D2RLPlugin/api.h>

#include <cstdint>

// LAN subscriptions. The upstream aura toggle stays disabled on 3.4.
namespace BuffPanel::Systems::BloodAura {

inline constexpr std::uint32_t StateId = 0x72;   // states.txt blood_mana
inline constexpr std::int32_t IconSkillId = 85;  // skills.txt BloodGolem

void Initialize(const D2RL::PluginContext* context) noexcept;
void Shutdown() noexcept;
bool LocalAuraOff() noexcept;
bool CanToggle() noexcept;
bool Toggle() noexcept;
bool LocalPlayerInAura() noexcept;
} // namespace BuffPanel::Systems::BloodAura
