// The uber bosses keep only the modifiers PD2 gives them, so their resistances are the table's (#3980).
//
// 1.13c D2Game +0xee7b0 gives a boss its fixed modifiers by its class. PD2 points the call at +0xef40e to 0x10374690
// (PD2.gpr 0x10374620): monsters 704 to 709 (ubermephisto to uberbaal) get Extra Fast (6), 704 also its aura (30) and
// 707 Multishot (29), and nothing else in this step.
// D2R's own function (3.4 0x494a60) adds Magic Resistant (8) to 704, 705 and 709, Lightning Enchanted (17) to 704, Cold
// Enchanted (18) to 706, 708 and 709, and a poison hit (23) to 707. Their handlers raise the resistances too (0x38e430):
// 40 to cold, fire and lightning until two are at 100, or 75 to the modifier's own element. PD2's 60s and 90s then
// become immunities. Modifier 22 (questcomplete) changes no stats; its death handler (0x4a1480) only runs D2R's own Torch
// drop (0x5a8450), which core-events turns off, so it stays.
// The add function (0x4995e0: game, monster, modifier, first) refuses the four on these six; every other monster and
// modifier goes on to D2R's. No SDK service covers a class's fixed modifiers (EncounterService decides random ones).
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"
#include "sig_hook.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t UberMephisto = 704, UberBaal = 709;  // monstats ids, the same in PD2 and here
constexpr int32_t MagicResistant = 8, LightningEnchanted = 17, ColdEnchanted = 18, PoisonHit = 23;  // monumod ids

constexpr auto D2ROnlyMod(int32_t classId, int32_t mod) noexcept -> bool {
	return classId >= UberMephisto && classId <= UberBaal &&
	       (mod == MagicResistant || mod == LightningEnchanted || mod == ColdEnchanted || mod == PoisonHit);
}

using AddModFn = void (*)(Game*, Unit*, int32_t, int32_t) noexcept;
AddModFn g_addMod = nullptr;

auto AddMod(Game* game, Unit* monster, int32_t mod, int32_t first) noexcept -> void {
	if (monster != nullptr && At<int32_t>(monster, d2r::rva::UnitType) == d2r::rva::UnitMonster &&
	    D2ROnlyMod(At<int32_t>(monster, d2r::rva::UnitClassId), mod)) {
		return;
	}
	g_addMod(game, monster, mod, first);
}

// mov [rsp+0x18],rbx / push rbp / push rsi / push r14 / sub rsp,0x20 / movsxd rbp,r8d / mov r14d,r9d / mov rbx,rdx
constexpr const char* AddModPattern = "48 89 5c 24 18 55 56 41 56 48 83 ec 20 49 63 e8 45 8b f1 48 8b da 48 8b f1 48 85 d2";
constexpr uint8_t AddModEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56, 0x41, 0x56, 0x48, 0x83, 0xec, 0x20, 0x49, 0x63, 0xe8};

}  // namespace

auto InstallUberBossMods(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = sigscan::HookBySignature(context, "UberBossMods", AddModPattern, 0, AddModEntry, sizeof(AddModEntry),
	                                         &AddMod, &g_addMod);
	plog::Info("uber-boss-mods: pd2's modifiers on the uber bosses %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; uber-boss-mods: pd2's modifiers on the uber bosses %s",
		              on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallUberBossMods, 790)
