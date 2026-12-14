// A Fire Enchanted monster's death explosion takes PD2's Nightmare damage (#3379).
//
// 1.13c D2Game's Fire Enchanted death handler +0x266b0 (umod 9's death slot, table entry D2Game +0x10f528) rolls
// MonsterCEDamagePercent of the monster's life, scales it by difficulty, then deals 60% plus a random 40% through
// missile 117. PD2 patches only the Nightmare scale (plugin/common/fire_enchanted_explosion.h): x - x/3 becomes about
// x/3. D2R's handler (0x49f650, D2R 3.4 / loader 1.4.0) scales by difficultylevels' MonsterFireEnchantExplosionDamagePercent
// ([r10+0x64], 50 on Nightmare) at 0x49f8e8, inline. That step's first 10 bytes become a jmp to a relay: on Nightmare
// ([rsp+0x64], the difficulty D2R fetched the record with) it puts PD2's value in ebx and resumes at the 60% split
// (0x49f994); otherwise it runs the two moved instructions and resumes, so Normal and Hell keep D2R's own code. No SDK
// service covers boss-mod death events, so the step is patched through the MutationService. Server only; the damage
// reaches a joined client in the hit. Corpse Explosion (skills) and other umods do not run this handler.
#include "common.h"

#include "../item/shared.h"
#include "fire_enchanted_explosion.h"
#include "log.h"
#include "registry.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// mov edx,[rsp+0x64] / movzx ecx,byte [r13+0x106] / call (difficultylevels record) / mov r10,rax / test / je /
// movsxd r9,[rbp-0x74] / mov r11,(1/100 magic) / movsxd r8,[rax+0x60] (MonsterCEDamagePercent)
constexpr const char* RecordPattern =
    "8b 54 24 64 41 0f b6 8d 06 01 00 00 e8 ?? ?? ?? ?? 4c 8b d0 48 85 c0 0f 84 ?? ?? ?? ?? 4c 63 4d 8c "
    "49 bb 0b d7 a3 70 3d 0a d7 a3 4c 63 40 60";
constexpr uint64_t StepAt = 0xe3;   // the explosion-percent step, from the match
constexpr uint64_t SplitAt = 0xac;  // the 60% split, from the step
// movsxd rcx,[r10+0x64] (MonsterFireEnchantExplosionDamagePercent) / cmp ebx,0x100000
constexpr uint8_t Step[] = {0x49, 0x63, 0x4a, 0x64, 0x81, 0xfb, 0x00, 0x00, 0x10, 0x00};
constexpr uint8_t Split[] = {0x81, 0xfb, 0x00, 0x00, 0x10, 0x00, 0x7e, 0x44};  // cmp ebx,0x100000 / jle

auto NightmareExplosion(int32_t x) noexcept -> int32_t {
	return pd2::fire_enchanted::Pd2Nightmare(x);
}

// cmp dword [rsp+0x64],1 / je nm / <Step> / jmp [rip] step+10 / nm: push r11 (D2R's 1/100 magic, used by the split) /
// sub rsp,0x28 / mov ecx,ebx / mov rax,NightmareExplosion / call rax / add rsp,0x28 / pop r11 / mov ebx,eax /
// jmp [rip] split. The site's rsp is 16-aligned, so the call's is too.
auto WriteRelay(uint8_t* relay, uint64_t step) noexcept -> void {
	static constexpr uint8_t Gate[] = {0x83, 0x7c, 0x24, 0x64, 0x01, 0x74, 0x18};
	static constexpr uint8_t Jump[] = {0xff, 0x25, 0x00, 0x00, 0x00, 0x00};
	static constexpr uint8_t Head[] = {0x41, 0x53, 0x48, 0x83, 0xec, 0x28, 0x89, 0xd9, 0x48, 0xb8};
	static constexpr uint8_t Tail[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x28, 0x41, 0x5b, 0x89, 0xc3};
	const uint64_t back = step + sizeof(Step), split = step + SplitAt;
	const uint64_t entry = reinterpret_cast<uint64_t>(&NightmareExplosion);
	uint8_t* at = relay;
	const auto put = [&at](const void* bytes, size_t size) noexcept { std::memcpy(at, bytes, size); at += size; };
	put(Gate, sizeof(Gate));
	put(Step, sizeof(Step));
	put(Jump, sizeof(Jump));
	put(&back, 8);  // the je lands here: 7 + 10 + 6 + 8 = 0x1f
	put(Head, sizeof(Head));
	put(&entry, 8);
	put(Tail, sizeof(Tail));
	put(Jump, sizeof(Jump));
	put(&split, 8);
}

auto PatchNightmareExplosion(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t match = 0;
	if (sigscan::ScanUnique(context->exeBase, RecordPattern, 0, &match) != 1) {
		return false;
	}
	const uint64_t step = context->exeBase + match + StepAt;
	if (std::memcmp(reinterpret_cast<const void*>(step + SplitAt), Split, sizeof(Split)) != 0) {
		return false;
	}
	uint8_t* relay = itemrules::AllocateRelay(context->exeBase);
	if (relay == nullptr) {
		return false;
	}
	WriteRelay(relay, step);
	const int64_t reach = reinterpret_cast<int64_t>(relay) - static_cast<int64_t>(step + 5);
	const int32_t rel = static_cast<int32_t>(reach);
	uint8_t jump[sizeof(Step)] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90};
	std::memcpy(jump + 1, &rel, 4);
	DWORD old = 0;
	if (reach != rel || VirtualProtect(relay, 0x1000, PAGE_EXECUTE_READ, &old) == 0) {
		VirtualFree(relay, 0, MEM_RELEASE);
		return false;
	}
	// a refused patch leaves the page: a failed commit may not have restored the stock bytes
	return context->PatchBytes(match + StepAt, Step, sizeof(Step), jump, sizeof(jump));
}

}  // namespace

auto InstallNightmareFireEnchanted(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = PatchNightmareExplosion(context);
	plog::Info("nightmare-fire-enchanted: PD2's Nightmare death explosion %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; nightmare fire enchanted%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallNightmareFireEnchanted, 620)
