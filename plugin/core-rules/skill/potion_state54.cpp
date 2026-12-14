// Potions work while the player is uninterruptable (state 54, set by D2Game's 0x48e820 from skill starts such as
// Whirlwind's srvst 38), as in PD2 (#3380).
//
// Host. 1.13c D2Game's client command gate (+0xcc550) refuses commands 0x20 (use item) and 0x26 (use belt item) from a
// player in state 54 (+0xcc5a7, jne +0xcc5ae); PD2 NOPs that jne (a patch record ProjectDiablo.dll builds at 0x1012256d:
// D2Game +0xcc5ae, 2 x 0x90), so only the null-unit and dead checks after it remain. On loader 1.4 the gate is D2RCore's
// host dispatcher (1.4.0 D2RCore +0xa11770): after its dead check (game 0x34c2c0) it calls the game's UnitHasState
// (0x3351b0) through a symbol slot with the command byte in r13 and drops the command as Ignored. The SDK's client
// command wrappers run after that gate (D2RCore +0xa11ac5), so no service reaches it: UnitHasState is hooked and answers
// 0 for state 54 when the caller is that gate (its return address) and the command (r13, passed in r8 by a two-instruction
// stub) is 0x20 or 0x26. D2R's client sends 0x26 for every use, belt and backpack.
//
// Client. 1.13c D2Client's belt use (+0x29990) asks the "item blocked" test (+0x81cb0: stat list flag 2, or the local
// player in state 54) before it sends 0x26; PD2 points that call (+0x29a31) at 0x103a5ec0 -> 0x102f3e70, where state 54
// blocks only a player with no life. D2R's belt use (0x229440) calls the same test (0x1c7360) at 0x229594; that call is
// redirected here. The other 42 callers keep D2R's test, as PD2 keeps 1.13c's: right-click use in the backpack (1.13c
// +0x98cec, D2R 0x2c7654) still refuses in state 54 on the client.
//
// Tint. PD2 also points the state-54 test of two 1.13c draws at 0x102f3ec0 (state 54 counts only with no life): the
// belt's red "blocked" box (+0x28fcf) and the equipped items' background (+0x957ac, the 11 body locations). D2R's belt
// draw (0x226340) and equipment-slot draw (0x2c9940) ask ItemBlocked instead; their calls (two and three, the second
// of each the controller highlight) are redirected to the same test as the belt use, so a pending use stays red.
#include "potion_state54.h"
#include "registry.h"
#include "../item_rules.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/core_exports.h>
#include <Windows.h>

#include <cstdio>
#include <cstring>
#include <intrin.h>

namespace {

using d2r::Unit;
using namespace pd2r::potion54;

// D2RCore's host gate: mov rcx,[rbp+70h] / mov edx,36h / call [UnitHasState slot] / nop / test eax,eax / je run /
// mov sil,1 / cmp r13b,26h (the command byte is r13). The return address is the nop, +15.
constexpr const char* GatePattern = "48 8b 4d 70 ba 36 00 00 00 ff 15 ?? ?? ?? ?? 90 85 c0 74 ?? 40 b6 01 41 80 fd 26";
constexpr int GateCallAt = 9, GateReturnAt = 15;
// UnitHasState's entry: mov [rsp+8],rbx / mov [rsp+10h],rsi / push rdi / sub rsp,20h
constexpr uint8_t HasStateEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20};

// D2R's belt use 0x229440: cmp byte [rax+12Ch],0 / jz / mov rcx,rbp / call ItemBlocked (+16) / test eax,eax / jnz /
// mov rcx,rbp / call
constexpr const char* BeltPattern =
    "80 b8 2c 01 00 00 00 0f 84 ?? ?? ?? ?? 48 8b cd e8 ?? ?? ?? ?? 85 c0 0f 85 ?? ?? ?? ?? 48 8b cd e8";
constexpr uint32_t BeltCallAt = 16;
// The client's ItemBlocked 0x1c7360: sub rsp,28h / mov edx,2 / call StateListWithFlags (+9) / test rax,rax / jnz /
// call LocalPlayerSlot / mov ecx,eax / call ClientPlayer / test rax,rax / jz / mov edx,36h
constexpr const char* BlockedPattern =
    "48 83 ec 28 ba 02 00 00 00 e8 ?? ?? ?? ?? 48 85 c0 75 29 e8 ?? ?? ?? ?? 8b c8 e8 ?? ?? ?? ?? 48 85 c0 74 11 ba 36 00 00 00";
constexpr int BlockedPendingCallAt = 9;

struct Site {
	const char* pattern;
	uint32_t callAt;
};
// The ItemBlocked calls of D2R's belt draw (0x22685d red box, 0x226a16 highlight) and equipment-slot draw (0x2c9af7
// background, 0x2c9b3b red box, 0x2c9e02 highlight)
constexpr Site DrawSites[] = {
    {"74 ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 74 ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 75 ?? 4d 85 ed 0f 85", 17},
    {"48 83 bf 60 05 00 00 00 48 8b d8 0f 86 ?? ?? ?? ?? 48 85 c0 0f 84 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 85 c0 0f 85", 29},
    {"48 89 5c 24 20 e8 ?? ?? ?? ?? 85 c0 74 ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8b ce e8", 17},
    {"48 8b cf e8 ?? ?? ?? ?? 41 8b cf eb ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8d 54 24 50 48 8b cf", 16},
    {"48 83 bf 60 05 00 00 00 0f 86 ?? ?? ?? ?? 48 8b 5c 24 60 48 85 db 0f 84 ?? ?? ?? ?? 48 8b cb e8 ?? ?? ?? ?? 85 c0 0f 85", 31},
};

using HasStateFn = int32_t (*)(Unit*, int32_t) noexcept;
using BlockedFn = int32_t (*)(Unit*) noexcept;
using PendingFn = void* (*)(Unit*, uint32_t) noexcept;

HasStateFn g_hasState = nullptr;
uint64_t g_gateReturn = 0;
PendingFn g_pending = nullptr;
BlockedFn g_blocked = nullptr;  // RedirectCall's original; BeltItemBlocked does the whole test itself
uint64_t g_itemBlocked = 0;      // ItemBlocked's address, once RedirectBeltUse has checked it

// Reached through the stub: `command` is the caller's r13, meaningful only at D2RCore's gate.
auto HasStateHook(Unit* unit, int32_t state, uint64_t command) noexcept -> int32_t {
	if (state == StateUninterruptable && GateSkips(command) &&
	    reinterpret_cast<uint64_t>(_ReturnAddress()) == g_gateReturn) {
		return 0;
	}
	return g_hasState(unit, state);
}

auto BeltItemBlocked(Unit* item) noexcept -> int32_t {
	if (g_pending(item, 2) != nullptr) {
		return 1;
	}
	Unit* player = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
	    d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	if (player == nullptr) {
		return 0;
	}
	const bool uninterruptable = d2r::Engine<HasStateFn>(d2r::sig::UnitHasState)(player, StateUninterruptable) != 0;
	const int32_t life = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(player, StatHitpoints, 0);
	return BeltBlocked(false, uninterruptable, life) ? 1 : 0;
}

auto HookHostGate(const D2RL::PluginContext* context) noexcept -> bool {
	const auto core = reinterpret_cast<uint64_t>(GetModuleHandleA(D2RL::CoreExports::CoreDllName));
	uint64_t gate = 0;
	if (core == 0 || d2r::sig::UnitHasState.state != sigscan::State::Ok || sigscan::ScanUnique(core, GatePattern, 0, &gate) != 1) {
		return false;
	}
	// The gate's slot must hold UnitHasState itself, or the hook would never see the gate's call.
	const uint64_t call = core + gate + GateCallAt;
	int32_t disp = 0;
	std::memcpy(&disp, reinterpret_cast<const void*>(call + 2), sizeof(disp));
	if (*reinterpret_cast<const uint64_t*>(call + 6 + disp) != d2r::sig::UnitHasState.address) {
		return false;
	}
	g_gateReturn = core + gate + GateReturnAt;
	auto* stub = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (stub == nullptr) {
		return false;
	}
	const uint8_t code[9] = {0x4d, 0x89, 0xe8, 0xff, 0x25, 0, 0, 0, 0};  // mov r8,r13 / jmp [rip+0]; &HasStateHook
	const uint64_t entry = reinterpret_cast<uint64_t>(&HasStateHook);
	std::memcpy(stub, code, sizeof(code));
	std::memcpy(stub + sizeof(code), &entry, sizeof(entry));
	DWORD old;
	if (VirtualProtect(stub, 0x1000, PAGE_EXECUTE_READ, &old) == 0 ||
	    !context->InstallInlineHook(d2r::sig::UnitHasState.address - context->exeBase, HasStateEntry,
	                                sizeof(HasStateEntry), static_cast<void*>(stub), reinterpret_cast<void**>(&g_hasState))) {
		VirtualFree(stub, 0, MEM_RELEASE);
		return false;
	}
	return true;
}

auto RedirectBeltUse(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t belt = 0, blocked = 0;
	if (d2r::sig::ClientPlayer.state != sigscan::State::Ok || d2r::sig::LocalPlayerSlot.state != sigscan::State::Ok ||
	    d2r::sig::UnitHasState.state != sigscan::State::Ok || d2r::sig::UnitStat.state != sigscan::State::Ok ||
	    sigscan::ScanUnique(context->exeBase, BeltPattern, 0, &belt) != 1 ||
	    sigscan::ScanUnique(context->exeBase, BlockedPattern, 0, &blocked) != 1) {
		return false;
	}
	// The belt call must reach ItemBlocked, whose first call is the pending test PD2 keeps.
	const uint64_t site = context->exeBase + belt + BeltCallAt, test = context->exeBase + blocked;
	int32_t rel = 0;
	std::memcpy(&rel, reinterpret_cast<const void*>(site + 1), sizeof(rel));
	if (site + 5 + rel != test) {
		return false;
	}
	std::memcpy(&rel, reinterpret_cast<const void*>(test + BlockedPendingCallAt + 1), sizeof(rel));
	g_pending = reinterpret_cast<PendingFn>(test + BlockedPendingCallAt + 5 + rel);
	g_itemBlocked = test;
	return RedirectCall(context, BeltPattern, BeltCallAt, reinterpret_cast<uint64_t>(&BeltItemBlocked),
	                    reinterpret_cast<uint64_t*>(&g_blocked));
}

// Every draw site must be found and call ItemBlocked before any is redirected, so the tint never changes half way.
auto RedirectDrawTint(const D2RL::PluginContext* context) noexcept -> bool {
	if (g_itemBlocked == 0) {
		return false;
	}
	for (const Site& site : DrawSites) {
		uint64_t at = 0;
		int32_t rel = 0;
		if (sigscan::ScanUnique(context->exeBase, site.pattern, 0, &at) != 1) {
			return false;
		}
		const uint64_t call = context->exeBase + at + site.callAt;
		std::memcpy(&rel, reinterpret_cast<const void*>(call + 1), sizeof(rel));
		if (*reinterpret_cast<const uint8_t*>(call) != 0xe8 || call + 5 + rel != g_itemBlocked) {
			return false;
		}
	}
	bool all = true;
	for (const Site& site : DrawSites) {
		uint64_t original = 0;
		all = RedirectCall(context, site.pattern, site.callAt, reinterpret_cast<uint64_t>(&BeltItemBlocked), &original) && all;
	}
	return all;
}

}  // namespace

auto InstallPotionState54(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool host = HookHostGate(context);
	const bool belt = RedirectBeltUse(context);
	const bool tint = belt && RedirectDrawTint(context);  // the draws show the belt use's test: never without it
	plog::Info("potion-state54: host use commands %s, client belt use %s, belt and equipment tint %s", host ? "on" : "FAILED",
	           belt ? "on" : "FAILED", tint ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; potion-state54: host %s, belt %s, tint %s", host ? "on" : "FAILED",
		              belt ? "on" : "FAILED", tint ? "on" : "FAILED");
	}
	return host && belt && tint;
}

PD2R_RULE(InstallPotionState54, 630)
