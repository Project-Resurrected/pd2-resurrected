// Host regression for the Stack Manager placement order. Native placement clears
// the simulated client's cursor independently of the authoritative source.
#include "../core-rules/item/stack_split_guest.h"
#include <cstdio>
#include <cstdlib>

using namespace pd2::directsplit;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

namespace {
struct Fake {
	int held = 50, placed = 0, visible = 50, writes = 0;
	bool blocked = false, noCredit = false, noDebit = false, noRefund = false, noRefresh = false, uncertain = false;
	bool failedAfterExchange = false, corruptRefresh = false;
	bool refuseFirstRefund = false;
	bool Held(uint32_t id, uint32_t code, int n) const { return id == 7 && code == 11 && held == n; }
	int Limit() const { return 50; }
	int TargetCount() const { return uncertain && writes >= 2 ? -1 : placed; }
	bool ExchangeOne() {
		if (blocked || placed) return false;
		++writes;
		--held;
		placed = 1;
		visible = 0;
		return !failedAfterExchange;
	}
	bool SetHeld(int n) {
		++writes;
		if (n == held && corruptRefresh) ++n;
		if (n > held && refuseFirstRefund) {
			refuseFirstRefund = false;
			return false;
		}
		if ((n == held && noRefresh) || (n < held && noDebit) || (n > held && noRefund)) return false;
		visible = held = n;
		return true;
	}
	void SetTarget(int n) {
		++writes;
		if (!noCredit) placed = n;
	}
};

void GuestChecks() {
	using Grid = D2RL::Items::ItemContainer;
	Intent click {17, 1, {7, 11, 50, 0}, Grid::Inventory, 0, 9, 7};
	int sends = 0;
	auto uncertainSend = [&](const Intent&) { ++sends; return false; };
	CHECK(!SendIfSupported(false, click, uncertainSend) && !sends);
	CHECK(SendIfSupported(true, click, uncertainSend) && sends == 1);
	auto bad = click;
	bad.grid = Grid::Trade;
	CHECK(!bad.Valid());
	bad.grid = Grid::Cube;
	CHECK(!bad.Valid());
	bad.grid = Grid::SharedStash;
	bad.page = pd2::affinity::FirstReservedPage;
	CHECK(!bad.Valid());
	bad.page = 1;
	CHECK(bad.Valid());
	bad.seen.target = 8;
	bad.targetCount = 10;
	CHECK(!bad.Valid());

	Session session {.peer = 3, .token = 17};
	Fake f;
	uint64_t player = 0;
	int calls = 0;
	auto resolve = [&](uint64_t peer) { CHECK(peer == 3); return player; };
	auto transfer = [&](uint64_t owner, const Intent& i) {
		CHECK(owner == 42);
		++calls;
		if (i.targetCount != f.placed) return Result::Rejected;
		return TransferOne(i.seen, f);
	};
	auto receive = [&] { return session.Receive(3, click, resolve, transfer); };
	CHECK(receive() == Result::Rejected); // disconnected before the scheduled callback
	player = 42;
	CHECK(session.Receive(4, click, resolve, transfer) == Result::Rejected);
	click.session = 16;
	CHECK(receive() == Result::Rejected && !calls);
	click.session = 17;
	CHECK(receive() == Result::Committed && calls == 1 && f.held == 49 && f.placed == 1);
	f = {};
	CHECK(receive() == Result::Committed && calls == 1 && !f.writes);
	--click.x;
	CHECK(receive() == Result::Rejected && calls == 1);
	click.serial = 3;
	player = 43;
	CHECK(receive() == Result::Rejected && calls == 1);
	player = 42;
	click.seen.quantity = 49;
	CHECK(receive() == Result::Rejected && !f.writes);
	click.seen.quantity = 50;
	click.serial = 2;
	CHECK(receive() == Result::Rejected && !f.writes);
	click.serial = 4;
	click.seen.target = 8;
	click.targetCount = 48;
	f.placed = 47;
	CHECK(receive() == Result::Rejected && !f.writes);
	++click.serial;
	f.placed = 48;
	f.noCredit = true;
	f.refuseFirstRefund = true;
	CHECK(receive() == Result::Rejected && f.held == 50 && f.placed == 48);
	++click.serial;
	f.noCredit = false;
	CHECK(receive() == Result::Committed && f.held == 49 && f.placed == 49 && f.visible == 49);
	++click.serial;
	click.seen.quantity = click.targetCount = 49;
	f.uncertain = true;
	// Make the first read visible, then fail readback after the credit.
	f.writes = 0;
	CHECK(receive() == Result::IntegrityFailure && f.held + f.placed == 98);
	++click.serial;
	f = {};
	f.placed = 48;
	click.seen.quantity = 50;
	click.targetCount = 48;
	CHECK(receive() == Result::Rejected && !f.writes);
	session = {.peer = 3, .token = 18};
	CHECK(receive() == Result::Rejected && !f.writes);
	click.session = 18;
	CHECK(receive() == Result::Committed && f.held + f.placed == 98);
}
}

int main() {
	GuestChecks();
	const Request empty {7, 11, 50, 0}, merge {7, 11, 50, 8};
	Fake repeated;
	for (int n = 50; n >= 2; --n) {
		repeated.placed = 0;
		CHECK(TransferOne({7, 11, n, 0}, repeated) == Result::Committed);
		CHECK(repeated.visible == n - 1 && repeated.held == n - 1 && repeated.placed == 1);
	}
	CHECK(TransferOne({7, 11, 1, 0}, repeated) == Result::Rejected);
	Fake f;
	f.placed = 48;
	CHECK(TransferOne(merge, f) == Result::Committed);
	CHECK(f.held == 49 && f.placed == 49 && f.visible == 49);
	CHECK(TransferOne(merge, f) == Result::Rejected); // repeated stale input
	CHECK(TransferOne({7, 11, 49, 8}, f) == Result::Committed);
	CHECK(TransferOne({7, 11, 48, 8}, f) == Result::Rejected);
	CHECK(f.held == 48 && f.placed == 50);
	f = {};
	f.blocked = true;
	CHECK(TransferOne(empty, f) == Result::Rejected);
	CHECK(TransferOne({9, 11, 50, 0}, f) == Result::Rejected);
	CHECK(TransferOne({7, 12, 50, 0}, f) == Result::Rejected);
	CHECK(TransferOne({7, 11, 50, 7}, f) == Result::Rejected);
	CHECK(TransferOne(merge, f) == Result::Rejected);
	CHECK(f.writes == 0);
	f.placed = 10;
	f.noDebit = true;
	CHECK(TransferOne(merge, f) == Result::Rejected && f.placed == 10);
	f.noDebit = false;
	f.noCredit = true;
	CHECK(TransferOne(merge, f) == Result::Rejected && f.held == 50 && f.placed == 10);
	f.noRefund = true;
	CHECK(TransferOne(merge, f) == Result::IntegrityFailure);
	f = {};
	f.placed = 10;
	f.uncertain = true;
	CHECK(TransferOne(merge, f) == Result::IntegrityFailure && f.held == 49 && f.placed == 11);
	f = {};
	f.noRefresh = true;
	CHECK(TransferOne(empty, f) == Result::RefreshFailed && f.held == 49 && f.placed == 1);
	f = {};
	f.failedAfterExchange = true;
	CHECK(TransferOne(empty, f) == Result::IntegrityFailure && f.held == 49 && f.placed == 1);
	f = {};
	f.corruptRefresh = true;
	CHECK(TransferOne(empty, f) == Result::IntegrityFailure);
	std::puts("Direct split checks passed");
}
