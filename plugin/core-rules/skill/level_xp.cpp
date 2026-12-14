// Level-difference experience: PD2's factor for a level 20-24 player killing a higher-level monster (#2026).
//
// PD2 S14 0x103745d0 replaces 1.13c's XP factor (D2Game 0xdaa40) at its one call in the player XP function (+0xdc075
// in 0xdc030); the rule is plugin/common/level_xp.h. PD2's hireling XP (0x10373c30, its own copy of 0xdc030) never
// reaches the factor, so hirelings get none (#3383).
// D2R's XP function 93847 0x44ece0 serves every recipient (rdx, kept in r14): it calls the unit type 0x34b9d0 on the
// recipient at +0x44, then the stock factor 0x44fef0(player level, monster level, xp) at +0x90. No SDK service reaches
// the XP calculation, so both calls go through relays (RedirectCall, a MutationService patch of the E8 call):
// +0x44 notes whether the recipient is a player, +0x90 then applies PD2's factor to a player at 20-24, returns a
// hireling's XP unchanged and passes every other player to the stock factor with its arguments unchanged. The
// recipients are the players (award 0x44a3b0 +0x263, +0x2fe) and the killer's merc (+0x18d), so non-player is the merc.
// Other callers of 0x44fef0 are not touched.
#include "../item_rules.h"
#include "level_xp.h"
#include "log.h"
#include "registry.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

namespace lx = pd2::level_xp;

// 93847 0x44ece0 up to the factor call: mov r14,rdx; ... mov rcx,r14; call UnitType (+0x44); ... mov r8d,ebx;
// mov edx,edi; mov ecx,r15d; call Factor (+0x90).
constexpr const char* XpFn =
	"48 89 5c 24 18 48 89 7c 24 20 41 55 41 56 41 57 48 83 ec 20 bb ff ff 7f 00 41 8b f9 39 5c 24 60 45 8b f8 4c 8b f2 "
	"4c 8b e9 0f 4e 5c 24 60 85 db 7f 0a b8 01 00 00 00 e9 ?? ?? ?? ?? 49 8b ce 48 89 74 24 48 e8 ?? ?? ?? ?? 33 f6 85 "
	"c0 75 17 41 b8 ?? ?? 00 00 48 8d 15 ?? ?? ?? ?? 49 8b ce e8 ?? ?? ?? ?? eb 02 8b c6 41 0f b6 8d 06 01 00 00 8b d0 "
	"e8 ?? ?? ?? ?? 44 3b f8 7c 07 33 c0 e9 ?? ?? ?? ?? 44 8b c3 48 89 6c 24 40 8b d7 41 8b cf e8 ?? ?? ?? ??";
constexpr uint32_t UnitTypeCall = 0x44;
constexpr uint32_t FactorCall = 0x90;
// The callees' entries, checked before either call moves: 0x34b9d0 returns [unit] (0x44fef0's first jg is taken when m > p).
constexpr uint8_t UnitTypeEntry[] {0x48, 0x83, 0xec, 0x28, 0x48, 0x85, 0xc9, 0x75, 0x1d};
constexpr uint8_t FactorEntry[] {0x48, 0x83, 0xec, 0x28, 0x4d, 0x63, 0xc8, 0x3b, 0xd1, 0x0f, 0x8f};

using UnitTypeFn = int32_t (*)(const void*) noexcept;
using FactorFn = int32_t (*)(int32_t, int32_t, int32_t) noexcept;
uint64_t g_unitType = 0;
uint64_t g_factor = 0;
// Set at +0x44, read at +0x90 of the same call on the same thread; every path to +0x90 passes +0x44 first.
thread_local bool t_player = false;

auto RecipientType(const void* unit) noexcept -> int32_t {
	const int32_t type = reinterpret_cast<UnitTypeFn>(g_unitType)(unit);
	t_player = type == 0;
	return type;
}

auto Factor(int32_t playerLevel, int32_t monsterLevel, int32_t xp) noexcept -> int32_t {
	switch (lx::RouteFor(t_player, playerLevel, monsterLevel)) {
	case lx::Route::None:
		return xp;
	case lx::Route::Pd2:
		return lx::Scale(playerLevel, monsterLevel, xp);
	default:
		return reinterpret_cast<FactorFn>(g_factor)(playerLevel, monsterLevel, xp);
	}
}

template <size_t N>
auto CalleeIs(uint64_t base, uint64_t match, uint32_t callAt, const uint8_t (&entry)[N]) noexcept -> bool {
	const uint64_t site = base + match + callAt;
	int32_t rel = 0;
	std::memcpy(&rel, reinterpret_cast<const void*>(site + 1), 4);
	return std::memcmp(reinterpret_cast<const void*>(site + 5 + static_cast<int64_t>(rel)), entry, N) == 0;
}

}  // namespace

auto InstallLevelXp(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t match = 0;
	const bool found = sigscan::ScanUnique(context->exeBase, XpFn, 0, &match) == 1 &&
	                   CalleeIs(context->exeBase, match, UnitTypeCall, UnitTypeEntry) &&
	                   CalleeIs(context->exeBase, match, FactorCall, FactorEntry);
	// The type relay first: alone it only notes the type, so a refused second patch changes nothing.
	const bool on = found &&
	                RedirectCall(context, XpFn, UnitTypeCall, reinterpret_cast<uint64_t>(&RecipientType), &g_unitType) &&
	                RedirectCall(context, XpFn, FactorCall, reinterpret_cast<uint64_t>(&Factor), &g_factor);
	plog::Info("level-xp: pd2 level 20-24 factor %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; level-xp: pd2 level 20-24 factor %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallLevelXp, 530)
