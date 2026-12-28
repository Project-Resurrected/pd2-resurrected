// PD2's vendor and gamble prices (#1539, #1625, docs/research/items/item-prices.md). D2R's price function (93847: 0x36f0c0,
// Items.cpp) differs from PD2's in four ways. Native: no PluginSDK service reaches any of these computations. Every rule
// fails safe: a signature that does not match exactly once leaves that rule out.
//
// 1. The quantity step starts at `ItemIsType(item, 0x12)` (0x37069f; the type number is built in r12 + 0x12): non-zero
//    skips it. Only that call is pointed at a wrapper (a relay page), so every other caller sees D2R's own answer.
//    ItemIsType (0x373890) itself stays unpatched: Cast Triggers refuses to start when D2RCore's weapon mastery reaches
//    a patched ItemIsType (#2112). A book still skips, as before; PD2 skips every weapon too, so a
//    stack of throwing knives prices as one knife, buying and selling.
// 2. The gamble price (0x376b10) uses the stack midpoint (min + max) / 2 of the base item as a cost factor; PD2 uses 1.
//    The midpoint is `imul ebp,[rbx+0xe8]` after `max(mid, 1)` (0x376c4d); `mov ebp,[rbx+0xe8]` + nop is mid = 1.
// 3. Superior items skip the stat term: the price switch on quality sends 3 (superior) and 9 (tempered) to one label that
//    calls the bonus-stat pricer (0x37c390, a D2RLoader thunk, so the call site is the place). The switch table (0x3709dc,
//    RVAs) entry for 3 is moved past that call (+27); 9 keeps it. The code after the call reads the three price slots in
//    place, so skipping it adds nothing, as PD2's `if (quality != 3)`.
// 4. A repair quote (type 3) is capped at 250000, as PD2's final `min(price, 250000)`: the price function is hooked and its
//    result clamped for type 3.
// 5. Vendors refuse what PD2's refuse (#1777, #2012). ItemIsSellable (0x374370, D2Common Items.cpp: not item flag 0x1000, not a
//    quest item, not type 0x27) is hooked and, when D2R says yes, PD2's own list is applied (ProjectDiablo.dll 0x1037f760, over
//    1.13c D2Common #10705): an item whose own items.txt type (an exact compare, as PD2's #11088) is gem, rune or `rung`; a
//    stackable item unless it is `tbk`, `ibk`, a quiver (`aqv`, `cqv`, `aqv2`, `cqv2`, `aqv3`, `cqv3`), `key`, `rps`, `rpl`,
//    `bps`, `bpl` or of a throwing type (`tpot`, `tkni`, `taxe`, `jave`, `thro`, `misl`, `ajav`); a non-stackable item with
//    the code `ubtm`, `dcma`, `rtma`, `uba`, `llmr`, `lsvl`, `rkey`, `rid` or `rtp`; a unique `cm1`, `cm2` or of type `t5m`.
//    The port adds `luca`, the Lucion key, which PD2's list forgot (#3893, docs/pd2/origin-bugs.md).
//    Codes are compared as item codes and types are found by code in the itemtypes table (the SDK's DataTableService), so no
//    id is hard-coded. Every caller but one is a sell path (the one, the server buy handler checking the bought item, keeps D2R's answer, #2173): the vendor panel, its tooltip and controller prompts (client), and the
//    SUnitNpc.cpp sell handlers (server). So the client refuses as it does for a quest item and the item stays where it was,
//    and a host refuses a sell message too. Native: no PluginSDK service decides what a vendor takes.
#include "item_prices.h"
#include "part_registry.h"

#include "item_price.h"
#include "item_rules.h"
#include "log.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"

#include <D2RLPlugin/data_tables.h>

#include <windows.h>

#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

using d2r::At;
using d2r::Unit;
using namespace pd2::itemprice;

// lea edx,[r12+0x12] / mov rcx,rdi / call ItemIsType / test eax,eax / jnz / mov rcx,rdi / call 0x371e90 / test / jnz /
// mov r12d,[rbp-0x11]: the call is at +12
constexpr const char* QuantityGuard = "41 8d 54 24 12 48 8b cf e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8b cf e8 ?? ?? ?? ?? 85 c0 75 ?? 44 8b 65 ef";
constexpr uint32_t GuardCall = 8;
// ... mov eax,1 / cmp ebp,eax / cmovl ebp,eax / movzx eax,[rbx+0x10d] / imul ebp,[rbx+0xe8] (at +17)
sigscan::Entry GambleMid {"GambleStackMid", "prices", sigscan::Kind::Code, 0, 0,
                          "b8 01 00 00 00 3b e8 0f 4c e8 0f b6 83 0d 01 00 00 0f af ab e8 00 00 00 89 44 24 28"};
constexpr uint64_t MidImul = 17;
constexpr uint8_t MidImulStock[] = {0x0f, 0xaf, 0xab, 0xe8, 0x00, 0x00, 0x00};
constexpr uint8_t MidOne[] = {0x8b, 0xab, 0xe8, 0x00, 0x00, 0x00, 0x90};
constexpr const char* IsTypePattern = "48 89 5c 24 10 48 89 6c 24 18 48 89 74 24 20 57 41 56 41 57 48 83 ec 20 48 63 f2";

using IsTypeFn = int32_t (*)(Unit* item, int32_t type) noexcept;
IsTypeFn g_isType = nullptr;
std::atomic<uint32_t> g_weaponSkips {0};

auto IsTypeHook(Unit* item, int32_t type) noexcept -> int32_t {
	const int32_t result = g_isType(item, type);
	if (result == 0 && type == TypeBook && SkipsQuantity(false, g_isType(item, TypeWeapon) != 0)) {
		g_weaponSkips.fetch_add(1);
		return 1;
	}
	return result;
}

// mov eax,[rbp-0x2d] / dec eax / cmp eax,8 / ja / lea rdx,[image base] / cdqe / mov ecx,[rdx+rax*4+TABLE] / add rcx,rdx / jmp rcx:
// the table's RVA is the disp32 at +26
constexpr const char* QualityDispatch =
    "8b 45 d3 ff c8 83 f8 08 0f 87 ?? ?? ?? ?? 48 8d 15 ?? ?? ?? ?? 48 98 8b 8c 82 ?? ?? ?? ?? 48 03 ca ff e1";
constexpr uint64_t TableDisp = 26;
// the label for superior and tempered: mov eax,[rbp-0x25] / lea r9,.. / lea r8,.. / mov [rsp+20h],eax / lea rdx,.. / mov rcx,rdi /
// call (+22) ; the code after the call starts `mov eax,[rbp-0x35]` (+27)
constexpr uint8_t StatLabel[] = {0x8b, 0x45, 0xdb, 0x4c, 0x8d, 0x4d, 0xd7, 0x4c, 0x8d, 0x45, 0xcb, 0x89, 0x44, 0x24, 0x20,
                                 0x48, 0x8d, 0x55, 0xcf, 0x48, 0x8b, 0xcf, 0xe8};
constexpr uint64_t StatSkip = 27;
constexpr uint8_t AfterCall[] = {0x8b, 0x45, 0xcb};

// 0x36f0c0 (player, item, difficulty, quest flags, vendor, type): type 0 buy, 1 sell, 2 gamble, 3 repair
constexpr uint8_t PriceEntry[] = {0x4c, 0x89, 0x4c, 0x24, 0x20, 0x44, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4c, 0x24, 0x08};
constexpr const char* PricePattern =
    "4c 89 4c 24 20 44 89 44 24 18 48 89 54 24 10 48 89 4c 24 08 55 57 41 55 48 8d 6c 24 c9 48 81 ec b0 00 00 00 48 8b fa 4c 8b e9";
using PriceFn = uint64_t (*)(void* player, Unit* item, int32_t difficulty, uint64_t quest, uint32_t vendor, int32_t type) noexcept;
PriceFn g_price = nullptr;
std::atomic<uint32_t> g_repairCaps {0};
std::atomic<int32_t> g_repairMax {0};  // the highest repair quote seen before the cap, for the console counters

auto PriceHook(void* player, Unit* item, int32_t difficulty, uint64_t quest, uint32_t vendor, int32_t type) noexcept -> uint64_t {
	uint64_t result = g_price(player, item, difficulty, quest, vendor, type);
	if (type == 3) {
		const int32_t quote = static_cast<int32_t>(result);
		int32_t seen = g_repairMax.load();
		while (quote > seen && !g_repairMax.compare_exchange_weak(seen, quote)) {
		}
	}
	if (type == 3 && static_cast<int32_t>(result) != CapRepair(static_cast<int32_t>(result))) {
		g_repairCaps.fetch_add(1);
		result = RepairCap;
	}
	return result;
}

// Moves the switch table's entry for superior (3) past the stat call. Fails safe: one match, the two entries equal, and the
// label's bytes exactly as read.
auto InstallSuperiorStats(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t rva = 0;
	if (sigscan::ScanUnique(context->exeBase, QualityDispatch, 0, &rva) != 1) {
		plog::Warn("skipped superior stat term: dispatch not found exactly once");
		return false;
	}
	int32_t table = 0;
	std::memcpy(&table, reinterpret_cast<const uint8_t*>(context->exeBase + rva + TableDisp), sizeof(table));
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(context->exeBase + reinterpret_cast<const IMAGE_DOS_HEADER*>(context->exeBase)->e_lfanew);
	const uint64_t imageSize = nt->OptionalHeader.SizeOfImage;
	if (table < 0 || static_cast<uint64_t>(table) + sizeof(int32_t) * 9 > imageSize) {
		plog::Warn("skipped superior stat term: switch table outside the image");
		return false;
	}
	int32_t entries[9];
	std::memcpy(entries, reinterpret_cast<const uint8_t*>(context->exeBase + table), sizeof(entries));
	if (entries[2] < 0 || static_cast<uint64_t>(entries[2]) + StatSkip + sizeof(AfterCall) > imageSize) {
		plog::Warn("skipped superior stat term: label outside the image");
		return false;
	}
	const auto label = reinterpret_cast<const uint8_t*>(context->exeBase + entries[2]);
	if (entries[2] != entries[8] || std::memcmp(label, StatLabel, sizeof(StatLabel)) != 0 ||
	    std::memcmp(label + StatSkip, AfterCall, sizeof(AfterCall)) != 0) {
		plog::Warn("skipped superior stat term: switch table or label differs");
		return false;
	}
	const int32_t skip = entries[2] + static_cast<int32_t>(StatSkip);
	return context->PatchBytes(static_cast<uint64_t>(table) + 2 * sizeof(int32_t), &entries[2], sizeof(int32_t), &skip, sizeof(skip));
}

// push rdi / sub rsp,20h / mov rdi,rcx / test rcx,rcx (the SDK checks them); the pattern runs to `and eax,0x1000`
constexpr uint8_t SellableEntry[] = {0x40, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xf9, 0x48, 0x85, 0xc9};
constexpr const char* SellablePattern =
    "40 57 48 83 ec 20 48 8b f9 48 85 c9 74 0a e8 ?? ?? ?? ?? 83 f8 04 74 19 48 8d 4c 24 30 c6 44 24 30 00 e8 ?? ?? ?? ?? "
    "84 c0 74 01 cc 48 85 ff 74 39 48 8b cf e8 ?? ?? ?? ?? 83 f8 04 75 2c 48 8b cf e8 ?? ?? ?? ?? 48 85 c0 75 15 48 8d 4c "
    "24 30 88 44 24 30 e8 ?? ?? ?? ?? 84 c0 74 0d cc eb 0a 8b 40 18 25 00 10 00 00";

using D2RL::DataTables::MakeFourCC;
// PD2's item types by itemtypes code, as D2R keys it: the first three are always refused, `t5m` when unique, the rest are the
// throwing types whose stackable items still sell
constexpr uint32_t TypeCodes[] = {MakeFourCC('g', 'e', 'm', ' '), MakeFourCC('r', 'u', 'n', 'e'), MakeFourCC('r', 'u', 'n', 'g'),
                                  MakeFourCC('t', '5', 'm', ' '), MakeFourCC('t', 'p', 'o', 't'), MakeFourCC('t', 'k', 'n', 'i'),
                                  MakeFourCC('t', 'a', 'x', 'e'), MakeFourCC('j', 'a', 'v', 'e'), MakeFourCC('t', 'h', 'r', 'o'),
                                  MakeFourCC('m', 'i', 's', 'l'), MakeFourCC('a', 'j', 'a', 'v')};
constexpr size_t TypeGem = 0, TypeRune = 1, TypeRung = 2, TypeT5m = 3, TypeFirstThrowing = 4;
// items.txt codes (four characters, space padded, as ItemCode returns them)
constexpr uint32_t StackExemptCodes[] = {MakeFourCC('t', 'b', 'k', ' '), MakeFourCC('i', 'b', 'k', ' '), MakeFourCC('a', 'q', 'v', ' '),
                                         MakeFourCC('c', 'q', 'v', ' '), MakeFourCC('a', 'q', 'v', '2'), MakeFourCC('c', 'q', 'v', '2'),
                                         MakeFourCC('a', 'q', 'v', '3'), MakeFourCC('c', 'q', 'v', '3'), MakeFourCC('k', 'e', 'y', ' '),
                                         MakeFourCC('r', 'p', 's', ' '), MakeFourCC('r', 'p', 'l', ' '), MakeFourCC('b', 'p', 's', ' '),
                                         MakeFourCC('b', 'p', 'l', ' ')};
constexpr uint32_t ListedCodes[] = {MakeFourCC('u', 'b', 't', 'm'), MakeFourCC('d', 'c', 'm', 'a'), MakeFourCC('r', 't', 'm', 'a'),
                                    MakeFourCC('u', 'b', 'a', ' '), MakeFourCC('l', 'l', 'm', 'r'), MakeFourCC('l', 's', 'v', 'l'),
                                    MakeFourCC('r', 'k', 'e', 'y'), MakeFourCC('r', 'i', 'd', ' '), MakeFourCC('r', 't', 'p', ' '),
                                    MakeFourCC('l', 'u', 'c', 'a')};  // not PD2's: its list misses the Lucion key (#3893)
constexpr uint32_t UniqueCodes[] = {MakeFourCC('c', 'm', '1', ' '), MakeFourCC('c', 'm', '2', ' ')};
constexpr int Banks = 4;              // DataTables::Bank 1-3, indexed by the item's data flag
constexpr int ItStackable = 0x142;    // uint8 stackable column of D2R's items record (read by the stackable test 0x374660)
constexpr int32_t QualityUnique = 7;  // D2R item quality (6 rare)

using SellableFn = int32_t (*)(Unit* item) noexcept;
using ItemRecordFn = const uint8_t* (*)(uint32_t dataFlag, int32_t classId) noexcept;
SellableFn g_sellable = nullptr;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
std::atomic<int32_t> g_typeRows[Banks][std::size(TypeCodes)] = {};  // row + 1, 0 = not looked up yet, -1 = not in the bank
std::atomic<uint32_t> g_sellRefusals {0};

template <size_t N>
auto HasCode(const uint32_t (&codes)[N], uint32_t code) noexcept -> bool {
	return std::find(std::begin(codes), std::end(codes), code) != std::end(codes);
}

constexpr int32_t RowBusy = -2;

// The itemtypes row of TypeCodes[i] in the bank (-1: not there, RowBusy: not known yet), looked up on first use; only Busy (off
// the game thread, where the SDK answers nothing) is asked again
auto TypeRow(uint8_t bank, size_t i) noexcept -> int32_t {
	std::atomic<int32_t>& cell = g_typeRows[bank][i];
	int32_t row = cell.load();
	if (row == 0) {
		D2RL::DataTables::RowView view {.structSize = D2RL::DataTables::RowViewSize};
		const auto result = g_tables->findRowByCode(g_context, static_cast<D2RL::DataTables::Bank>(bank),
		                                            D2RL::DataTables::TableId::ItemTypes, TypeCodes[i], &view);
		if (result == D2RL::DataTables::Result::Busy) {
			return RowBusy;
		}
		if (result == D2RL::DataTables::Result::Success) {
			row = static_cast<int32_t>(view.rowIndex) + 1;
		} else {
			row = -1;
			plog::Warn("vendor sell refusals: itemtypes %.4s not in bank %u (result %u), that type check is off",
			           reinterpret_cast<const char*>(&TypeCodes[i]), static_cast<unsigned>(bank), static_cast<unsigned>(result));
		}
		cell.store(row);
	}
	return row < 0 ? -1 : row - 1;
}

// PD2's list (point 5 above), applied to an item D2R would let a vendor take
auto PdRefuses(Unit* item) noexcept -> bool {
	if (item == nullptr || At<int32_t>(item, d2r::rva::UnitType) != 4) {
		return false;
	}
	const uint8_t bank = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const uint8_t* record = bank < Banks ? d2r::Engine<ItemRecordFn>(d2r::sig::ItemRecord)(bank, At<int32_t>(item, d2r::rva::UnitClassId))
	                                     : nullptr;
	if (record == nullptr) {
		return false;
	}
	const int32_t type = At<int16_t>(record, d2r::rva::ItType);
	bool busy = false;  // a type row not known yet (off the game thread): fail open, as #1777 did
	const auto typeIs = [&](size_t i) {
		const int32_t row = TypeRow(bank, i);
		busy |= row == RowBusy;
		return row == type;
	};
	const uint32_t code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item);
	bool throwing = false;
	for (size_t i = TypeFirstThrowing; i < std::size(TypeCodes) && !throwing; ++i) {
		throwing = typeIs(i);
	}
	// the quality is read only for a unique-listed code or type
	const bool unique = (HasCode(UniqueCodes, code) || typeIs(TypeT5m)) &&
	                    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(item) == QualityUnique;
	const bool refusedType = typeIs(TypeGem) || typeIs(TypeRune) || typeIs(TypeRung);
	return !busy && SellRefused(refusedType, At<uint8_t>(record, ItStackable) != 0, throwing || HasCode(StackExemptCodes, code),
	                            HasCode(ListedCodes, code), unique);
}

// The server buy handler (0x53d850) also asks ItemIsSellable, of the item being bought (0x53d976); PD2's sell list must not
// apply to it, or Anya's stacked orbs fail with "That item has just been traded" (#2173). The call is found by signature:
// mov edx,4 / mov rcx,r13 / call FindUnit / mov [rsp+78h],rax / mov r15,rax / test rax,rax / jz / mov rcx,rax / call
// ItemIsSellable (+33) / test eax,eax / jz / mov r8d,0x450
constexpr const char* BuyHandlerCall =
    "ba 04 00 00 00 49 8b cd e8 ?? ?? ?? ?? 48 89 44 24 78 4c 8b f8 48 85 c0 0f 84 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 85 c0 0f 84 "
    "?? ?? ?? ?? 41 b8 50 04 00 00";
constexpr uint32_t BuyHandlerCallAt = 33;
uint64_t g_buyReturn = 0;

auto SellableHook(Unit* item) noexcept -> int32_t {
	const int32_t result = g_sellable(item);
	if (result != 0 && reinterpret_cast<uint64_t>(_ReturnAddress()) != g_buyReturn && PdRefuses(item)) {
		g_sellRefusals.fetch_add(1);
		return 0;
	}
	return result;
}

auto InstallSellRefusals(const D2RL::PluginContext* context) noexcept -> bool {
	if (d2r::sig::UnitDataFlag.state != sigscan::State::Ok || d2r::sig::ItemRecord.state != sigscan::State::Ok ||
	    d2r::sig::ItemCode.state != sigscan::State::Ok || d2r::sig::ItemQuality.state != sigscan::State::Ok ||
	    context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize)) {
		plog::Warn("skipped vendor sell refusals: an item function or the data table service is missing");
		return false;
	}
	uint64_t buyRva = 0;
	if (sigscan::ScanUnique(context->exeBase, BuyHandlerCall, 0, &buyRva) != 1) {
		plog::Warn("skipped vendor sell refusals: the buy handler's call not found exactly once");
		return false;
	}
	g_buyReturn = context->exeBase + buyRva + BuyHandlerCallAt + 5;
	g_context = context;
	return sigscan::HookBySignature(context, "ItemIsSellable", SellablePattern, 0, SellableEntry, sizeof(SellableEntry), SellableHook,
	                                &g_sellable);
}

}  // namespace

auto InstallItemPrices(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	sigscan::Entry* const own[] = {&GambleMid};
	sigscan::Resolve(own, 1, context->exeBase, nullptr, 0);
	bool quantity = false, gamble = false;
	uint64_t isTypeRva = 0, guardRva = 0;
	if (sigscan::ScanUnique(context->exeBase, IsTypePattern, 0, &isTypeRva) == 1 &&
	    sigscan::ScanUnique(context->exeBase, QuantityGuard, 0, &guardRva) == 1) {
		// The call at guard+8 must be ItemIsType, else the wrapper would stand in for another function.
		const uint64_t site = context->exeBase + guardRva + GuardCall;
		int32_t rel = 0;
		std::memcpy(&rel, reinterpret_cast<const void*>(site + 1), sizeof(rel));
		quantity = site + 5 + rel == context->exeBase + isTypeRva &&
		           RedirectCall(context, QuantityGuard, GuardCall, reinterpret_cast<uint64_t>(&IsTypeHook),
		                        reinterpret_cast<uint64_t*>(&g_isType));
	}
	if (GambleMid.state == sigscan::State::Ok) {
		gamble = context->PatchBytes(GambleMid.rva + MidImul, MidImulStock, sizeof(MidImulStock), MidOne, sizeof(MidOne));
	}
	const bool superior = InstallSuperiorStats(context);
	const bool repair = sigscan::HookBySignature(context, "ItemPrice", PricePattern, 0, PriceEntry, sizeof(PriceEntry), PriceHook, &g_price);
	const bool sells = InstallSellRefusals(context);
	std::snprintf(report, reportSize, "weapon prices %s, gamble midpoint %s, superior stat skip %s, repair cap %s, vendor sell refusals %s",
	              quantity ? "in" : "FAILED", gamble ? "in" : "FAILED", superior ? "in" : "FAILED", repair ? "in" : "FAILED",
	              sells ? "in" : "FAILED");
	return quantity && gamble && superior && repair && sells;
}

auto ItemPriceCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "item prices: %u prices without the stack quantity, %u repair quotes capped, highest repair quote %d, %u vendor sales refused",
	              g_weaponSkips.load(), g_repairCaps.load(), g_repairMax.load(), g_sellRefusals.load());
}

namespace {

parts::PartReg g_part(80, "prices", parts::Reported<InstallItemPrices>);
parts::CountersReg g_counters(80, ItemPriceCounters);

}  // namespace
