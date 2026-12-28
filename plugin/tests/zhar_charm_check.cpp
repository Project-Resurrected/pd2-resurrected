// Host self-check of core-events/maps/zhar_charm.h (#3904): the item request of Zhar's Grand Charms, byte by byte.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target zhar_charm_check
#include "maps/zhar_charm.h"

#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>

using namespace zhar_charm;

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	const ItemRequest request = MagicOnFloor(603, ZharLevel, SkillTabPrefixes[0]);
	uint8_t bytes[sizeof(request)];
	std::memcpy(bytes, &request, sizeof(request));
	const auto at = [&](size_t offset) {
		int32_t v = 0;
		std::memcpy(&v, bytes + offset, sizeof(v));
		return v;
	};
	check("item level 99", at(0x18) == 99);
	check("the items row", at(0x20) == 603);
	check("on the floor", at(0x24) == 3);
	check("magic", at(0x40) == 4);
	check("the prefix is forced", at(0xa8) == SkillTabPrefixes[0]);
	check("the other affixes roll", at(0xac) == 0 && at(0xb0) == 0 && at(0xb4) == 0 && at(0xb8) == 0 && at(0xbc) == 0);
	check("no set or unique row, no flags", at(0x3c) == 0 && at(0x50) == 0 && at(0xc0) == 0);
	check("eight classes, three tabs each, none twice",
	      std::size(SkillTabPrefixes) == 24 && std::set<int32_t>(std::begin(SkillTabPrefixes), std::end(SkillTabPrefixes)).size() == 24);
	return fail;
}
