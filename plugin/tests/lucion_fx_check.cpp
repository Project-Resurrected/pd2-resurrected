// #3283: the wire image must preserve holes, including failed creates, and PD2's exact ring rounding.
#include "lucion_fx.h"

#include <cstdio>
#include <cstring>

using pd2::lucion::Cast;
using pd2::lucion::Wave;

int main() {
	Cast fast {0xffffffffff00ffffULL, 11, 25124, 6113, 21, Wave::Fast, 64, 0};
	fast.created &= ~(uint64_t {1} << 42);
	Cast slow = fast;
	slow.wave = Wave::Slow;
	if (!slow.valid() || !fast.valid() || !fast.includes(63) || fast.includes(64)) return 1;
	for (int i = 0; i < 64; ++i) {
		const bool visible = !(i >= 16 && i < 24) && i != 42;
		if (slow.includes(i) != visible || fast.includes(i) != visible) return 2;
	}
	for (int step = 1; step <= 3; ++step) {
		const int n = step * 16, r = 3 + 3 * step;
		Cast ring {(uint64_t {1} << n) - 1, 11, 25124, 6113, 21, Wave::Punish,
				   static_cast<int16_t>(n), static_cast<int16_t>(r)};
		Cast copy {};
		std::memcpy(&copy, &ring, sizeof(copy));
		if (!copy.valid()) return 3;
		for (int i = 0; i < n; ++i) {
			int32_t x, y;
			Cast::point(i, copy.count, copy.radius, copy.x, copy.y, x, y);
			const double angle = (static_cast<double>(i) + i) * 3.2 / n;
			if (x != 25124 + static_cast<int>(std::cos(angle) * r) ||
				y != 6113 + static_cast<int>(std::sin(angle) * r)) return 4;
		}
		copy.created |= uint64_t {1} << n;
		if (copy.valid()) return 5;
		ring.radius++;
		if (ring.valid()) return 6;
	}
	fast.wave = static_cast<Wave>(99);
	if (fast.valid() || Cast {}.valid()) return 7;
	std::puts("Lucion cast masks, ring placements and malformed messages passed");
	return 0;
}
