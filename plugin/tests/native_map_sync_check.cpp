#include "maps/native_map_sync.h"

#include <cstdio>

int main() {
	using namespace native_map_panel::sync;
	int failures = 0;
	const auto check = [&](const char* name, bool ok) {
		std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
		if (!ok) ++failures;
	};

	Map map {};
	map.Add(180);
	map.properties = {{{{425, 0, 56}, {428, 0, 32}, {423, 0, 31}, {426, 0, 4},
	                     {427, 0, 2}, {553, 1, 20}, {481, 0, -10}}}, 7, 1};
	Guest guest {};
	const auto first = Snapshot(map, guest.Issue(180, 100));
	check("late entry", guest.Accept(first, 101) && guest.properties.count == 5);
	const auto& stats = guest.properties.stats;
	check("Torajan rolls, excluding area level and event", stats[0].value == 56 && stats[1].value == 32 &&
	      stats[2].value == 31 && stats[3].value == 4 && stats[4].value == -10);
	check("duplicate", !guest.Accept(first, 102));
	check("unrelated level", Snapshot(map, {1, 197}).properties.count == 0);
	const auto depths = Snapshot(map, {1, 220}).properties;  // the Void/Tomb portal's level (#3886)
	check("Bitter Depths lists what applies there", depths.count == 3 && depths.identified == 1 && depths.stats[0].value == 31 &&
	      depths.stats[1].value == 4 && depths.stats[2].value == -10);
	map.properties.stats[map.properties.count++] = {490, 0, 690};  // Stygian Dolls join the map's own packs
	map.properties.stats[map.properties.count++] = {551, 0, 1};    // a second boss on the map
	check("the map's own packs and second boss", Snapshot(map, {1, 180}).properties.count == 7 &&
	      Snapshot(map, {1, 220}).properties.count == 3);
	map.properties.count -= 2;
	map.Add(197);
	check("Horazon and floors", map.Contains(180) && map.Contains(197) && map.Contains(200) && !map.Contains(201));
	map.properties.identified = 0;
	auto old = Snapshot(map, guest.Issue(200, 200));
	check("unidentified hides penalty on wire", old.properties.count == 4 && old.properties.stats[4].value == 0);
	guest.Clear();
	check("travel clears rolls and request", !guest.properties.count && !guest.Accept(old, 201));
	auto next = Snapshot(map, guest.Issue(200, 300));
	check("same-level rejoin", !guest.Accept(old, 301) && guest.Accept(next, 302));
	next = Snapshot(map, guest.Issue(200, 400));
	auto bad = next;
	bad.request.level = 180;
	check("wrong level", !guest.Accept(bad, 401));
	bad = next;
	bad.properties.count = 65;
	check("oversized", !guest.Accept(bad, 401));
	bad = next;
	bad.properties.stats[0].id = -1;
	check("invalid stat", !guest.Accept(bad, 401));
	check("late reply", !guest.Accept(next, 2400));
	next = Snapshot(map, guest.Issue(200, 6200));
	check("lost refresh expires", !guest.Expire(6301) && guest.Expire(6302) && !guest.properties.count);
	check("in-flight refresh restores", guest.Accept(next, 6303) && guest.properties.count == 4);
	check("empty clears", guest.Accept(Snapshot({}, guest.Issue(200, 8400)), 8401) && !guest.properties.count);
	return failures;
}
