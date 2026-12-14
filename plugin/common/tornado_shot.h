// core-rules: release coordinates and radial arrow geometry.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pd2::tornado {

struct Point {
	int x, y;
};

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

// One spoke continues down the shooting line and one comes back through it. Aim just behind a boss.
constexpr auto Spoke(Point h, int i) noexcept -> Point {
	if (i & 1) {
		h = {h.x - h.y, h.x + h.y};
	}
	if (i & 2) {
		h = {-h.y, h.x};
	}
	return i & 4 ? Point {-h.x, -h.y} : h;
}

static_assert(Reached(Pack({256, 510}, {32, -16}), {257, 510}));
static_assert(!Reached(Pack({256, 510}, {32, -16}), {255, 511}));
static_assert(Spoke({30, 12}, 4).x == -30 && Spoke({30, 12}, 4).y == -12);

}  // namespace pd2::tornado
