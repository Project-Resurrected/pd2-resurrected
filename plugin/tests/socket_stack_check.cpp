// Host checks for socket_stack.h. A socket click on a held stack is refused before anything moves (D2R's click handler
// asserts on a 0 from the insert, so the insert itself is never refused), a later game update splits the stack atomically
// (SplitOff, keep 1), and the next click inserts one. Every path keeps the stack's units: either one is socketed and the
// other N-1 are with the owner, or nothing is socketed and all N are with the owner.
#include "socket_stack.h"

#include <cstdio>
#include <initializer_list>

using namespace pd2::socketstack;
namespace items = D2RL::Items;

namespace {

int fail = 0;

void check(const char* name, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
	fail += ok ? 0 : 1;
}

// What happens to the split job queued by the first click
enum class Job {
	Runs,        // the job runs and the player still holds the stack
	Discarded,   // dropped before it runs (a session reset, a new game)
	PlayerLeft,  // the job runs, but its player disconnected: no stack is found
	NoRoom,      // the job runs and the rest cannot be made (a full inventory)
	Rejected,    // the exchange fails before commit, with no separate edit or undo available
};

// One owner's units: on the cursor, in the inventory, in the target's sockets
struct World {
	int32_t cursor = 0, inventory = 0, socket = 0;
	int32_t classified = 0;  // what the handler saw on the first click
};

// D2R's handler for one click: the classifier result (the hook's), then the insert only for SocketAccepted. The insert takes
// the whole cursor unit, as D2R's does.
void Click(World& w) {
	const int32_t native = w.cursor > 0 ? SocketAccepted : 1;
	w.classified = RefusesHeldStack(native, w.cursor > 0, w.cursor) ? SocketRefused : native;
	if (w.classified == SocketAccepted) {
		w.socket += w.cursor;
		w.cursor = 0;
	}
}

// The game update that runs the queued split (SplitStacks: the stack still held by that player, keep 1)
void RunJob(World& w, Job job) {
	if (job == Job::Discarded) {
		return;
	}
	if (job == Job::PlayerLeft) {
		return;
	}
	const items::ItemInfo source {.structSize = items::ItemInfoSize, .handle = 42, .code = items::MakeItemCode("r01"), .quantity = w.cursor};
	const auto status = SplitOff(7, source, 1, [&](const items::Transaction& tx) {
		check("one exchange for the requesting player and source",
		      tx.player == 7 && tx.inputCount == 1 && tx.inputs->item == 42 && tx.outputCount == 1 &&
		          tx.outputCapacity == 1 && tx.outputItems && *tx.outputItems == D2RL::InvalidItemHandle);
		check("the inventory output matches the partial debit",
		      tx.outputs->destination.container == items::ItemContainer::Inventory && tx.outputs->code == source.code &&
		          tx.outputs->quantity == tx.inputs->quantity && tx.inputs->quantity == static_cast<uint32_t>(w.cursor - 1));
		// Model the SDK commit boundary: staged items are private. No caller-side edit or destroy can rescue a failed split.
		if (job == Job::NoRoom) return items::Result::Conflict;
		if (job == Job::Rejected) return items::Result::PolicyRejected;
		w.cursor -= static_cast<int32_t>(tx.inputs->quantity);
		w.inventory += static_cast<int32_t>(tx.outputs->quantity);
		return items::Result::Success;
	});
	check("a rejection is reported to the caller", job != Job::Rejected || status == items::Result::PolicyRejected);
}

auto Play(int32_t stack, Job job) -> World {
	World w {.cursor = stack};
	Click(w);
	RunJob(w, job);
	return w;
}

// The server already committed the split. A client waiting for the refused click needs the same cursor item again.
struct CursorService {
	items::ItemInfo current;
	items::Result reply = items::Result::Success;
	mutable int sends = 0;

	auto getItemInfo(const D2RL::PluginContext*, D2RL::ItemHandle handle, items::ItemInfo* info) const -> items::Result {
		*info = current;
		return handle == current.handle ? items::Result::Success : items::Result::StaleHandle;
	}

	auto editItem(const D2RL::PluginContext*, D2RL::PlayerHandle player, D2RL::ItemHandle handle,
	              const items::ItemEdit* edit) const -> items::Result {
		++sends;
		check("refresh only republishes the owner's current cursor count",
		      player == 7 && handle == current.handle && edit->fields == items::EditFieldBit(items::EditField::Quantity) &&
		          edit->quantity == static_cast<uint32_t>(current.quantity));
		return reply;
	}
};

void CheckRefresh(int32_t quantity, int32_t keep) {
	const items::ItemInfo source {.structSize = items::ItemInfoSize, .handle = 42, .runtimeId = 13,
	                              .container = items::ItemContainer::Cursor, .quantity = quantity};
	CursorService service {source};
	const auto refresh = [&]() { return RefreshCursor(nullptr, service, 7, source, keep); };
	check("never write through a stale pre-split count", refresh() == items::Result::Conflict && service.sends == 0);
	service.current.quantity = keep;
	check("send the committed cursor stack once", refresh() == items::Result::Success && service.sends == 1);
	service.reply = items::Result::Busy;
	check("a rejected refresh has no fallback edit", refresh() == items::Result::Busy && service.sends == 2);
	service.current.container = items::ItemContainer::Inventory;
	check("never refresh a stored item", refresh() == items::Result::Conflict && service.sends == 2);
	service.current.container = items::ItemContainer::Cursor;
	++service.current.runtimeId;
	check("never refresh a replacement item", refresh() == items::Result::Conflict && service.sends == 2);
}

}  // namespace

int main() {
	check("an accepted click of a held stack is refused", RefusesHeldStack(SocketAccepted, true, 2));
	check("a single goes through D2R's path", !RefusesHeldStack(SocketAccepted, true, 1));
	check("a source not on the cursor is never split", !RefusesHeldStack(SocketAccepted, false, 10));
	check("a click the classifier already refused stays its own", !RefusesHeldStack(1, true, 10) && !RefusesHeldStack(4, true, 10));
	check("the refusal is one of the classifier's own results", SocketRefused != SocketAccepted && SocketRefused >= 0 && SocketRefused <= 4);

	CheckRefresh(10, 4);
	for (const int32_t n : {2, 10}) {
		CheckRefresh(n, 1);
		const World first = Play(n, Job::Runs);
		check(n == 2 ? "N=2: the first click inserts nothing" : "N=10: the first click inserts nothing",
		      first.classified == SocketRefused && first.socket == 0);
		check(n == 2 ? "N=2: the split leaves one on the cursor, one in the inventory"
		             : "N=10: the split leaves one on the cursor, nine in the inventory",
		      first.cursor == 1 && first.inventory == n - 1);
		World second = first;
		Click(second);
		check(n == 2 ? "N=2: the second click inserts one through D2R" : "N=10: the second click inserts one through D2R",
		      second.classified == SocketAccepted && second.socket == 1 && second.cursor == 0 && second.inventory == n - 1);

		for (const Job job : {Job::Discarded, Job::PlayerLeft, Job::NoRoom, Job::Rejected}) {
			const World w = Play(n, job);
			check(n == 2 ? "N=2: a job that cannot split leaves all of the stack on the cursor"
			             : "N=10: a job that cannot split leaves all of the stack on the cursor",
			      w.socket == 0 && w.cursor == n && w.inventory == 0);
			World retry = w;
			Click(retry);
			check(n == 2 ? "N=2: the next click is refused again, nothing inserted" : "N=10: the next click is refused again, nothing inserted",
			      retry.socket == 0 && retry.cursor == n);
		}
		World retry = Play(n, Job::Rejected);
		Click(retry);
		RunJob(retry, Job::Rejected);
		check("repeated rejection cannot mint a remainder", retry.cursor == n && retry.inventory == 0 && retry.socket == 0);
		Click(retry);
		RunJob(retry, Job::Runs);
		Click(retry);
		check("recovery inserts exactly one and keeps the rest", retry.cursor == 0 && retry.inventory == n - 1 && retry.socket == 1);
		for (const Job job : {Job::Runs, Job::Discarded, Job::PlayerLeft, Job::NoRoom, Job::Rejected}) {
			World w = Play(n, job);
			Click(w);
			const bool split = w.socket == 1 && w.cursor + w.inventory == n - 1;
			const bool whole = w.socket == 0 && w.cursor + w.inventory == n;
			check(n == 2 ? "N=2: one inserted and N-1 kept, or none inserted and N kept"
			             : "N=10: one inserted and N-1 kept, or none inserted and N kept",
			      split != whole);
		}
	}

	const World single = Play(1, Job::Runs);
	check("a single is inserted on the first click, no split", single.classified == SocketAccepted && single.socket == 1 &&
	                                                                single.cursor == 0 && single.inventory == 0);

	int calls = 0;
	for (const int32_t keep : {-1, 0, 4, 5}) {
		const items::ItemInfo source {.structSize = items::ItemInfoSize, .quantity = 4};
		check("invalid or unnecessary splits never call the SDK",
		      SplitOff(7, source, keep, [&](const items::Transaction&) {
			      ++calls;
			      return items::Result::Success;
		      }) == items::Result::InvalidArgument && calls == 0);
	}
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
