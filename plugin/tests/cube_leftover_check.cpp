// Host self-check of common/cube_leftover.h (#2129, #2658) and the Cube binds' take (stash_home.h CubeTake, #2899).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target cube_leftover_check
#include "cube_leftover.h"
#include "stash_home.h"

#include <cstdint>
#include <initializer_list>
#include <cstdio>

namespace {

using namespace pd2::cubeleftover;

// 3 El -> Eld on a stack of 50 El, as the host runs it: the press defers the row to a job, and the job takes the stack
// whole and makes the rest back in the same callback, or does nothing.
constexpr uint32_t Stack = 50, Need = 3;

struct World {
	uint32_t el = Stack;  // in the presser's cube
	uint32_t eld = 0;
};

// Who presses, and when: the game's number, the player's unit id, the time in ms
struct Who {
	int32_t game = 1;
	uint32_t player = 2;
	int64_t now = 0;
};
using PressGate = Gate<Who>;

// The executor hook: Run, Defer (a ticket queued), or Refuse
auto PressOnce(World& world, PressGate& gate, Owner owner, bool localHandle, bool inJob, uint32_t& ticket, Who who = {}) -> Press {
	const Press press = OnPress(world.el != Need, inJob, owner, localHandle);
	if (press == Press::Defer) {
		ticket = gate.Begin(who.game, who.player, who.now, who);
		if (ticket == 0) {
			return Press::Refuse;
		}
	}
	if (press == Press::Run) {
		const uint32_t rest = world.el - Need;
		world.el = 0;  // D2R's executor takes the stack whole
		++world.eld;
		world.el += Back(Stack, rest, 0);  // the same callback makes the rest back
	}
	return press;
}

// The items in the presser's cube, and in the cube of the handle the leftovers would go to
constexpr uint32_t PresserIds[] = {501, 502}, OtherIds[] = {601, 602, 603};

struct Job {
	bool game = true, player = true, handle = true, sameRow = true, sameCube = true;
};

auto HandleHolds(bool sameCube) -> bool {
	SameCube<4> cube;
	for (const uint32_t id : PresserIds) cube.Expect(id);
	if (sameCube) {
		cube.Found(PresserIds[1]);  // the handle may list them in another order
		cube.Found(PresserIds[0]);
	} else {
		for (const uint32_t id : OtherIds) cube.Found(id);
	}
	return cube.Holds();
}

// The queued job, one update later
void RunJob(World& world, PressGate& gate, uint32_t ticket, Owner owner, Job job) {
	if (!gate.Take(ticket)) {
		return;
	}
	if (JobRuns(job.game, job.player, job.handle) && HandleHolds(job.sameCube) && job.sameRow) {
		uint32_t unused = 0;
		PressOnce(world, gate, owner, true, true, unused);
	}
}

auto Conserved(const World& w) -> bool {
	return w.el + Need * w.eld == Stack;
}

}  // namespace

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	constexpr uint32_t host = 1, joined = 2;
	check("the host's own press is local", OwnerOf(host, host, false) == Owner::Local);
	check("a remote press with a named peer is named", OwnerOf(joined, host, true) == Owner::Named);
	check("a remote press with no peer is unknown", OwnerOf(joined, host, false) == Owner::Unknown);
	check("local and named may consume, unknown may not",
	      MayConsume(Owner::Local) && MayConsume(Owner::Named) && !MayConsume(Owner::Unknown));

	check("a stack taken whole gets its rest back", Back(5, 2, 0) == 2);
	check("a stack the row kept whole gets nothing", Back(5, 2, 5) == 0);
	check("a stack cut to 1 gets what it lost", Back(5, 4, 1) == 4);

	check("a row that leaves nothing runs in the press", OnPress(false, false, Owner::Unknown, false) == Press::Run);
	check("a partial stack is deferred, nothing consumed in the press", OnPress(true, false, Owner::Named, false) == Press::Defer);
	check("the job's own run goes to the executor", OnPress(true, true, Owner::Named, false) == Press::Run);
	check("no peer: refused", OnPress(true, false, Owner::Unknown, true) == Press::Refuse);
	check("local with no handle yet: refused", OnPress(true, false, Owner::Local, false) == Press::Refuse);

	for (const Owner owner : {Owner::Local, Owner::Named}) {
		const char* who = owner == Owner::Local ? "local" : "remote";
		char name[160];
		{
			World w;
			PressGate gate;
			uint32_t ticket = 0;
			const Press p = PressOnce(w, gate, owner, true, false, ticket);
			const bool untouched = w.el == Stack && w.eld == 0;
			RunJob(w, gate, ticket, owner, {});
			std::snprintf(name, sizeof(name), "%s: the press consumes nothing, the job makes Eld and 47 El back", who);
			check(name, p == Press::Defer && untouched && w.el == Stack - Need && w.eld == 1 && Conserved(w) && !gate.Take(ticket));
		}
		{
			World w;
			PressGate gate;
			uint32_t ticket = 0;
			PressOnce(w, gate, owner, true, false, ticket);
			std::snprintf(name, sizeof(name), "%s: a dropped job leaves the stack whole", who);
			check(name, w.el == Stack && w.eld == 0);
			RunJob(w, gate, ticket, owner, {.game = false});  // were it to run anyway, in a new game
			std::snprintf(name, sizeof(name), "%s: a stale job runs nothing", who);
			check(name, w.el == Stack && w.eld == 0);
		}
		for (const Job job : {Job {.game = false}, Job {.player = false}, Job {.handle = false}, Job {.sameRow = false},
		                      Job {.sameCube = false}}) {
			World w;
			PressGate gate;
			uint32_t ticket = 0;
			PressOnce(w, gate, owner, true, false, ticket);
			RunJob(w, gate, ticket, owner, job);
			std::snprintf(name, sizeof(name), "%s: job with game %d unit %d handle %d row %d its cube %d leaves the stack whole", who,
			              job.game, job.player, job.handle, job.sameRow, job.sameCube);
			check(name, w.el == Stack && w.eld == 0 && !gate.Take(ticket));
		}
		{
			World w;
			PressGate gate;
			uint32_t first = 0, second = 0;
			PressOnce(w, gate, owner, true, false, first);
			const Press again = PressOnce(w, gate, owner, true, false, second, {.now = PressGate::WaitMs + 1});  // the first was dropped
			RunJob(w, gate, first, owner, {});   // the old job, if it ever ran
			const bool stale = w.eld == 0;
			RunJob(w, gate, second, owner, {});
			RunJob(w, gate, second, owner, {});  // and no job runs twice
			std::snprintf(name, sizeof(name), "%s: stale and repeated jobs make one Eld, no duplicate", who);
			check(name, again == Press::Defer && stale && w.eld == 1 && Conserved(w));
		}
	}
	{
		World w;
		PressGate gate;
		uint32_t ticket = 0, other = 0;
		PressOnce(w, gate, Owner::Named, true, false, ticket);
		check("a second press before the job runs is refused", PressOnce(w, gate, Owner::Named, true, false, other) == Press::Refuse);
		RunJob(w, gate, ticket, Owner::Named, {});
		check("and the stack counts once", w.eld == 1 && Conserved(w));
	}
	{
		SameCube<2> cube;
		check("an empty cube proves nothing", !cube.Holds());
		cube.Expect(501);
		cube.Expect(502);
		cube.Found(501);
		cube.Found(501);  // one item listed twice is still one item
		check("a part of the presser's items is not its cube", !cube.Holds());
		cube.Found(700);
		cube.Found(502);
		check("every item of the presser's cube is", cube.Holds());
		cube.Expect(503);  // past the capacity: ignored, nothing written past the end
		check("items past the capacity are ignored", cube.Holds());
	}
	{
		PressGate gate;
		const uint32_t a = gate.Begin(1, 2, 0, {});
		check("one press at a time for a player", a != 0 && gate.Begin(1, 2, PressGate::WaitMs, {}) == 0);
		check("a press that could not be queued waits no more", gate.Take(a) && !gate.Take(a) && gate.Begin(1, 2, 0, {}) != 0);
		check("no ticket, no press", !gate.Take(0));
	}
	{
		// #2141: two games with the same unit ids, and two players of one game, press in the same update
		const Who who[] = {{.game = 1, .player = 2}, {.game = 2, .player = 2}, {.game = 1, .player = 3}};
		World w[3];
		PressGate gate;
		uint32_t ticket[3] = {};
		bool deferred = true;
		for (int i = 0; i < 3; ++i) deferred = PressOnce(w[i], gate, Owner::Named, true, false, ticket[i], who[i]) == Press::Defer && deferred;
		check("a press in another game or by another player waits beside the first", deferred);
		uint32_t other = 0;
		check("each still has one at a time", PressOnce(w[1], gate, Owner::Named, true, false, other, who[1]) == Press::Refuse);
		for (int i = 2; i >= 0; --i) RunJob(w[i], gate, ticket[i], Owner::Named, {});
		check("every job runs once", w[0].eld == 1 && w[1].eld == 1 && w[2].eld == 1 && Conserved(w[0]) && Conserved(w[1]) && Conserved(w[2]));
	}
	{
		// a job that never runs holds its player up for a second, and nobody else
		PressGate gate;
		const uint32_t dropped = gate.Begin(1, 2, 0, {});
		check("another game goes on", gate.Begin(2, 2, 1, {}) != 0);
		check("its player waits a second", gate.Begin(1, 2, PressGate::WaitMs, {}) == 0);
		const uint32_t fresh = gate.Begin(1, 2, PressGate::WaitMs + 1, {});
		check("then the next press takes its place", fresh != 0 && fresh != dropped && !gate.Take(dropped));
		const auto press = gate.Take(fresh);
		check("with a job of its own", press.has_value());
	}
	{
		// every place taken: refused, until the oldest have waited too long
		PressGate gate;
		bool all = true;
		for (int i = 0; i < PressGate::Slots; ++i) all = gate.Begin(i + 1, 2, 0, {}) != 0 && all;
		check("a full gate refuses", all && gate.Begin(1000, 2, 0, {}) == 0);
		check("and dropped jobs do not keep it full", gate.Begin(1000, 2, PressGate::WaitMs + 1, {}) != 0);
	}
	{
		// Corruption with wss x5: step 1 keeps wss x4, step 2 (the outcome row) keeps nothing; both stay in the batch
		int batch[3] = {};
		int count = 0;
		const int step1[] = {4}, step2[] = {7};
		check("step 1's leftover is kept", Append(batch, count, 3, step1, 1) && count == 1 && batch[0] == 4);
		check("a row that keeps nothing leaves the batch as it is", Append(batch, count, 3, step2, 0) && count == 1);
		check("step 2's leftover joins step 1's, not over it",
		      Append(batch, count, 3, step2, 1) && count == 2 && batch[0] == 4 && batch[1] == 7);
		const int many[] = {1, 2};
		check("a batch with no room refuses and adds nothing", !Append(batch, count, 3, many, 2) && count == 2);
	}
	{
		// #2955: focused Maps grid, both bumpers down before A, SDK undercounts the shared stack.
		using namespace pd2::affinity;
		for (int sdk : {0, 1}) {
			BasePress base;
			base.Begin(-1);
			base.Begin(1);
			const int had = CubeCount(sdk, 250, true);
			const int take = CubeTake(had, WithdrawMax);
			check("claim irra and send 50 of 250 without a base step",
			      PadCubeCandidate(Code("irra"), sdk, true, true) && take == 50 && had - take == 200 &&
			      base.End(1) == 0 && base.End(-1) == 0);
		}
		check("no guessed stacks for maps, boss maps, rolled items or unrelated singles",
		      !PadCubeCandidate(Code("m01"), 1, true, true) && !PadCubeCandidate(Code("dcma"), 1, true, true) &&
		      !PadCubeCandidate(Code("irra"), 1, true, false) && !PadCubeCandidate(Code("r01"), 1, true, true));
		check("pad requires a real stack, keyboard can move one", !CubeCount(0, 0, true) && !CubeCount(0, 1, true) &&
		      CubeCount(0, 1, false) == 1 && PadCubeCandidate(Code("r01"), 40, false, true));
		BasePress base;
		for (int dir : {-1, 1}) {
			base.Begin(dir);
			check("a lone bumper steps once on release", base.End(dir) == dir && base.End(dir) == 0);
		}
	}
	{
		// #2899: a Cube bind takes at most the max stack (50) off a stash tab's stack; the rest stays home, nothing made or lost
		using pd2::affinity::CubeTake;
		struct Case { int32_t had, take; };
		for (const Case c : {Case {255, 50}, Case {250, 50}, Case {51, 50}, Case {50, 50}, Case {2, 2}, Case {1, 1}}) {
			const int32_t take = CubeTake(c.had, 50), home = c.had - take;
			check("a Cube take gives the max stack or the whole stack", take == c.take && take + home == c.had && take <= 50);
		}
		check("an unreadable max stack caps at 50", CubeTake(250, 0) == 50 && CubeTake(40, 0) == 40);
		check("a larger max stack (a quiver) moves whole", CubeTake(350, 500) == 350);
		int32_t home = 255, cube = 0, presses = 0;
		while (home > 0) {  // repeated takes empty a 255 cell in 50s: 50 x5 + 5
			const int32_t take = CubeTake(home, 50);
			home -= take;
			cube += take;
			++presses;
		}
		check("repeated takes conserve the stack", cube == 255 && presses == 6);
	}
	{
		// #2899 backstop: a press whose leftover is past the max stack is refused with nothing consumed
		struct Stack { uint32_t have, need; };
		const auto press = [](Stack* stacks, int n, uint32_t& made) {
			for (int i = 0; i < n; ++i) {
				const uint32_t use = stacks[i].have < stacks[i].need ? stacks[i].have : stacks[i].need;
				if (use < stacks[i].have && !FitsOneStack(stacks[i].have - use, 50)) {
					return false;
				}
			}
			for (int i = 0; i < n; ++i) {  // the executor takes each stack whole and the rest is made back
				const uint32_t use = stacks[i].have < stacks[i].need ? stacks[i].have : stacks[i].need;
				stacks[i].have = Back(stacks[i].have, stacks[i].have - use, 0);
			}
			++made;
			return true;
		};
		uint32_t made = 0;
		Stack irra250[] = {{250, 1}};
		check("250 irra, need 1: refused, all 250 kept", !press(irra250, 1, made) && irra250[0].have == 250 && made == 0);
		Stack irra51[] = {{51, 1}};
		check("51 irra, need 1: runs, 50 back", press(irra51, 1, made) && irra51[0].have == 50 && made == 1);
		Stack exact[] = {{1, 1}};
		check("exact quantity: consumed, nothing back", press(exact, 1, made) && exact[0].have == 0 && made == 2);
		Stack bulk[] = {{60, 50}, {60, 50}, {60, 50}};
		check("bulk x50 with three stacks of 60: 10 + 10 + 10 back",
		      press(bulk, 3, made) && bulk[0].have == 10 && bulk[1].have == 10 && bulk[2].have == 10 && made == 3);
		Stack mixed[] = {{40, 1}, {255, 50}};
		check("two stacks, one leaving past 50: refused, both whole",
		      !press(mixed, 2, made) && mixed[0].have == 40 && mixed[1].have == 255 && made == 3);
		Stack again[] = {{50, 1}};
		for (int i = 0; i < 5; ++i) press(again, 1, made);
		check("repeated presses conserve units", again[0].have == 45 && made == 8);
		check("FitsOneStack: 50 fits, 51 does not, an unresolved max is 50",
		      FitsOneStack(50, 50) && !FitsOneStack(51, 50) && FitsOneStack(50, 0) && !FitsOneStack(249, 0) && FitsOneStack(300, 500));
	}
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
