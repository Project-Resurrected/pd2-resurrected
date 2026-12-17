// #3364: Assassin sentries keep mastery and target-side resistance rules, but not caster pierce.
#include "common.h"
#include "registry.h"
#include "../item/shared.h"
#include "log.h"

#include <cstdio>
#include <cstring>

namespace {

using d2r::Game;
using d2r::Unit;

// PD2R monstats rows (the compiled table skips Expansion), not classic PD2 IDs.
constexpr int32_t TrapWakeOfFire = 410;
constexpr int32_t TrapChargedBolt = 411;
constexpr int32_t TrapLightning = 412;
constexpr int32_t TrapWakeOfInferno = 415;
constexpr int32_t TrapDeath = 416;
constexpr int32_t TrapChainLightning = 759;

constexpr bool IsSentry(int32_t type, int32_t id) noexcept {
	return type == 1 && (id == TrapWakeOfFire || id == TrapChargedBolt || id == TrapLightning ||
	                     id == TrapWakeOfInferno || id == TrapDeath || id == TrapChainLightning);
}
constexpr bool IsElementalPierce(int32_t stat) noexcept { return stat >= 333 && stat <= 336; }
static_assert(IsSentry(1, 759) && !IsSentry(0, 759) && !IsSentry(1, 413));
static_assert(IsElementalPierce(333) && IsElementalPierce(336) &&
              !IsElementalPierce(332) && !IsElementalPierce(337));

bool HasSentrySource(Game* game, Unit* source) noexcept {
	// A child projectile may refer to its parent missile rather than directly to the trap.
	for (int depth = 0; source != nullptr && depth < 4; ++depth) {
		const auto type = d2r::At<int32_t>(source, d2r::rva::UnitType);
		if (type != 3) {
			return IsSentry(type, d2r::At<int32_t>(source, d2r::rva::UnitClassId));
		}
		source = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, source);
	}
	return false;
}

// Native resistance initializes 12 local 0x40-byte component descriptors. In each, +0x10 is the
// attacker-side pierce stat (e.g. fire 333); -1 is the no-stat sentinel used by non-piercing components.
// The loader-owned component callback stays in place: it dispatches CombatService with the damage-field
// pointer, not the pierce stat. The defender's resistance, pierce-immunity gating, absorb and mastery are untouched.
void FilterPierce(const uint8_t* hit, uint8_t* component) noexcept {
	const auto stat = d2r::At<int32_t>(component, 0x10);
	const auto* amount = d2r::At<const int32_t*>(component, 0);
	if (!IsElementalPierce(stat) || amount == nullptr || *amount <= 0) {
		return;
	}
	auto* game = d2r::At<Game*>(hit, 0);
	auto* attacker = d2r::At<Unit*>(hit, 0x10);
	const auto* damage = d2r::At<const void*>(hit, 0x28);
	if (game != nullptr &&
	    (HasSentrySource(game, attacker) || HasSentrySource(game, CurrentDamageMissile(game, damage)))) {
		constexpr int32_t NoAttackerPierce = -1;
		std::memcpy(component + 0x10, &NoAttackerPierce, sizeof(NoAttackerPierce));
	}
}

// At the native component call preparation (D2R 3.4 95032, D2RLoader 1.4), the three instructions
// overwritten below only set RCX/RDX/R8. A call relay runs our filter, then replays those arguments
// and returns to the loader's unchanged CALL. At this site the original RSP is 16-aligned.
constexpr const char* LoopPattern =
    "48 8d 5d 80 83 7b 24 00 74 05 45 85 e4 74 22 44 8b c7 48 8d 4c 24 40 48 8b d3 e8 ?? ?? ?? ?? "
    "44 8b 64 24 60 41 ff c6 48 83 c3 40 41 83 fe 0c";
constexpr uint64_t PrepAt = 15;
constexpr uint8_t Prep[] = {0x44, 0x8b, 0xc7, 0x48, 0x8d, 0x4c, 0x24, 0x40, 0x48, 0x8b, 0xd3};

bool InstallFilter(const D2RL::PluginContext* context) noexcept {
	uint64_t match = 0;
	if (d2r::sig::MissileOwner.state != sigscan::State::Ok ||
	    sigscan::ScanUnique(context->exeBase, LoopPattern, 0, &match) != 1) {
		return false;
	}
	uint8_t* relay = itemrules::AllocateRelay(context->exeBase);
	if (relay == nullptr) {
		return false;
	}
	// CALL pushes 8 bytes; sub rsp,0x28 allocates Win64 shadow space and realigns the stack.
	// RCX = original RSP+0x40 (hit context), RDX = RBX (component). After restoring the stack,
	// original RSP is relay RSP+8; reissue the original instruction's LEA with that adjustment.
	constexpr uint8_t Head[] = {0x48, 0x83, 0xec, 0x28, 0x48, 0x8d, 0x4c, 0x24, 0x70,
	                             0x48, 0x8b, 0xd3, 0x48, 0xb8};
	constexpr uint8_t Tail[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x28, 0x44, 0x8b, 0xc7,
	                             0x48, 0x8d, 0x4c, 0x24, 0x48, 0x48, 0x8b, 0xd3, 0xc3};
	const uint64_t filter = reinterpret_cast<uint64_t>(&FilterPierce);
	std::memcpy(relay, Head, sizeof(Head));
	std::memcpy(relay + sizeof(Head), &filter, sizeof(filter));
	std::memcpy(relay + sizeof(Head) + sizeof(filter), Tail, sizeof(Tail));
	const auto step = context->exeBase + match + PrepAt;
	const auto reach = reinterpret_cast<int64_t>(relay) - static_cast<int64_t>(step + 5);
	const auto relative = static_cast<int32_t>(reach);
	DWORD old = 0;
	if (reach != relative || VirtualProtect(relay, 0x1000, PAGE_EXECUTE_READ, &old) == 0) {
		VirtualFree(relay, 0, MEM_RELEASE);
		return false;
	}
	FlushInstructionCache(GetCurrentProcess(), relay, sizeof(Head) + sizeof(filter) + sizeof(Tail));
	uint8_t call[sizeof(Prep)] = {0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
	std::memcpy(call + 1, &relative, sizeof(relative));
	return context->PatchBytes(match + PrepAt, Prep, sizeof(Prep), call, sizeof(call));
}

}  // namespace

auto InstallSentryPierce(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = InstallFilter(context);
	plog::Info("sentry-pierce: PD2 sentry resistance rules %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; sentry pierce %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallSentryPierce, 680)
