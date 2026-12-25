// PD2's stacks in the RotW stash tabs (Gems, Materials, Runes; #1537). A tab slot is one item with a count byte (item
// data +0x9c, at most 255, saved as 8 bits) that D2R's deposit raises by one and its withdraw lowers by one, handing out a
// new single. PD2 makes gems, runes and the other AdvancedStashStackable rows stackable, so a deposited stack of 12
// counted as one and 11 were lost. On a top-up, the server sends one update for each add that actually succeeds.
// D2R detaches the source before the add, and a null add does not get it back (game check, #2616), so only a stack that
// fits whole is taken: one that does not is refused before it moves and split to what fits for the next click (#2616,
// QueueStackSplit in socket_rules.cpp).
//
// The deposit (0x4f92f0 on 93847 and 1.4.0's 95032, drag and Ctrl-click alike) runs on the server:
//   lookup 0x4f9887: (stash proxy rdi, item class r15d) -> the class's slot item, plain D2R code.
//   count  0x4f9898: (slot item) -> u8 through a D2RLoader .maho thunk (D2RCore #109), then `cmp al,0x63; jb` accepts.
//   add    0x4f9cd3: (stash proxy, item class) -> slot item through another .maho thunk
//          (D2RCore IncrementAdvancedStashItemQuantity), +1. An empty cell reaches it after TryInsertAdvancedStashMaterial.
//          The caller destroys the detached source only on the successful top-up path (0x4f9ea7).
//          A null slot takes a put-back path (0x4f9cf8) that loses the detached source (game check, #2616).
// No PluginSDK service sees these tabs (its stash moves cover the normal grids only), and loader 1.4 owns the .maho
// thunks and their call sites (#2694). So nothing of the loader's is written: each call's own D2R code right after it
// (the count's `cmp; jb`, the add's `mov r15,rax; test; jne`) becomes a call to a relay stub near the image plus the
// same branch, by a MutationService byte patch. The stub hands the registers C++ cannot read (rbx item, rbp frame,
// rdi proxy, r15 class) to the C++ relay and redoes the replaced instructions. D2RCore's add is only called, as the
// native call does.
#include "stash_stacks.h"
#include "part_registry.h"

#include "item_rules.h"
#include "log.h"
#include "pd2_engine.h"
#include "sig_hook.h"
#include "socket_rules.h"
#include "stash_stack.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <D2RLPlugin/mutations.h>

#include <atomic>
#include <cstdio>
#include <cstring>

// item/patches.cpp and item/crushing_blow.cpp: MutationService byte patches in one transaction; a page within rel32 reach
auto PatchBytesTogether(const D2RL::PluginContext* context, const D2RL::Mutations::BytePatchRequest* patches, size_t count) noexcept
    -> bool;
namespace itemrules {
auto AllocateRelay(uint64_t image) noexcept -> uint8_t*;
}

namespace {

using itemrules::AllocateRelay;

using d2r::Unit;
using namespace pd2::stashstack;

// The deposit function spills argument 2 (the depositing player) at [rsp+0x68], which Depositor reads below.
constexpr const char* DepositPattern =
    "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8d 6c 24 f8 48 81 ec 08 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 f8 8b 45 70 "
    "48 89 54 24 68";
constexpr uint8_t DepositEntry[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
                                    0x48, 0x8d, 0x6c, 0x24, 0xf8};
sigscan::Entry DepositPrologue {"StashTabDepositPrologue", "stash tabs", sigscan::Kind::Code, 0, 0, DepositPattern};

// `mov edx,r15d / mov rcx,rdi / call HasSlot / mov edx,r15d / mov rcx,rdi / movzx r12d,al / call SlotOf / test r12b,r12b /
// je / mov rcx,rax / call count thunk / cmp al,0x63 / jb accept / mov rcx,[rsp+0x68] / mov edx,0x14` (0x4f9872)
constexpr const char* CountPattern = "41 8b d7 48 8b cf e8 ?? ?? ?? ?? 41 8b d7 48 8b cf 44 0f b6 e0 e8 ?? ?? ?? ?? 45 84 e4 0f 84 ?? ?? ?? ?? "
                                     "48 8b c8 e8 ?? ?? ?? ?? 3c 63 0f 82 ?? ?? ?? ?? 48 8b 4c 24 68 ba 14 00 00 00";
sigscan::Entry CountCheckSite {"StashTabCountCheck", "stash tabs", sigscan::Kind::Code, 0, 0, CountPattern};
sigscan::Entry SlotOfCall {"StashTabSlotOf", "stash tabs", sigscan::Kind::Rip, 22, 26, CountPattern};
constexpr uint32_t CountCheckCall = 38;
// `cmp al,0x63 / jb rel32 / mov rcx,[rsp+0x68]` becomes `call stub / jb rel32 / nop nop` (the stub loads rcx)
constexpr uint32_t CountPatchAt = 43, CountPatchSize = 13, CountJccAt = 2;
// `mov r15,rax / test rax,rax / jne rel32` becomes `call stub / jne rel32 / nop`
constexpr uint32_t AddPatchAt = 11, AddPatchSize = 12, AddJccAt = 6;
// the add call, and after it the caller's own update send: `mov rcx,[rbp-0x78] / mov r8,r15 / ... mov rdx,rdi / ...
// mov [rsp+0x20],2 / call` with the position dwords at rbp-0x50, -0x4c, -0x44, -0x48 (93847: 0x4f9cd3, 0x4f9eed)
sigscan::Entry ServerAddSite {"StashTabServerAdd", "stash tabs", sigscan::Kind::Code, 0, 0,
                              "41 8b d7 48 8b cf e8 ?? ?? ?? ?? 4c 8b f8 48 85 c0 0f 85 ?? ?? ?? ?? "
                              "44 8d 48 01 40 88 74 24 20 4c 8d 45 98 49 8b ce 48 8d 55 b0 e8 ?? ?? ?? ?? 84 c0"};
constexpr uint32_t ServerAddCall = 6;
// The caller's own update send, which also checks the frame: `mov edx,1 / mov rcx,r15 / call SetItemSending / mov eax,[rbp-0x48]
// / mov r9d,0x2000 / ... / the position dwords at rbp-0x50, -0x4c, -0x44, -0x48 / mov [rsp+0x20],2 / call SendItem / xor edx,edx
// / mov rcx,r15 / call SetItemSending` (93847: 0x4f9eac). The three calls give the engine functions, so nothing is a fixed RVA:
//   SendItem (game, owner, item, flags, mode, 4 position dwords): item update to clients
//   SetItemSending (item, on): the caller brackets its 0x2000 send with it
constexpr const char* SendPattern =
    "ba 01 00 00 00 49 8b cf e8 ?? ?? ?? ?? 8b 45 b8 41 b9 00 20 00 00 48 8b 4d 88 4d 8b c7 89 44 24 40 48 8b d7 8b 45 bc 89 44 "
    "24 38 8b 45 b4 89 44 24 30 8b 45 b0 89 44 24 28 c7 44 24 20 02 00 00 00 e8 ?? ?? ?? ?? 33 d2 49 8b cf e8 ?? ?? ?? ??";
sigscan::Entry SetSendingOnCall {"StashTabSetSendingOn", "stash tabs", sigscan::Kind::Rip, 9, 13, SendPattern};
sigscan::Entry SendItemCall {"StashTabSendItem", "stash tabs", sigscan::Kind::Rip, 66, 70, SendPattern};
sigscan::Entry SetSendingOffCall {"StashTabSetSendingOff", "stash tabs", sigscan::Kind::Rip, 76, 80, SendPattern};
constexpr int32_t CountByte = 0x9c;  // item data

using DepositFn = void (*)(void*, Unit*, uint32_t, uint32_t, uint32_t, uint32_t, int32_t) noexcept;
DepositFn g_deposit = nullptr;
bool g_stacksReady = false;
using CountFn = uint8_t (*)(Unit* slotItem) noexcept;
using AddFn = Unit* (*)(void* proxy, uint64_t itemClass) noexcept;
using SendFn = void (*)(void* game, void* owner, Unit* item, uint32_t flags, uint32_t mode, uint32_t a, uint32_t b, uint32_t c,
                        uint32_t d) noexcept;
CountFn g_count = nullptr;  // D2RCore's functions behind the thunks: read from the slots, only called
AddFn g_add = nullptr;
using SlotOfFn = Unit* (*)(void* proxy, uint32_t itemClass) noexcept;
SlotOfFn g_slotOf = nullptr;
std::atomic<uint32_t> g_deposits {0}, g_refused {0}, g_splits {0}, g_emptyCells {0};
const volatile uint32_t* g_coreLimit = nullptr;  // D2RCore's set_materials_limit, found at install (CoreCountLimit)
std::atomic<int32_t> g_cap {TabMax};               // lowered to the count where D2RCore's add refused anyway
std::atomic<bool> g_capWarned {false};

// D2RCore's limit now, so the fit check and D2RCore's add always agree (#2656)
auto Limit() noexcept -> int32_t {
	const int32_t core = g_coreLimit != nullptr ? CoreLimit(*g_coreLimit) : 0;
	const int32_t cap = g_cap.load();
	return core < cap ? core : cap;
}

auto Quantity(Unit* item) noexcept -> int32_t {
	return item == nullptr ? 0 : d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
	                               item, d2r::rva::StatQuantity, 0);
}

auto CountField(Unit* slot) noexcept -> uint8_t* {
	auto* data = slot != nullptr ? d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitItemData)(slot) : nullptr;
	return data != nullptr ? data + CountByte : nullptr;
}

// A stack that does not fit whole stays where it is, and is split to what fits (`keep`) in a later game update
void Refuse(Unit* player, uint32_t itemId, int32_t keep) noexcept {
	const bool split = player != nullptr && keep > 0 && QueueStackSplit(d2r::At<uint32_t>(player, d2r::rva::UnitIdField), itemId, keep);
	(split ? g_splits : g_refused).fetch_add(1);
}

void Deposit(void* game, Unit* player, uint32_t itemId, uint32_t stashId, uint32_t ownerId, uint32_t position,
             int32_t access) noexcept {
	const auto find = d2r::Engine<Unit* (*)(void*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit);
	const int32_t units = Units(Quantity(game != nullptr ? find(game, 4, itemId) : nullptr));
	if (!g_stacksReady && units > 1) {
		g_refused.fetch_add(1);
		return;
	}
	// past the limit even an empty cell cannot take it, and an empty cell skips Count: refuse here, before the source moves
	if (const TopUp t = TopUpOf(0, units, Limit()); g_stacksReady && t.left > 0) {
		Refuse(player, itemId, t.added);
		return;
	}
	g_deposit(game, player, itemId, stashId, ownerId, position, access);
}

// The depositing player: the deposit function's own second argument, which its prologue spills to [rsp+0x68] (rsp =
// rbp-0x100, so rbp-0x98; DepositPrologue checks the bytes at install); the item's own owner id reads -1 by then.
auto Depositor(const uint8_t* rbp) noexcept -> Unit* {
	return *reinterpret_cast<Unit* const*>(rbp - 0x98);
}

// The count relay, after D2RCore's count getter returned `native` for the class's slot: D2R then compares the byte with a
// fixed 99 (`cmp al,0x63; jb`), whatever set_materials_limit says, so answer 0 while the slot takes the whole stack under
// D2RCore's limit and 255 when it does not (#1767, #2616).
auto CountRelay(uint64_t native, void* proxy, Unit* item, uint8_t* rbp, uint64_t itemClass) noexcept -> uint8_t {
	if (!g_stacksReady) {
		return static_cast<uint8_t>(native);
	}
	// the slot's own count byte (D2RCore's getter read 0 for a slot of 1 in game); SlotOf is the lookup D2R just made
	const auto* field = CountField(g_slotOf(proxy, static_cast<uint32_t>(itemClass)));
	const uint8_t count = field != nullptr ? *field : 0;
	const int32_t limit = Limit();
	const int32_t quantity = Quantity(item);
	if (!Takes(count, quantity, limit)) {
		Refuse(Depositor(rbp), item != nullptr ? d2r::At<uint32_t>(item, d2r::rva::UnitIdField) : 0, TopUpOf(count, quantity, limit).added);
	}
	return CountAnswer(count, quantity, limit);
}

// The add relay, after D2RCore's first add returned `slot` (null: it failed) for the deposited item `rbx`
auto AddRelay(Unit* slot, void* proxy, uint64_t itemClass, Unit* rbx, uint8_t* rbp) noexcept -> Unit* {
	if (!g_stacksReady || slot == nullptr) {
		return slot;
	}
	const int32_t wanted = Units(Quantity(rbx));
	if (wanted == 1) {
		g_deposits.fetch_add(1);
		return slot;
	}
	auto* count = CountField(slot);
	if (slot == rbx && count != nullptr) {
		// The new slot owns this very item. Its first update carries the count byte to the client. Deposit refused a stack
		// past Limit() before the source moved; without that guard the byte may pass the limit (D2RCore then adds no more),
		// which still keeps every unit (misc maxstack is at most 50).
		*count = static_cast<uint8_t>(wanted > TabMax ? TabMax : wanted);
		g_deposits.fetch_add(1);
		g_emptyCells.fetch_add(1);
		return slot;
	}
	const uint8_t first = count == nullptr ? 0 : *count;
	const int32_t units = TopUpOf(first > 0 ? first - 1 : 0, wanted, Limit()).added;
	void* const game = *reinterpret_cast<void**>(rbp - 0x78);
	const auto at = [rbp](int32_t off) { return *reinterpret_cast<uint32_t*>(rbp + off); };
	const auto publish = [&]() {
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(SetSendingOnCall.rva)(slot, 1);
		d2r::Engine<SendFn>(SendItemCall.rva)(game, proxy, slot, 0x2000, 2, at(-0x50), at(-0x4c), at(-0x44), at(-0x48));
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(SetSendingOffCall.rva)(slot, 0);
	};
	const auto keepSource = [rbx](int32_t left) {
		d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(
		    rbx, d2r::rva::StatQuantity, left, 0);
	};
	int32_t lost = 0;
	const bool allAdded = FinishTopUp(
	    wanted, units, [&]() { return g_add(proxy, itemClass) != nullptr; }, publish,
	    [&](int32_t left) {
		    keepSource(left);
		    lost = left;
	    });
	g_deposits.fetch_add(1);
	if (!allAdded && count != nullptr) {
		// Takes used D2RCore's own limit, so D2RCore refused for another reason: later fit checks stop at this count (#2656)
		g_cap = *count;
		if (!g_capWarned.exchange(true)) {
			plog::Warn("stash tabs: D2RCore's add stopped at %d (limit %d): a deposit lost %d of %d units; deposits now stop at %d", *count,
			           CoreLimit(*g_coreLimit), lost, wanted, *count);
		}
	}
	return allAdded ? slot : nullptr;
}

// One site's relay patch: its live stock bytes as expected, the call to `stub` and the same branch as the new bytes
struct SitePatch {
	uint8_t stock[16];
	uint8_t bytes[16];
	D2RL::Mutations::BytePatchRequest request;
};
auto PrepareSite(const sigscan::Entry& site, uint32_t at, uint32_t size, uint32_t jccAt, const uint8_t* stub, SitePatch& out) noexcept
    -> bool {
	const uint64_t rva = site.rva + at;
	std::memcpy(out.stock, reinterpret_cast<const void*>(d2r::imageBase + rva), size);
	out.request = {.structSize = D2RL::Mutations::BytePatchRequestSize,
	               .rva = rva,
	               .expected = out.stock,
	               .expectedSize = size,
	               .bytes = out.bytes,
	               .size = size};
	return RelayPatch(d2r::imageBase + rva, reinterpret_cast<uint64_t>(stub), out.stock, jccAt, size, out.bytes);
}

// D2RCore's function behind the .maho thunk the E8 at `site` + `call` reaches; read only, never written (#2694)
auto CoreFunction(const sigscan::Entry& site, uint32_t call) noexcept -> uint64_t {
	const uint64_t slot = ThunkSlotRva(site, call);
	return slot != 0 ? *reinterpret_cast<const uint64_t*>(d2r::imageBase + slot) : 0;
}

}  // namespace

auto InstallStashStacks(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	sigscan::Entry* const own[] = {&CountCheckSite, &SlotOfCall,        &ServerAddSite,  &SetSendingOnCall,
	                               &SendItemCall,   &SetSendingOffCall, &DepositPrologue};
	sigscan::Resolve(own, 7, context->exeBase, nullptr, 0);
	for (const sigscan::Entry* e : own) {
		plog::Info("stash tabs: %s %s (rva 0x%llx)", e->name, sigscan::StateText(e->state), static_cast<unsigned long long>(e->rva));
	}
	// D2R's own deposit counts a stack as one and loses the rest. Two guards, each enough alone: the entry hook refuses every
	// stack while g_stacksReady is false, and the relays take stacks whole (the count relay refuses one that does not fit).
	// No PluginSDK service can refuse a deposit into these tabs (DataTableService is read-only, item events skip them), so
	// with neither guard the report says stacks are unsafe.
	const bool guard = d2r::sig::FindUnit.state == sigscan::State::Ok &&
	                   sigscan::HookBySignature(context, "StashTabDeposit", DepositPattern, 0, DepositEntry, sizeof(DepositEntry), &Deposit,
	                                            &g_deposit);
	const auto fail = [&](const char* why) {
		if (guard) {
			std::snprintf(report, reportSize, "stash tabs refuse stacks (%s)", why);
		} else {
			std::snprintf(report, reportSize, "stash tabs UNSAFE: stacks lose units (stack guard not installed; %s)", why);
			plog::Error("stash tabs: no stack guard and no relays (%s): a stack put into a stash tab loses all but one unit", why);
		}
		return false;
	};
	if (SetSendingOnCall.rva == 0 || SendItemCall.rva == 0 || SetSendingOffCall.rva == 0 ||
	    SetSendingOnCall.rva != SetSendingOffCall.rva || SlotOfCall.rva == 0) {
		return fail("send or slot functions not found");
	}
	// Both sites must be in this function: the relays read its frame and Add relies on its null-slot path.
	const auto insideDeposit = [](const sigscan::Entry& site) {
		return DepositPrologue.rva != 0 && site.rva > DepositPrologue.rva && site.rva - DepositPrologue.rva < 0x1000;
	};
	if (!insideDeposit(CountCheckSite) || !insideDeposit(ServerAddSite) || d2r::sig::SetUnitStat.state != sigscan::State::Ok) {
		return fail("deposit function or item access differs");
	}
	g_count = reinterpret_cast<CountFn>(CoreFunction(CountCheckSite, CountCheckCall));
	g_add = reinterpret_cast<AddFn>(CoreFunction(ServerAddSite, 6));
	g_slotOf = d2r::Engine<SlotOfFn>(SlotOfCall.rva);
	// D2RCore's limit, from the two functions the thunks reach: both must load the same dword, or no stack is taken
	const auto limitIn = [](uint64_t fn, const auto& pattern) {
		return fn != 0 ? RipTarget(reinterpret_cast<const uint8_t*>(fn), 0x100, fn, pattern) : 0;
	};
	const uint64_t countLimit = limitIn(reinterpret_cast<uint64_t>(g_count), CoreCountLimit);
	if (countLimit == 0 || countLimit != limitIn(reinterpret_cast<uint64_t>(g_add), CoreAddLimit)) {
		return fail("D2RCore's materials limit not found");
	}
	g_coreLimit = reinterpret_cast<const volatile uint32_t*>(countLimit);
	plog::Info("stash stacks: D2RCore's set_materials_limit = %d", CoreLimit(*g_coreLimit));
	uint8_t* const page = AllocateRelay(context->exeBase);
	DWORD old = 0;
	if (page == nullptr) {
		return fail("no relay page");
	}
	WriteStub(page, CountStubHead, reinterpret_cast<uint64_t>(&CountRelay), CountStubTail);
	WriteStub(page + StubSize, AddStubHead, reinterpret_cast<uint64_t>(&AddRelay), AddStubTail);
	// Both sites in one transaction: either both relays are in, or neither is.
	SitePatch count {};
	SitePatch add {};
	if (VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) == 0 ||
	    !PrepareSite(CountCheckSite, CountPatchAt, CountPatchSize, CountJccAt, page, count) ||
	    !PrepareSite(ServerAddSite, AddPatchAt, AddPatchSize, AddJccAt, page + StubSize, add)) {
		VirtualFree(page, 0, MEM_RELEASE);
		return fail("relay patches do not fit");
	}
	const D2RL::Mutations::BytePatchRequest requests[] = {count.request, add.request};
	if (!PatchBytesTogether(context, requests, 2)) {
		VirtualFree(page, 0, MEM_RELEASE);
		return fail("relay patches refused");
	}
	plog::Info("stash tabs: relays at image +0x%llx and +0x%llx", static_cast<unsigned long long>(count.request.rva),
	           static_cast<unsigned long long>(add.request.rva));
	g_stacksReady = true;
	std::snprintf(report, reportSize, guard ? "stash tabs take stacks whole" : "stash tabs take stacks whole (relays only, no stack guard)");
	return true;
}

auto StashStackCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "stash tabs: %u stack deposits (%u into empty cells), %u refused as full, %u split to fit", g_deposits.load(),
	              g_emptyCells.load(), g_refused.load(), g_splits.load());
}

namespace {

parts::CountersReg g_counters(60, StashStackCounters);

}  // namespace
