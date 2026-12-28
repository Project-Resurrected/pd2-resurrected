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
		// Fixed offsets for PD2's 3.2 constant. Using pi, rounding, or changing
		// the radius would change these samples.
		constexpr int expected[3][4][2] = {
		    {{6, 0}, {5, 2}, {0, 5}, {5, -1}},
		    {{9, 0}, {8, 1}, {0, 8}, {8, 0}},
		    {{12, 0}, {11, 1}, {0, 11}, {11, 0}},
		};
		const int indices[] = {0, 1, n / 4, n - 1};
		for (int i = 0; i < 4; ++i) {
			int32_t x, y;
			Cast::point(indices[i], copy.count, copy.radius, copy.x, copy.y, x, y);
			if (x - copy.x != expected[step - 1][i][0] || y - copy.y != expected[step - 1][i][1]) return 4;
		}
		copy.created |= uint64_t {1} << n;
		if (copy.valid()) return 5;
		ring.radius++;
		if (ring.valid()) return 6;
	}
	Cast fire {uint64_t {1} | uint64_t {1} << 21 | uint64_t {1} << 42 | uint64_t {1} << 63, 12, 25110, 6100, 21, Wave::RoyalFire, 64, 0};
	if (!fire.valid() || !fire.includes(21) || fire.includes(1)) return 8;
	fire.count = 16;
	if (fire.valid()) return 9;
	fast.wave = static_cast<Wave>(99);
	if (fast.valid() || Cast {}.valid()) return 7;
	std::puts("Lucion cast masks, ring placements and malformed messages passed");
	return 0;
}
