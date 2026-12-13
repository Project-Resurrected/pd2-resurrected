#pragma once

#include <cstdint>
#include <cstring>
#include <string>
namespace BuffPanel::Systems::BloodAura::Policy {

inline bool VerifiedBuild(const char* version) noexcept {
    return version && std::strcmp(version, "3.4.0") == 0;
}

// Only a subscription crosses the wire. Reject the stock identity-bearing packet.
inline constexpr std::uint16_t ChannelId = 1;
inline constexpr std::uint64_t CompatibilityToken = 0x4255464648554403ULL;
inline constexpr std::uint16_t PreferenceMessage = 1;
struct Preference final {
    std::uint8_t version{2};
    std::uint8_t subscribe{};
};
static_assert(sizeof(Preference) == 2);

[[nodiscard]] inline bool DecodePreference(const void* data, std::uint32_t size, bool& wants) noexcept {
    if (!data || size != sizeof(Preference)) return false;
    Preference packet{};
    std::memcpy(&packet, data, size);
    if (packet.version != Preference{}.version || packet.subscribe > 1) return false;
    wants = packet.subscribe != 0;
    return true;
}

inline constexpr float LayoutHeight = 2160.0f;
inline constexpr float AnchorX = 0.5f;
inline constexpr float AnchorY = 1.0f;

struct ScreenBox final {
    float left{};
    float top{};
    float right{};
    float bottom{};
};

[[nodiscard]] inline bool LayoutToScreen(float x, float y, float size, float width, float height, ScreenBox& box) noexcept {
    if (width <= 0.0f || height <= 0.0f || size <= 0.0f) return false;
    const float scale = height / LayoutHeight;
    box.left = width * AnchorX + x * scale;
    box.top = height * AnchorY + y * scale;
    box.right = box.left + size * scale;
    box.bottom = box.top + size * scale;
    return true;
}

[[nodiscard]] inline bool Contains(const ScreenBox& box, float x, float y) noexcept {
    return x >= box.left && x < box.right && y >= box.top && y < box.bottom;
}

} // namespace BuffPanel::Systems::BloodAura::Policy
