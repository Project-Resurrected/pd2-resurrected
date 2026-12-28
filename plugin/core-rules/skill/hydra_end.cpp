// The end effect of a Council Member's Hydra (#3702).
//
// When a Hydra ends, D2R's client (3.4 0x1a4150, Monster.cpp) picks the case by the monster's base (monstats BaseId,
// in r13d), but takes the overlay from its own class: class - 173, so 178-180 (hydra_end1-3) for hydra1-3 (351-353).
// PD2's monhydra1-3 (803-805), which Council Members cast with MonHydra, have hydra1-3 as their base: they reach the
// same case and get 630-632, past the end of overlay.txt (BC_ASSERT: nOverlay, CmnAccess.h:1107), so no effect plays.
// Reading the base there too gives them hydra1-3's effect; for hydra1-3 the base is the class, so nothing changes. No
// SDK service reaches the choice: a byte patch of the class read, found by signature.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// mov rcx,rdi; call UnitClassOf; xor r8d,r8d; mov rcx,rdi; lea edx,[rax-173]; call (add the overlay)
constexpr const char* HydraEndClass = "48 8b cf e8 ?? ?? ?? ?? 45 33 c0 48 8b cf 8d 90 53 ff ff ff e8";
constexpr int HydraEndClassAt = 3;  // the call

}  // namespace

auto InstallHydraEnd(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	static constexpr uint8_t Base[] = {0x41, 0x8b, 0xc5, 0x66, 0x90};  // mov eax,r13d; nop
	uint64_t rva = 0;
	bool on = sigscan::ScanUnique(context->exeBase, HydraEndClass, HydraEndClassAt, &rva) == 1;
	if (on) {
		uint8_t stock[sizeof(Base)] {};  // the call's distance differs between builds; the signature has checked the rest
		std::memcpy(stock, reinterpret_cast<const void*>(context->exeBase + rva), sizeof(stock));
		on = context->PatchBytes(rva, stock, sizeof(stock), Base, sizeof(Base));
	}
	plog::Info("hydra-end: a Hydra's end effect goes by its base %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; hydra-end: a Hydra's end effect goes by its base %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallHydraEnd, 740)
