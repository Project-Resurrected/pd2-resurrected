// core-rules: release coordinates and radial arrow geometry.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pd2::tornado {

auto UsesHdParticles() noexcept -> bool;

struct Point {
	int x, y;
};

struct Flight {
	Point offset, heading;
};

// The cursor bisects a pair and guides the centre of a triple. Use equal flight distances
// and 24 degrees between neighbours. At point-blank range keep the endpoints a subtile apart.
inline auto Aim(double dx, double dy, double distance, int lane) noexcept -> Flight {
	constexpr double cosine[] = {1, 0.978147601, 0.913545458};  // 0, 12, 24 degrees
	constexpr double sine[] = {0, 0.207911691, 0.406736643};
	const double range = std::min(distance, 32.0);
	const double forward = cosine[std::abs(lane)] * range;
	const double side = lane == 0 ? 0.0 : std::copysign(std::max(1.0, sine[std::abs(lane)] * range), lane);
	const double x = (dx * forward - dy * side) / distance;
	const double y = (dy * forward + dx * side) / distance;
	const auto rounded = [](double v) { return static_cast<int>(std::round(v)); };
	const double scale = 32.0 / std::hypot(x, y);
	return {{rounded(x), rounded(y)}, {rounded(x * scale), rounded(y * scale)}};
}

// Preserve the release point even if the archer moves. The flight is shorter than 128 subtiles,
// so the low byte of each coordinate is unambiguous relative to the missile's current position.
constexpr auto Delta(int low, int current) noexcept -> int {
	return ((low - current + 128) & 255) - 128;
}

constexpr auto Pack(Point target, Point heading) noexcept -> int32_t {
	return (target.x & 255) | ((target.y & 255) << 8) | ((heading.x + 64) << 16) | ((heading.y + 64) << 23);
}

constexpr auto Heading(int32_t aim) noexcept -> Point {
	return {((aim >> 16) & 127) - 64, ((aim >> 23) & 127) - 64};
}

constexpr auto Reached(int32_t aim, Point here) noexcept -> bool {
	const Point h = Heading(aim);
	return Delta(aim & 255, here.x) * h.x + Delta((aim >> 8) & 255, here.y) * h.y <= 0;
}

// A return arrow rewards aiming just beyond a target. Rotate that vector in fifth-turn
// steps, rounding only the final path offsets. Range and speed still come from missiles.txt.
inline constexpr int SecondaryCount = 5;
constexpr auto Spoke(Point h, int i) noexcept -> Point {
	// cos and sin of 0, 72, 144, 216 and 288 degrees. No runtime trigonometry.
	constexpr double cosine[] = {1, 0.309016994, -0.809016994, -0.809016994, 0.309016994};
	constexpr double sine[] = {0, 0.951056516, 0.587785252, -0.587785252, -0.951056516};
	// Keep the native path target nearby. A 256-subtile offset failed to spawn the arrows.
	const auto offset = [](double v) { return static_cast<int>(v + (v < 0 ? -0.5 : 0.5)); };
	return {offset(-h.x * cosine[i] + h.y * sine[i]), offset(-h.x * sine[i] - h.y * cosine[i])};
}

static_assert(Reached(Pack({256, 510}, {32, -16}), {257, 510}));
static_assert(!Reached(Pack({256, 510}, {32, -16}), {255, 511}));
static_assert(SecondaryCount == 5);
static_assert(Spoke({30, 12}, 0).x == -30 && Spoke({30, 12}, 0).y == -12);
static_assert([] {
	// Check the closing gap too. Adjacent unit vectors have cos(72 degrees) as their dot product.
	for (int i = 0; i < SecondaryCount; ++i) {
		const auto a = Spoke({32, 0}, i);
		const auto b = Spoke({32, 0}, (i + 1) % SecondaryCount);
		const int dot = a.x * b.x + a.y * b.y;
		const int cross = a.x * b.y - a.y * b.x;
		if (dot < 295 || dot > 340 || cross < 940 || cross > 1005) {
			return false;
		}
	}
	return true;
}());

}  // namespace pd2::tornado
