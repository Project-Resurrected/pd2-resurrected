// Charm rows: a charm works only in the inventory's lower four rows (#358, #1358).
// Moved verbatim from item_rules.cpp (#2198).
#include "shared.h"
#include "charm_relay.h"

// --- Charm rows (#358) ---------------------------------------------------------------------------------------------
// PD2's inventory is 10x8 and a charm works only in its lower four rows (the grid's y 4 to 7, by the charm's top row).
// D2R's own charm-active body (93847: 0x36ae00) is not called: D2RLoader rewrote its callers to a thunk in its .maho
// section whose `jmp [slot]` reaches D2RCore's charm policy (stock inventory, custom page or both). No SDK service
// covers a cell range in the stock inventory, so the slot is swapped for a wrapper (as for crushing blow), found
// from D2Game's add-to-inventory call site, never by a fixed address.
sigscan::Entry CharmCallSite {"ItemCharmActiveCall", "charms", sigscan::Kind::Code, 0, 0,
                              "48 8b cb e8 ?? ?? ?? ?? 83 f8 01 74 ?? 48 8b cb e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8b d7 48 8b cb e8 ?? ?? ?? ?? 85 c0 74 ?? 0f b6 8e 06 01 00 00 41 b9 01 00 00 00"};
constexpr uint32_t CharmCallOffset = 31;  // the E8 of the charm check in that signature
constexpr uint32_t CharmFirstActiveRow = d2r::CharmFirstRow;  // zero-based: rows 5 to 8

using CharmActiveFn = int32_t (*)(Unit* item, Unit* player) noexcept;
CharmActiveFn g_charmActiveOriginal = nullptr;
std::atomic<uint32_t> g_charmChecks {0};
std::atomic<uint32_t> g_charmOffChecks {0};

// A unique charm of the same name in the active rows too (#1288): ItemUniqueRow, the cube executor's read.
constexpr int32_t QualityUnique = 7;

// Stats follow the policy only when the engine asks it: link (0x475140 -> StatListLink 0x2f81a0) happens on a yes from the add
// path 0x475090, identify 0x46e8c0 / 0x46ea70 and the refresh 0x470ca0, which asks about every stored grid item, linked or not,
// but only links (never unlinks). An item leaving the grid is unlinked by 0x46f710 inside the move (0x4747f0), then the move
// runs the refresh (0x471e90 / 0x472590). So: on any ask about a unique charm with a twin, answer no and unlink every linked
// copy (the item too) with StatListUnlink 0x2f8290; when a copy leaves, the refresh asks about the other one, finds no twin and
// links it. No return address is needed: the rule is the same whoever asks.
constexpr uint32_t CharmTwinLogCap = 200;
std::atomic<uint32_t> g_charmTwinLogs {0};

// Unlinks item if its stats are on; true when it did.
auto UnlinkIfAttached(Unit* item, Unit* player) noexcept -> bool {
	if (d2r::Engine<uint64_t (*)(Unit*, int32_t*) noexcept>(d2r::sig::ItemStatsAttached)(item, nullptr) == 0) {
		return false;
	}
	d2r::Engine<void (*)(Unit*, Unit*) noexcept>(d2r::sig::StatListUnlink)(player, item);
	return true;
}

// Same-name unique charms stored (mode 0, so never the cursor) with their top row in rows 5-8, item excluded; each linked one is
// unlinked (counted in unlinked; pass nullptr to only count, as the draw path must). Returns how many there are, 0 when item is not in the player's item list: the client's remove
// handler 0x1c60a0 asks about the leaving copy after 0x389820 took it out (mode and cell unchanged) and unlinks it and refreshes
// 0x1c9610 only on a yes, so a leaving copy gets D2RCore's answer. A twin D2RCore refuses (unidentified, requirements) still counts.
auto CountTwins(Unit* item, Unit* player, uint32_t* unlinked) noexcept -> uint32_t {
	using namespace d2r::rva;
	if (player == nullptr || d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(item) != QualityUnique) {
		return 0;
	}
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return 0;
	}
	const auto uniqueRow = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemUniqueRow);
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	const int32_t mine = uniqueRow(item);
	Unit* const first = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory);
	Unit* listed = first;
	while (listed != nullptr && listed != item) {
		listed = next(listed);
	}
	if (listed == nullptr) {
		return 0;
	}
	uint32_t found = 0;
	for (Unit* other = first; other != nullptr; other = next(other)) {
		if (other != item && At<int32_t>(other, UnitType) == 4 &&
		    d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitModeOf)(other) == 0 &&
		    d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(other) == 0 &&
		    (d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(other) >> 16) >= CharmFirstActiveRow &&
		    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(other) == QualityUnique && uniqueRow(other) == mine) {
			++found;
			if (unlinked != nullptr) {
				*unlinked += UnlinkIfAttached(other, player) ? 1 : 0;
			}
		}
	}
	return found;
}

// True when D2R counts the charm as active but it sits in a top grid row: PD2 switches it off.
auto CharmSwitchedOff(Unit* item, Unit* player, uint32_t& xy, uint8_t& page) noexcept -> bool {
	if (item == nullptr || g_charmActiveOriginal(item, player) == 0) {
		return false;
	}
	page = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item);
	xy = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(item);
	return page == 0 && (xy >> 16) < CharmFirstActiveRow;  // a custom page is never judged by its grid row
}

// True for a same-name unique charm stored in rows 5-8 with a twin there (#1288): both go inactive. Only counts unless
// `unlinked` is given, so the draw path (#1377) shares it without changing state.
auto CharmTwinOff(Unit* item, Unit* player, uint32_t xy, uint8_t page, uint32_t* unlinked) noexcept -> bool {
	return page == 0 && (xy >> 16) >= CharmFirstActiveRow &&
	       d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitModeOf)(item) == 0 && CountTwins(item, player, unlinked) != 0;
}

// PD2's answer from D2R's: active comes from IsCharmUsable (the swapped slot, or a relay's native answer)
auto CharmAnswer(int32_t active, Unit* item, Unit* player) noexcept -> int32_t {
	if (active == 0 || item == nullptr) {
		return active;
	}
	uint32_t xy = 0;
	uint8_t page = 0;
	// a same-name unique in the active rows switches both off (#1288); a cursor-held copy (mode 4) never counts
	uint32_t unlinked = 0;
	bool off = CharmSwitchedOff(item, player, xy, page);
	const uint32_t row = xy >> 16;
	const bool twin = !off && CharmTwinOff(item, player, xy, page, &unlinked);
	if (twin) {
		unlinked += UnlinkIfAttached(item, player) ? 1 : 0;
		off = true;
	}
	++(off ? g_charmOffChecks : g_charmChecks);
	if (twin) {
		++g_charmTwinLogs;
	}
	return off ? 0 : active;
}

auto CharmActiveInRow(Unit* item, Unit* player) noexcept -> int32_t {
	return CharmAnswer(g_charmActiveOriginal(item, player), item, player);
}

// The inventory widget's draw (93847: 0x2c3570) asks D2RCore's "requirements met for display" check for each stored
// item (a .maho thunk, its slot swapped like the charm policy's) and draws the item's cell in D2R's red unusable tint
// when it says no. A top-row charm gives no stats, so PD2 tints it red like any inactive item (#1358): the check says
// no for it. The draw is that call's only caller, so no rule sees the answer. The arguments are the call site's
// (item, player, four zero words, the last a dword on the stack), passed on as given.
sigscan::Entry ReqDisplaySite {"ItemReqDisplayCall", "charms", sigscan::Kind::Code, 0, 0,
                               "33 c0 45 33 c9 89 44 24 30 45 33 c0 48 89 44 24 28 49 8b d4 48 8b cf 48 89 44 24 20 e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 84 db 0f 85"};
constexpr uint32_t ReqDisplayCallOffset = 28;  // the E8 of the check in that signature

using ReqDisplayFn = int32_t (*)(Unit* item, Unit* player, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7) noexcept;
ReqDisplayFn g_reqDisplayOriginal = nullptr;

auto TintAnswer(int32_t ok, Unit* item, Unit* player) noexcept -> int32_t {
	uint32_t xy = 0;
	uint8_t page = 0;
	// a same-name twin in rows 5-8 is switched off too (#1377); counted only, the draw never unlinks
	return ok != 0 && (CharmSwitchedOff(item, player, xy, page) || (g_charmActiveOriginal(item, player) != 0 && CharmTwinOff(item, player, xy, page, nullptr))) ? 0 : ok;
}

auto ReqDisplayInRow(Unit* item, Unit* player, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7) noexcept -> int32_t {
	return TintAnswer(g_reqDisplayOriginal(item, player, a3, a4, a5, a6, a7), item, player);
}

// --- Loader 1.4: relays after the calls (#2694) ---------------------------------------------------------------------
// D2RLoader 1.4 owns the thunk slots, so the plugin patches D2R's own bytes after each IsCharmUsable call (the 12 below, every
// caller of its thunk in 1.4.0) and after the draw's requirements check: a jmp to a stub that hands the native answer to
// CharmRelay / TintRelay. The add path's jcc lands right after its call, so that site covers the argument setup instead and
// the relay asks IsCharmUsable itself (read from the slot, call-only). All sites go in one transaction or none do.
using pd2::charmrelay::NoJcc;
using pd2::charmrelay::Reg;
struct RelaySite {
	sigscan::Entry* entry;
	uint32_t call;  // the E8 in the entry's pattern
	pd2::charmrelay::Site site;
};
// 1.4.0 dump rvas: client 0x1c39f5 .. 0x1c97e3; server identify 0x46e931 / 0x46eaab, refresh 0x470d9a, quest item 0x51771b,
// NPC buy 0x53e6ba
sigscan::Entry CharmClient1 {"CharmCallClient1", "charms", sigscan::Kind::Code, 0, 0, "49 8b d7 48 8b cf e8 ?? ?? ?? ?? 48 8b b4 24 b0 00 00 00"};
sigscan::Entry CharmClient2 {"CharmCallClient2", "charms", sigscan::Kind::Code, 0, 0, "48 8b d5 48 8b cf e8 ?? ?? ?? ?? 85 c0 74 08 48 8b cd"};
sigscan::Entry CharmClient3 {"CharmCallClient3", "charms", sigscan::Kind::Code, 0, 0, "49 8b d6 48 8b ce e8 ?? ?? ?? ?? 85 c0 74 08 49 8b ce"};
sigscan::Entry CharmClient4 {"CharmCallClient4", "charms", sigscan::Kind::Code, 0, 0, "49 8b d6 48 8b ce e8 ?? ?? ?? ?? 85 c0 74 11 45 33 c9"};
sigscan::Entry CharmClient5 {"CharmCallClient5", "charms", sigscan::Kind::Code, 0, 0, "b0 00 00 00 48 8b ce e8 ?? ?? ?? ?? 89 44 24 44 8b f8"};
sigscan::Entry CharmClient6 {"CharmCallClient6", "charms", sigscan::Kind::Code, 0, 0, "48 8b d3 48 8b cf e8 ?? ?? ?? ?? 85 c0 74 3f 33 d2"};
sigscan::Entry CharmIdentify1 {"CharmCallIdentify1", "charms", sigscan::Kind::Code, 0, 0,
                               "49 8b d6 48 8b cd e8 ?? ?? ?? ?? 85 c0 74 31 41 0f b6 8f 06 01 00 00"};
sigscan::Entry CharmIdentify2 {"CharmCallIdentify2", "charms", sigscan::Kind::Code, 0, 0,
                               "48 8b d3 48 8b cf e8 ?? ?? ?? ?? 85 c0 74 30 0f b6 8e 06 01 00 00"};
sigscan::Entry CharmRefresh {"CharmCallRefresh", "charms", sigscan::Kind::Code, 0, 0, "48 8b d7 48 8b cb e8 ?? ?? ?? ?? 85 c0 74 3c 33 d2"};
sigscan::Entry CharmQuest {"CharmCallQuest", "charms", sigscan::Kind::Code, 0, 0, "48 8b d6 48 8b cf e8 ?? ?? ?? ?? 85 c0 74 11 45 33 c9"};
sigscan::Entry CharmBuy {"CharmCallBuy", "charms", sigscan::Kind::Code, 0, 0, "54 24 58 49 8b ce e8 ?? ?? ?? ?? 85 c0 74 13 48 8b 54 24 58"};
constexpr RelaySite CharmSites[] = {
    {&CharmClient1, 6, {5, 8, NoJcc, Reg::Rdi, Reg::R15, 0, false}},
    {&CharmClient2, 6, {5, 7, 2, Reg::Rdi, Reg::Rbp, 0, false}},
    {&CharmClient3, 6, {5, 7, 2, Reg::Rsi, Reg::R14, 0, false}},
    {&CharmClient4, 6, {5, 7, 2, Reg::Rsi, Reg::R14, 0, false}},
    {&CharmClient5, 7, {5, 6, NoJcc, Reg::Rsi, Reg::R14, 0, false}},
    {&CharmClient6, 6, {5, 6, 2, Reg::Rdi, Reg::Rbx, 0, false}},
    {&CharmIdentify1, 6, {5, 12, 2, Reg::Rbp, Reg::R14, 0, false}},
    {&CharmIdentify2, 6, {5, 11, 2, Reg::Rdi, Reg::Rbx, 0, false}},
    {&CharmRefresh, 6, {5, 6, 2, Reg::Rbx, Reg::Rdi, 0, false}},
    {&CharmCallSite, CharmCallOffset, {-6, 6, NoJcc, Reg::Rbx, Reg::Rdi, 0, true}},  // the add path: `mov rdx,rdi; mov rcx,rbx`
    {&CharmQuest, 6, {5, 7, 2, Reg::Rdi, Reg::Rsi, 0, false}},
    {&CharmBuy, 6, {5, 9, 2, Reg::R14, Reg::StackArg, 0x58, false}},
};
constexpr RelaySite TintSite {&ReqDisplaySite, ReqDisplayCallOffset, {5, 8, 2, Reg::Rdi, Reg::R12, 0, false}};
constexpr size_t RelayCount = std::size(CharmSites) + 1;

// native is IsCharmUsable's answer, or -1 when the stub skipped the call
auto CharmRelay(int32_t native, Unit* item, Unit* player) noexcept -> int32_t {
	return CharmAnswer(native < 0 ? g_charmActiveOriginal(item, player) : native, item, player);
}

auto TintRelay(int32_t native, Unit* item, Unit* player) noexcept -> int32_t {
	return TintAnswer(native, item, player);
}

auto InstallCharmRelays(const D2RL::PluginContext* context, char* why, size_t whySize) noexcept -> bool {
	sigscan::Entry* own[RelayCount];
	for (size_t i = 0; i < std::size(CharmSites); ++i) {
		own[i] = CharmSites[i].entry;
	}
	own[RelayCount - 1] = TintSite.entry;
	sigscan::Resolve(own, RelayCount, context->exeBase, nullptr, 0);
	const auto callOf = [](const RelaySite& s) { return d2r::imageBase + s.entry->rva + s.call; };
	const auto thunkOf = [&](const RelaySite& s) {
		const uint64_t call = callOf(s);
		return call + 5 + *reinterpret_cast<const int32_t*>(call + 1);
	};
	for (const RelaySite& s : CharmSites) {
		if (s.entry->state != sigscan::State::Ok || *reinterpret_cast<const uint8_t*>(callOf(s)) != 0xe8 ||
		    thunkOf(s) != thunkOf(CharmSites[0])) {
			std::snprintf(why, whySize, "%s %s", s.entry->name, sigscan::StateText(s.entry->state));
			return false;
		}
	}
	if (TintSite.entry->state != sigscan::State::Ok || *reinterpret_cast<const uint8_t*>(callOf(TintSite)) != 0xe8) {
		std::snprintf(why, whySize, "%s %s", TintSite.entry->name, sigscan::StateText(TintSite.entry->state));
		return false;
	}
	const uint64_t slot = ThunkSlotRva(CharmCallSite, CharmCallOffset);  // read only: the loader owns it
	g_charmActiveOriginal = slot != 0 ? *reinterpret_cast<CharmActiveFn const*>(d2r::imageBase + slot) : nullptr;
	if (g_charmActiveOriginal == nullptr) {
		std::snprintf(why, whySize, "IsCharmUsable not found behind its thunk");
		return false;
	}
	uint8_t* const page = AllocateRelay(context->exeBase);
	if (page == nullptr) {
		std::snprintf(why, whySize, "no relay page");
		return false;
	}
	struct Patch {
		uint8_t stock[16];
		uint8_t bytes[16];
	} patches[RelayCount] {};
	D2RL::Mutations::BytePatchRequest requests[RelayCount] {};
	bool fits = true;
	for (size_t i = 0; i < RelayCount && fits; ++i) {
		const RelaySite& s = i < std::size(CharmSites) ? CharmSites[i] : TintSite;
		const uint64_t relay = i < std::size(CharmSites) ? reinterpret_cast<uint64_t>(&CharmRelay) : reinterpret_cast<uint64_t>(&TintRelay);
		const uint64_t at = callOf(s) + s.site.patchAt;
		uint8_t* const stub = page + i * pd2::charmrelay::StubSize;
		std::memcpy(patches[i].stock, reinterpret_cast<const void*>(at), s.site.size);
		fits = pd2::charmrelay::WriteStub(stub, reinterpret_cast<uint64_t>(stub), callOf(s), s.site, patches[i].stock, relay) != 0 &&
		       pd2::charmrelay::WriteJump(patches[i].bytes, at, s.site.size, reinterpret_cast<uint64_t>(stub));
		requests[i] = {.structSize = D2RL::Mutations::BytePatchRequestSize,
		               .rva = at - d2r::imageBase,
		               .expected = patches[i].stock,
		               .expectedSize = s.site.size,
		               .bytes = patches[i].bytes,
		               .size = s.site.size};
	}
	DWORD old = 0;
	if (!fits || VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) == 0) {
		VirtualFree(page, 0, MEM_RELEASE);
		std::snprintf(why, whySize, "relay stubs do not fit");
		return false;
	}
	if (!PatchBytesTogether(context, requests, RelayCount)) {  // the page stays: a failed commit may not have restored every site
		std::snprintf(why, whySize, "relay patches refused");
		return false;
	}
	plog::Info("charm rows: %zu relays in (IsCharmUsable thunk at image +0x%llx)", RelayCount,
	           static_cast<unsigned long long>(thunkOf(CharmSites[0]) - d2r::imageBase));
	return true;
}


auto InstallCharmRows(const D2RL::PluginContext* context, char* why, size_t whySize) noexcept -> bool {
	if (LoaderOwnsThunkSlots()) {
		return InstallCharmRelays(context, why, whySize);
	}
	std::snprintf(why, whySize, "signature or bytes differ");
	sigscan::Entry* const own[] = {&CharmCallSite, &ReqDisplaySite};
	sigscan::Resolve(own, 2, context->exeBase, nullptr, 0);
	if (!SwapThunkSlot(context, CharmCallSite, CharmCallOffset,
	                   reinterpret_cast<uint64_t>(static_cast<CharmActiveFn>(CharmActiveInRow)),
	                   reinterpret_cast<uint64_t*>(&g_charmActiveOriginal))) {
		return false;
	}
	// The tint is cosmetic and the rows work without it, so a miss is only logged.
	if (!SwapThunkSlot(context, ReqDisplaySite, ReqDisplayCallOffset,
	                   reinterpret_cast<uint64_t>(static_cast<ReqDisplayFn>(ReqDisplayInRow)),
	                   reinterpret_cast<uint64_t*>(&g_reqDisplayOriginal))) {
		plog::Warn("charm rows: the red tint hook was not installed (signature or bytes differ)");
	}
	return true;
}

// Item rules (item/registry.h): the order numbers keep InstallItemRules' earlier call order.
static void InstallItemCharmRows(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	char charmWhy[96] = "";
	const bool charms = InstallCharmRows(context, charmWhy, sizeof(charmWhy));
	char charmFail[160];  // the fixed text plus charmWhy
	std::snprintf(charmFail, sizeof(charmFail), " FAILED: charms work in every inventory row (%s)", charmWhy);
	rule(charms, "charm rows", charmFail);
}
PD2R_ITEM_RULE(InstallItemCharmRows, 110)
