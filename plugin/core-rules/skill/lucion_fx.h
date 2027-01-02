// #3283: one host-to-client message per cast. No pointers, targets to re-resolve or client RNG.
#pragma once

#include <cmath>
#include <cstdint>
#include <type_traits>

namespace d2r { struct Game; }

namespace pd2::lucion {
inline constexpr uint16_t Message = 5;  // core-rules channel
enum class Wave : uint32_t { Slow, Fast, Punish, RoyalFire };  // the last is LucionControl's, the others Lucion's

struct Cast {
	uint64_t created;  // Bit i is set only if the server actually made missile i.
	uint32_t owner;
	int32_t x, y;
	int32_t level;
	Wave wave;
	int16_t count, radius;

	constexpr auto includes(int i) const noexcept -> bool {
		return i >= 0 && i < 64 && (created & (uint64_t {1} << i)) != 0;
	}

	constexpr auto valid() const noexcept -> bool {
		if (!created || x <= 0 || x > 65535 || y <= 0 || y > 65535 || level <= 0 || level > 255) return false;
		if (wave == Wave::Slow || wave == Wave::Fast || wave == Wave::RoyalFire) return count == 64 && radius == 0;
		return wave == Wave::Punish && (count == 16 || count == 32 || count == 48) &&
		       radius == 3 + 3 * (count / 16) && (created >> count) == 0;
	}

	// PD2 uses 3.2 rather than pi. Preserve its truncation and overlapping points on both sides.
	static void point(int i, int count, int radius, int x, int y, int32_t& px, int32_t& py) noexcept {
		const double angle = (static_cast<double>(i) + i) * 3.2 / count;
		px = static_cast<int32_t>(std::cos(angle) * radius) + x;
		py = static_cast<int32_t>(std::sin(angle) * radius) + y;
	}
};
static_assert(std::is_trivially_copyable_v<Cast> && sizeof(Cast) == 32);

void deliver(d2r::Game* game, const Cast& cast) noexcept;  // to the players of this game
void draw(const Cast& cast) noexcept;
}  // namespace pd2::lucion
