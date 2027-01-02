// A think that asks for an empty raise slot (#3053, #4058), with D2R's cast check replaced by a host probe.
#include "../core-rules/skill/shaman_resurrection.cpp"

#include <cstdlib>

namespace {
constexpr int32_t Resurrect2 = 327;
int asked = 0;  // how often D2R's own check ran; it stops the game on skill -1

auto NativeCheck(d2r::Game*, d2r::Unit*, int32_t skill, d2r::Unit*, int32_t, int32_t) noexcept -> int32_t {
	++asked;
	return skill;
}
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
}  // namespace

int main() {
	g_castCheck = &NativeCheck;
	// This call is none of the Fallen Shaman's, as the unraveler's and the fetish shaman's are not
	Check(CheckCast(nullptr, nullptr, -1, nullptr, 0, 0) == 0 && asked == 0, "an empty slot is refused without D2R's check");
	Check(CheckCast(nullptr, nullptr, Resurrect2, nullptr, 0, 0) == Resurrect2 && asked == 1, "a filled slot keeps D2R's answer");
	Check(CheckCast(nullptr, nullptr, 0, nullptr, 0, 0) == 0 && asked == 2, "skill 0 is a skill, not an empty slot");
	return 0;
}
