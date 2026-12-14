#include "potion_state54.h"

using namespace pd2r::potion54;

static_assert(GateSkips(CmdUseItem) && GateSkips(CmdUseBeltItem));
static_assert(!GateSkips(0x0c) && !GateSkips(0x21) && !GateSkips(0x3c) && !GateSkips(0x1f) && !GateSkips(0x126));

static_assert(!BeltBlocked(false, true, 1));     // alive and uninterruptable: the potion is used
static_assert(!BeltBlocked(false, false, 0));
static_assert(BeltBlocked(false, true, 0));      // uninterruptable with no life: blocked, as in 1.13c
static_assert(BeltBlocked(false, true, -256));
static_assert(BeltBlocked(true, false, 1 << 8));  // a pending item stays blocked
static_assert(BeltBlocked(true, true, 1 << 8));

int main() {
	return 0;
}
