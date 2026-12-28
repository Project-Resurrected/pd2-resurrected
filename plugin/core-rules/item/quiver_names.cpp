// Anya puts a name on quivers, as in PD2 (#2029, #3717).
//
// PD2 NOPs two tests in 1.13c's "can this item be personalized" (D2Common #10796, +0x24132..+0x24147). D2R's twin (3.4
// 0x36b1d0: the client asks at 0x1e38b6 and 0x1e59a7, the server at 0x4fcb6e) makes the same tests on the item's type
// (0x372c90, items +0x12e): 7 (`play`, a player's ear), 5 (`bowq`) and 6 (`xboq`) are refused. PD2 drops 5 and 6, the
// quivers, and misc.txt sets `Nameable` on exactly its six quivers. The ear's test and every later one stay.
// No SDK service reaches the check: a byte patch of both jumps, found by signature.
#include "shared.h"

#include "sig.h"

namespace {

// cmp eax,7; je; mov rcx,rdi; call type; cmp eax,5; je; mov rcx,rdi; call type; cmp eax,6; je
constexpr const char* QuiverTests = "83 f8 07 74 7e 48 8b cf e8 ?? ?? ?? ?? 83 f8 05 74 71 48 8b cf e8 ?? ?? ?? ?? 83 f8 06 74 64";
constexpr int BowQuiverAt = 16, CrossbowQuiverAt = 29;  // the two je

}  // namespace

static void InstallItemQuiverNames(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	static constexpr uint8_t Bow[] = {0x74, 0x71}, Crossbow[] = {0x74, 0x64}, Nop[] = {0x90, 0x90};
	uint64_t bow = 0;
	uint64_t crossbow = 0;
	const bool found = sigscan::ScanUnique(context->exeBase, QuiverTests, BowQuiverAt, &bow) == 1 &&
	                   sigscan::ScanUnique(context->exeBase, QuiverTests, CrossbowQuiverAt, &crossbow) == 1;
	const D2RL::Mutations::BytePatchRequest patches[] = {
	    {.structSize = D2RL::Mutations::BytePatchRequestSize, .rva = bow, .expected = Bow,
	     .expectedSize = sizeof(Bow), .bytes = Nop, .size = sizeof(Nop)},
	    {.structSize = D2RL::Mutations::BytePatchRequestSize, .rva = crossbow, .expected = Crossbow,
	     .expectedSize = sizeof(Crossbow), .bytes = Nop, .size = sizeof(Nop)}};
	rule(found && PatchBytesTogether(context, patches, std::size(patches)), "personalized quivers");
}
PD2R_ITEM_RULE(InstallItemQuiverNames, 280)
