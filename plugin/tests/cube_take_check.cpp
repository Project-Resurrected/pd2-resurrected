// #2131: a LAN host's executeTransaction refuses a stash input. The Cube take of a stack past 50 then cuts natively.
#include "hotkeys.h"

namespace {
using D2RL::Items::Result;
int transactions = 0, cuts = 0;
Result Take(bool exact, Result transaction, Result cut) {
	transactions = cuts = 0;
	return hotkeys::TakeToCube(exact, [&]() noexcept { ++transactions; return transaction; },
	                           [&]() noexcept { ++cuts; return cut; });
}
}  // namespace

int main() {
	if (Take(true, Result::Success, Result::Conflict) != Result::Success || transactions != 1 || cuts) return 1;
	if (Take(true, Result::Unavailable, Result::Success) != Result::Success || transactions != 1 || cuts != 1) return 2;
	if (Take(false, Result::Success, Result::Success) != Result::Success || transactions || cuts != 1) return 3;  // misread count
	return Take(true, Result::Unavailable, Result::Conflict) == Result::Conflict && cuts == 1 ? 0 : 4;  // a full Cube moves nothing
}
