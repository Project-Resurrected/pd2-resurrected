// The exit of a map marker (#4092), with D2R's row id read and its lvlwarp.txt lookup replaced by host probes.
#include "../core-rules/skill/exit_marker.cpp"

#include <cstdlib>

auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

namespace {
struct Row {
	int32_t id;
	uint8_t direction;
};
Row rows[] = {{0, 'l'}, {69, 'r'}, {71, 'b'}};  // lvlwarp.txt: id, Direction (`b` fits both)
int32_t exits[8] = {-1, 69, 0, 71, 500, -1, -1, -1};  // levels.txt Warp0-7
int lookups = 0, reports = 0;

auto RowId(uint8_t version, void* level, uint8_t exit) noexcept -> int32_t {
	return version == 3 && level == exits ? exits[exit] : -2;
}
// 0x3da970: a row matches by id and direction; none is D2R's assertion and null
auto Lookup(uint8_t version, void* level, uint8_t exit, uint8_t direction) noexcept -> void* {
	++lookups;
	const int32_t id = RowId(version, level, exit);
	for (Row& row : rows) {
		if (row.id == id && (row.direction == 'b' || row.direction == direction)) {
			return &row;
		}
	}
	++reports;
	return nullptr;
}
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
}  // namespace

int main() {
	g_exitRowId = &RowId;
	g_exitRow = reinterpret_cast<uint64_t>(&Lookup);
	Check(PlacedExitRow(3, exits, 0, 'l') == nullptr && lookups == 0 && reports == 0,
	      "a marker of an exit the level does not have: no lookup, nothing placed");
	Check(PlacedExitRow(3, exits, 1, 'r') == &rows[1] && lookups == 1 && reports == 0, "a named exit keeps its row");
	Check(PlacedExitRow(3, exits, 1, 'l') == nullptr && lookups == 2 && reports == 1,
	      "a named exit with the other direction is still looked up and reported");
	Check(PlacedExitRow(3, exits, 4, 'l') == nullptr && lookups == 3 && reports == 2,
	      "a named exit without a row is still looked up and reported");
	Check(PlacedExitRow(3, exits, 2, 'l') == &rows[0] && PlacedExitRow(3, exits, 3, 'r') == &rows[2] && reports == 2,
	      "row id 0 is an exit, and a row for both directions fits");
	return 0;
}
