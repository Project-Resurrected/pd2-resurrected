// Host self-check of common/monster_count.h (#1534).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target monster_count_check
#include "monster_count.h"
#include "monsters_remaining/sync.h"

#include <cstdio>
#include <cstring>

int main() {
	using namespace pd2::monstercount;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("12 spawned, 5 killed: 7 remain", Remaining({12, 5}) == 7);
	check("all killed: 0 remain, still shown", Remaining({9, 9}) == 0 && Shown({9, 9}));
	check("more kills than spawns never goes negative", Remaining({3, 4}) == 0);
	check("nothing spawned: hidden", !Shown({0, 0}));
	check("one spawned: shown", Shown({1, 0}));
	check("towns hidden, boss areas not", IsTown(1) && IsTown(40) && IsTown(75) && IsTown(103) && IsTown(109) && !IsTown(120) && !IsTown(132) && !IsTown(136));

	uint8_t region[0x300] = {};
	const int32_t spawned = 20, killed = 8;
	std::memcpy(region + 0x2cc, &spawned, 4);
	std::memcpy(region + 0x2d0, &killed, 4);
	const uint8_t* regions[4] = {nullptr, region, nullptr, region};
	Ledger l;
	check("reads region[1]", Read(regions, 1, 4, 0x2cc, 0x2d0, &l) && l.spawned == 20 && l.killed == 8);
	check("a null region is no ledger", !Read(regions, 2, 4, 0x2cc, 0x2d0, &l));
	check("a negative level is refused", !Read(regions, -1, 4, 0x2cc, 0x2d0, &l));
	check("a level past the cap is refused", !Read(regions, MaxLevel, MaxLevel + 1, 0x2cc, 0x2d0, &l));
	check("no array is refused", !Read(nullptr, 1, 4, 0x2cc, 0x2d0, &l));
	const int32_t junk = -5;
	std::memcpy(region + 0x2d0, &junk, 4);
	check("a negative count is no ledger", !Read(regions, 1, 4, 0x2cc, 0x2d0, &l));
	const int32_t huge = 0x7fffffff;
	std::memcpy(region + 0x2d0, &huge, 4);
	check("a huge count is no ledger", !Read(regions, 3, 4, 0x2cc, 0x2d0, &l));

	check("a level past the table's row count is refused", !Read(regions, 3, 3, 0x2cc, 0x2d0, &l));

	char text[64];
	const auto says = [&](int32_t n, Rooms rooms, const char* want) {
		Text(n, Explored(rooms), text, sizeof text);
		return std::strcmp(text, want) == 0;
	};
	const Rooms all {10, 10}, half {10, 5}, most {20, 19}, nine {10, 9}, under {100, 89};
	check("explored, 12: the number, no plus", says(12, all, "Monsters Remaining: 12"));
	check("explored, 50: the number, no plus", says(50, all, "Monsters Remaining: 50"));
	check("explored, 51 is 50+", says(51, all, "Monsters Remaining: 50+"));
	check("explored, 300 is 50+", says(300, all, "Monsters Remaining: 50+"));
	check("explored, 0", says(0, all, "Monsters Remaining: 0"));
	check("50% explored, 10 left: 50+", says(10, half, "Monsters Remaining: 50+"));
	check("95% explored, 10 left: 10", says(10, most, "Monsters Remaining: 10"));
	check("exactly 90%: explored", says(3, nine, "Monsters Remaining: 3"));
	check("89%: not explored", says(3, under, "Monsters Remaining: 50+"));
	check("no rooms: not explored", !Explored({}));

	// the region's room counts (+0x04 made, +0x0c counted): Blood Moor read 18 made of 47 counted (#1729)
	uint8_t counts[0x10] = {};
	const int32_t made = 18, total = 47, unset = -1;
	std::memcpy(counts + 0x04, &made, 4);
	std::memcpy(counts + 0x0c, &total, 4);
	const Rooms read = ReadRooms(counts, 0x04, 0x0c);
	check("region rooms: 18 of 47", read.made == 18 && read.total == 47 && !Explored(read));
	std::memcpy(counts + 0x04, &total, 4);
	check("region rooms: all 47 made is explored", Explored(ReadRooms(counts, 0x04, 0x0c)));
	std::memcpy(counts + 0x0c, &unset, 4);
	check("region rooms: an unset count (-1) is no rooms", ReadRooms(counts, 0x04, 0x0c).total == 0);
	std::memcpy(counts + 0x0c, &huge, 4);
	check("region rooms: a huge count is no rooms", ReadRooms(counts, 0x04, 0x0c).total == 0);
	std::memcpy(counts + 0x0c, &total, 4);
	std::memcpy(counts + 0x04, &junk, 4);
	check("region rooms: a negative made count is no rooms", ReadRooms(counts, 0x04, 0x0c).total == 0);

	// Phlegethon (#3504): D2R counts 1,024 rooms; each DS1 file has its own walkable rooms, and only those count
	namespace nm = pd2::nativemaprooms;
	const nm::Variant* lava[] = {nm::Find(177, 0), nm::Find(177, 1), nm::Find(177, 2)};
	check("native map: Phlegethon has 3 files, each a 32 x 32 grid with fewer walkable rooms",
	      lava[0] && lava[1] && lava[2] && !nm::Find(177, 3) && lava[0]->columns == 32 && lava[0]->rows == 32 &&
	      lava[0]->walkable < 1024 && lava[2]->walkable < lava[0]->walkable);
	check("Den of Evil (8) is no native map", nm::Any(8) == nullptr);
	static LevelRoom grid[1024];
	const auto tally = [&](const nm::Variant& v, int32_t walkableMade, int32_t voidMade) {
		int32_t n = 0;
		for (int32_t r = 0; r < 32; ++r) {
			for (int32_t c = 0; c < 32; ++c) {
				const bool w = nm::Walkable(v, c, r);
				const bool m = w ? walkableMade-- > 0 : voidMade-- > 0;
				grid[n++] = {1000 + c * 8, 2000 + r * 8, m};
			}
		}
		return WalkableRooms(v, 1000, 2000, grid, n);
	};
	for (const nm::Variant* v : lava) {
		const int32_t need = (v->walkable * 9 + 9) / 10;  // 90%, rounded up
		char name[96];
		std::snprintf(name, sizeof name, "native map: file %d, %d walkable rooms: %d made is 50+, %d is explored", v->file,
		              v->walkable, need - 1, need);
		check(name, !Explored(tally(*v, need - 1, 1024)) && Explored(tally(*v, need, 0)) && tally(*v, need, 0).total == v->walkable);
		check("native map: made lava or void rooms never count", tally(*v, 0, 1024).made == 0);
	}
	Text(0, Explored(tally(*lava[0], lava[0]->walkable, 0)), text, sizeof text);
	check("native map: cleared and explored reads 0", std::strcmp(text, "Monsters Remaining: 0") == 0);
	const LevelRoom outside[] = {{0, 0, true}, {1000 + 40 * 8, 2000, true}};
	check("native map: rooms outside the grid or before the origin never count",
	      WalkableRooms(*lava[0], 1000, 2000, outside, 2).made == 0);

	namespace wire = monsters_remaining::sync;
	wire::Host host;
	wire::Request poll {1, 12, 2}, decoded {};
	check("only a whole poll", wire::Decode(wire::Poll, wire::Poll, &poll, sizeof poll, decoded) &&
	      !wire::Decode(wire::Snapshot, wire::Poll, &poll, sizeof poll, decoded) &&
	      !wire::Decode(wire::Poll, wire::Poll, nullptr, sizeof poll, decoded) &&
	      !wire::Decode(wire::Poll, wire::Poll, &poll, sizeof poll - 1, decoded));
	check("invalid peer, player, serial, town and level rejected", !host.Reserve(0, poll, 0) &&
	      !host.Reserve(1, {1, UINT32_MAX, 2}, 0) && !host.Reserve(1, {0, 12, 2}, 0) &&
	      !host.Reserve(1, {1, 12, 1}, 0) && !host.Reserve(1, {1, 12, MaxLevel}, 0) && !host.Reserve(1, {1, 12, -1}, 0));
	const auto first = host.Reserve(1, poll, 0);
	const auto other = host.Reserve(2, {1, 13, 8}, 0);
	check("distinct areas and bounded queue", first && other && !host.Reserve(1, poll, 300) &&
	      host.Take(other, 300).request.level == 8 && host.Take(first, 300).request.level == 2);
	check("duplicate poll rejected", !host.Reserve(1, poll, 500));
	const auto old = host.Reserve(1, {2, 12, 2}, 500);
	host.Forget(1);
	const auto fresh = host.Reserve(1, poll, 510);
	check("disconnect cancels queued reply", old && fresh && !host.Take(old, 520).peer && host.Take(fresh, 520).peer == 1);
	check("no fast repeat", !host.Reserve(1, poll, 525));
	const auto expired = host.Reserve(2, {2, 13, 8}, 1000);
	check("discard stale work", expired && !host.Take(expired, 1000 + wire::LifetimeMs).peer);
	const auto pending = host.Reserve(2, poll, 3000);
	host.Forget();
	check("new game invalidates all work", pending && !host.Take(pending, 3010).peer);
	for (uint64_t peer = 1; peer <= host.slots.size(); ++peer) host.Reserve(peer, poll, 4000);
	check("peer capacity bounded and reclaimed", !host.Reserve(9, poll, 4000) && host.Reserve(9, poll, 4000 + wire::LifetimeMs));

	wire::Guest guest;
	const auto initial = guest.Issue(100);
	const auto kill = guest.Issue(350);
	check("late entry and kill", guest.Accept({initial, wire::Pack(8, 1, true)}, 8, 400) &&
	      guest.Accept({kill, wire::Pack(8, 0, true)}, 8, 410) && !guest.Accept({initial, wire::Pack(8, 1, true)}, 8, 420));
	const auto next = guest.Issue(600);
	check("invalid count, wrong area, bad flags refused", !guest.Accept({next, wire::Pack(8, MaxCount + 1, true)}, 8, 630) &&
	      !guest.Accept({next, wire::Pack(2, 9, false)}, 8, 630) && !guest.Accept({next, 1}, 8, 630));
	check("wrong area level refused", !guest.Accept({next, 0, wire::PackArea(2, 85)}, 8, 630) &&
	      !guest.Accept({next, 0, 85}, 8, 630) && !guest.Accept({next, 0, wire::PackArea(8, 1) - 1}, 8, 630));
	check("empty ledger clears row and keeps the area level", guest.Accept({next, 0, wire::PackArea(8, 85)}, 8, 630));
	check("no area level packs to 0", wire::PackArea(8, 0) == 0 && wire::PackArea(8, -1) == 0);
	const auto previous = guest.Issue(850);
	guest.Reset();
	check("same-area rejoin rejects delayed snapshot", !guest.expires && !guest.Accept({previous, wire::Pack(8, 9, true)}, 8, 870));
	const auto late = guest.Issue(1100);
	check("expired or unsolicited replies refused", !guest.Accept({late, 0}, 8, 1100 + wire::LifetimeMs) &&
	      !guest.Accept({late + 1, 0}, 8, 1200));

	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
