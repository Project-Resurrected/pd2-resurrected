// Host regression for the Stack Manager placement order. Native placement clears
// the simulated client's cursor independently of the authoritative source.
#include "../core-rules/item/stack_split_transaction.h"
#include <cstdio>
#include <cstdlib>

using namespace pd2::directsplit;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

namespace {
struct Fake {
	int held = 50, placed = 0, visible = 50, writes = 0;
	bool blocked = false, noCredit = false, noDebit = false, noRefund = false, noRefresh = false, uncertain = false;
	bool Held(uint32_t id, uint32_t code, int n) const { return id == 7 && code == 11 && held == n; }
	int Limit() const { return 50; }
	int TargetCount() const { return uncertain && writes >= 2 ? -1 : placed; }
	bool ExchangeOne() {
		if (blocked || placed) return false;
		++writes;
		--held;
		placed = 1;
		visible = 0;
		return true;
	}
	bool SetHeld(int n) {
		++writes;
		if ((n == held && noRefresh) || (n < held && noDebit) || (n > held && noRefund)) return false;
		visible = held = n;
		return true;
	}
	void SetTarget(int n) {
		++writes;
		if (!noCredit) placed = n;
	}
};
}

int main() {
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
	std::puts("Direct split checks passed");
}
