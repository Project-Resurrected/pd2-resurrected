// An uber boss never gets less life from a higher tier, nor from more life to start with (#4091).
#include "../core-events/uber_scaling.cpp"

#include <cstdio>

int main() {
	int failures = 0;
	for (const bool boss : {true, false}) {
		for (int32_t tier = 0; tier <= 2; ++tier) {
			int32_t last = 0;
			for (int32_t life = 1000; life <= 0x7fffff && failures < 10; life += 1000) {  // 0x7fffff: D2R's highest life
				const int32_t now = ScaledMaxLife(static_cast<uint32_t>(life) << 8, tier, boss);
				const int32_t lower = tier > 0 ? ScaledMaxLife(static_cast<uint32_t>(life) << 8, tier - 1, boss) : 0;
				if (now < last || now < lower) {
					std::printf("FAIL %s, %d life, tier %d: %d life, tier %d gives %d, 1000 life less gives %d\n", boss ? "boss" : "add",
					            life, tier, now >> 8, tier - 1, lower >> 8, last >> 8);
					++failures;
				}
				last = now;
			}
		}
	}
	std::printf("%s uber life by tier\n", failures ? "FAIL" : "PASS");
	return failures;
}
