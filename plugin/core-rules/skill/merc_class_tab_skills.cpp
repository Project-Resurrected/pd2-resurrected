// Mercenaries gain no +class (stat 83) and no +skill-tab (stat 188) levels, as in PD2 (#3612).
//
// 1.13c D2Common's skill bonus (+0x4fcb0, not patched by PD2) reads stats 83 and 188 only for a player (unit type 0,
// +0x4fd05); every other unit goes to +0x4fd5e: single skill (97, at most 3 on a skill it has points in), element (126)
// and item-granted skill (107), after the all-skills stat 127.
//
// D2R's UnitSkillLevel (0x33d1e0) and bonus (0x3400a0) are thunks into D2RCore, whose bonus (1.4.0 D2RCore +0x4c3680)
// gives a hireling (unit type 1, +0x125 & 2) the class of its hireling.txt EquivalentCharClass (game 0x3473d0) and then
// adds 83 and 188 for that class's skills. With class 8 (none) the same code takes exactly 1.13c's non-player path.
// The column itself must stay: three equip checks in D2R (0x159ef4, 0x36c247, 0x472c09; through merc_rules.cpp's
// GearClass, #3903) let the Act 1 Rogue wear Amazon bows and the Act 5 Barbarian wear Barbarian helms with it.
//
// No SDK service reaches the skill bonus (GameRuleService only reads a skill's maximum), and D2RCore is never written.
// So 0x3473d0 is hooked and answers 8 when its caller is D2RCore's bonus, by return address; that is D2RCore's only call.
#include "registry.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/core_exports.h>
#include <Windows.h>

#include <cstdio>
#include <cstring>
#include <intrin.h>

namespace {

// D2RCore's bonus: cmp dword [r14],1 / jne / test byte [rcx+125h],2 / jne hireling / mov edi,[rcx+4] / xor ebx,ebx /
// jmp / xor eax,eax / jmp / hireling: mov ebx,eax / call [0x3473d0 slot] (+31) / mov rcx,r14 (the return address, +37) /
// mov edi,eax / mov eax,ebx / mov bl,1
constexpr const char* BonusPattern =
    "41 83 3e 01 75 09 f6 81 25 01 00 00 02 75 0e 8b 79 04 31 db eb 18 31 c0 e9 ?? ?? ?? ?? 89 c3 ff 15 ?? ?? ?? ?? "
    "4c 89 f1 89 c7 89 d8 b3 01";
constexpr int BonusCallAt = 31, BonusReturnAt = 37;
constexpr uint8_t HirelingClassEntry[] = {0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 0xc1};  // sub rsp,28h / mov rax,rcx
constexpr int32_t NoClass = 8;

using HirelingClassFn = int32_t (*)(d2r::Unit*) noexcept;
HirelingClassFn g_hirelingClass = nullptr;
uint64_t g_bonusReturn = 0;

auto ClassFor(d2r::Unit* unit, uint64_t caller) noexcept -> int32_t {
	return caller == g_bonusReturn ? NoClass : g_hirelingClass(unit);
}

auto HirelingClassHook(d2r::Unit* unit) noexcept -> int32_t {
	return ClassFor(unit, reinterpret_cast<uint64_t>(_ReturnAddress()));
}

auto HookSkillBonus(const D2RL::PluginContext* context) noexcept -> bool {
	const auto core = reinterpret_cast<uint64_t>(GetModuleHandleA(D2RL::CoreExports::CoreDllName));
	uint64_t bonus = 0;
	if (core == 0 || d2r::sig::HirelingClass.state != sigscan::State::Ok ||
	    sigscan::ScanUnique(core, BonusPattern, 0, &bonus) != 1) {
		return false;
	}
	// The bonus's slot must hold the hooked function, or the hook would never see its call.
	const uint64_t call = core + bonus + BonusCallAt;
	int32_t disp = 0;
	std::memcpy(&disp, reinterpret_cast<const void*>(call + 2), sizeof(disp));
	if (*reinterpret_cast<const uint64_t*>(call + 6 + disp) != d2r::sig::HirelingClass.address) {
		return false;
	}
	g_bonusReturn = core + bonus + BonusReturnAt;
	return context->InstallInlineHook(d2r::sig::HirelingClass.address - context->exeBase, HirelingClassEntry,
	                                  sizeof(HirelingClassEntry), &HirelingClassHook, &g_hirelingClass);
}

}  // namespace

auto InstallMercClassTabSkills(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = HookSkillBonus(context);
	plog::Info("merc +class/+tab skills: pd2 none %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; merc +class/+tab skills: pd2 none %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallMercClassTabSkills, 690)
