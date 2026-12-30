// A Valkyrie Wing corrupted with +1 to All Skills stays on the character when it loads (#3889).
//
// D2R tests every item it loads (93847 0x4229c0, PlrSave.cpp) and deletes the ones it takes for hacked, with the sockets'
// content and without a word to the player ("Deleting bad item" in its log). For a save of today that is a second item with
// the same id and four tests by name: a Stone of Jordan without its all skills or with faster cast rate and another number,
// a String of Ears with all skills, and a helm (type 37) that is unique 205, Valkyrie Wing, with all skills:
//   0x422d15 ItemIsType(item, 37) / cmp fileIndex,205 / GetStat(list, 127, 0) / jg the item is bad
// PD2's corruption can add exactly +1 of that stat to any helm (cubemain, corrupt 50 with allskills 1), so here that one is a
// good item. No other recipe, rune, gem or jewel gives it to a helm, so a Wing without that outcome or with more than +1
// stays a bad item. tools/tests/test_corrupted_wing.py holds the two numbers against cubemain.
// No corruption or recipe gives it to a belt, nor changes a Stone of Jordan's, so those tests stay. No SDK service reaches
// this function: its one GetStat call, found by signature, is redirected.
#include "../item_rules.h"  // RedirectCall
#include "registry.h"

#include "log.h"

#include <cstdint>

namespace {

// mov edx,37; mov rcx,r13 (the item); call ItemIsType; test eax,eax; je good; cmp r14d,205; jne good; movzx ecx,[r15+0x106];
// lea r8d,[r14-78] (stat 127); xor r9d,r9d; mov rdx,rdi (the item's stats); call GetStat; test eax,eax; jle good
constexpr const char* WingTest =
    "ba 25 00 00 00 49 8b cd e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 41 81 fe cd 00 00 00 0f 85 ?? ?? ?? ?? "
    "41 0f b6 8f 06 01 00 00 45 8d 46 b2 45 33 c9 48 8b d7 e8 ?? ?? ?? ?? 85 c0 0f 8e";
constexpr uint32_t WingStatCallAt = 52;
constexpr int32_t StatCorrupted = 413;       // itemstatcost corrupted: the outcome's code, cubemain's corrupt value
constexpr int32_t AllSkillsOutcome = 50;     // the outcome that gives a helm all skills
constexpr int32_t AllSkillsOutcomeBonus = 1;

using GetStatFn = int32_t (*)(int32_t version, const void* list, int32_t stat, int32_t layer) noexcept;
uint64_t g_getStat = 0;  // D2R's (93847 0x2f5df0), set by RedirectCall before the call can land

// The Wing's all skills, as the test reads them: none for that outcome's own +1
auto WingSkills(int32_t version, const void* list, int32_t stat, int32_t layer) noexcept -> int32_t {
	const auto getStat = reinterpret_cast<GetStatFn>(g_getStat);
	const int32_t skills = getStat(version, list, stat, layer);
	return skills == AllSkillsOutcomeBonus && getStat(version, list, StatCorrupted, 0) == AllSkillsOutcome ? 0 : skills;
}

}  // namespace

static void InstallItemLoadCheck(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	const bool on = RedirectCall(context, WingTest, WingStatCallAt, reinterpret_cast<uint64_t>(&WingSkills), &g_getStat);
	plog::Info("load check: a Valkyrie Wing corrupted with +1 to all skills is a good item: %s", on ? "on" : "FAILED");
	rule(on, "corrupted Valkyrie Wing loads", " FAILED (signature or bytes differ)");
}
PD2R_ITEM_RULE(InstallItemLoadCheck, 290)
