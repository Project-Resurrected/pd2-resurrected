// #3523: map entrances take their opener's portal look (entrance_look.h).
//
// D2R's HD unit setup (95032 0x778e00, D2Prism unit_translation.cpp) gives a unit its VfxVariant stream only for
// object 59: `cmp dword [rax],2; jne; cmp dword [rax+4],0x3b; jne skip; movzx r15d,byte [rax+0x1bb]` at 0x77902c
// (docs/research/cosmetics/portal-vfx-variant.md). The class test and the byte read become a call to a relay and a
// je to the same skip: object 59 still gets its byte, object 60 gets a recorded entrance look, everything else (and
// every red portal without a record) skips as before. The stream lookup after the site is null-safe for an entity
// without a VfxVariantComponent, and the setup swaps the base effect for the stream, so the red base does not stay.
// Same bytes on loader 1.3.1 and 1.4.0. D2RCore calls the function; the SDK has no unit visual service.
#include "entrance_look.h"

#include "event_players.h"
#include "part_registry.h"
#include "pd2_engine.h"

#include "log.h"
#include "sig.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <mutex>

namespace entrance_look {
namespace {

using d2r::At;

std::mutex g_lock;
Looks g_looks;
void* g_game = nullptr;  // host: the game the records belong to

constexpr int State = 220, Stat = 364;  // chronicleportal, customization_index (cosmetics/portal.h)

auto Ready(std::initializer_list<const sigscan::Entry*> entries) noexcept -> bool {
	for (const auto* entry : entries)
		if (entry->state != sigscan::State::Ok) return false;
	return true;
}

void Push(const Looks& looks) noexcept {
	for (const auto peer : event_players::Current().peers)
		if (peer) event_players::Send(peer, Message, &looks, sizeof looks);
}

// The relay's callee: the variant for this unit, -1 for the stock skip.
auto Pick(const uint8_t* unit) noexcept -> int32_t {
	const int32_t objectClass = At<int32_t>(unit, d2r::rva::UnitClassId);
	if (objectClass == 59) return At<uint8_t>(unit, 0x1bb);
	if (objectClass != 60) return -1;
	const uint8_t* data = At<uint8_t*>(unit, d2r::rva::UnitData);
	void* room = data ? d2r::Engine<void* (*)(const uint8_t*) noexcept>(d2r::sig::UnitRoom)(unit) : nullptr;
	if (!room) return -1;
	const int32_t where = d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room);
	int variant;
	{
		const std::lock_guard lock(g_lock);
		variant = g_looks.Lookup(where, data[8]);  // the destination byte SetPortalLevel writes
	}
	return variant ? variant : -1;
}

// "cmp [rax],2; jne; cmp [rax+4],0x3b; jne; movzx r15d,byte [rax+0x1bb]"; the patch starts at the class test
constexpr const char* Site = "83 38 02 0f 85 ?? ?? ?? ?? 83 78 04 3b 0f 85 ?? ?? ?? ?? 44 0f b6 b8 bb 01 00 00";
constexpr size_t SiteOffset = 9, SiteSize = 18;

// A page within rel32 reach of the image (as portal_travel.cpp's AllocateRelay)
auto AllocateRelay(uint64_t image) noexcept -> uint8_t* {
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	const uint64_t step = info.dwAllocationGranularity;
	const uint64_t reach = 0x70000000ull;
	const uint64_t low = image > reach ? image - reach : step;
	for (uint64_t at = (low + step - 1) & ~(step - 1); at < image; at += step) {
		if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
			return static_cast<uint8_t*>(p);
		}
	}
	return nullptr;
}

// rsp is 16-aligned at the site; only rax (the unit) is live in volatile registers there, and the code after it sets
// rcx and edx before use. r15d is the stock destination of the byte read.
void WriteRelay(uint8_t* at) noexcept {
	static constexpr uint8_t Head[] = {0x48, 0x8b, 0xc8, 0x48, 0x83, 0xec, 0x28, 0x48, 0xb8};  // mov rcx,rax; sub rsp,0x28; mov rax,imm64
	static constexpr uint8_t Tail[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x28, 0x44, 0x8b, 0xf8, 0x83, 0xf8, 0xff, 0xc3};  // call rax; add rsp,0x28; mov r15d,eax; cmp eax,-1; ret
	const uint64_t entry = reinterpret_cast<uint64_t>(&Pick);
	std::memcpy(at, Head, sizeof(Head));
	std::memcpy(at + sizeof(Head), &entry, 8);
	std::memcpy(at + sizeof(Head) + 8, Tail, sizeof(Tail));
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	uint64_t match = 0;
	if (sigscan::ScanUnique(context->exeBase, Site, 0, &match) != 1) {
		std::snprintf(report, size, "off: HD portal look site not unique");
		return;
	}
	const uint64_t site = match + SiteOffset;
	uint8_t stock[SiteSize];
	std::memcpy(stock, reinterpret_cast<const void*>(context->exeBase + site), sizeof(stock));
	int32_t typeRel = 0, classRel = 0;
	std::memcpy(&typeRel, reinterpret_cast<const void*>(context->exeBase + match + 5), 4);
	std::memcpy(&classRel, stock + 6, 4);
	const uint64_t skip = site + static_cast<int64_t>(typeRel);  // the type test's jne ends at the class test
	if (site + 10 + static_cast<int64_t>(classRel) != skip) {
		std::snprintf(report, size, "off: HD portal look tests skip to different places");
		return;
	}
	uint8_t* relay = AllocateRelay(context->exeBase);
	if (!relay) {
		std::snprintf(report, size, "off: no relay page");
		return;
	}
	WriteRelay(relay);
	const int64_t callReach = reinterpret_cast<int64_t>(relay) - static_cast<int64_t>(context->exeBase + site + 5);
	const int32_t callRel = static_cast<int32_t>(callReach);
	const int32_t jeRel = static_cast<int32_t>(static_cast<int64_t>(skip) - static_cast<int64_t>(site + 11));
	uint8_t patch[SiteSize] = {0xe8, 0, 0, 0, 0, 0x0f, 0x84, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};  // call relay; je skip
	std::memcpy(patch + 1, &callRel, 4);
	std::memcpy(patch + 7, &jeRel, 4);
	DWORD old;
	if (callReach != callRel || VirtualProtect(relay, 0x1000, PAGE_EXECUTE_READ, &old) == 0 ||
	    !context->PatchBytes(site, stock, sizeof(stock), patch, sizeof(patch))) {
		VirtualFree(relay, 0, MEM_RELEASE);
		std::snprintf(report, size, "off: HD portal look patch refused");
		return;
	}
	std::snprintf(report, size, "on: map entrances show their opener's portal look");
}

// UnitStateList and ListStatValue: the host reads the opener's look (Opening)
sigscan::Entry* const Uses[] = {&d2r::sig::UnitRoom, &d2r::sig::RoomLevelId, &d2r::sig::UnitStateList, &d2r::sig::ListStatValue};
parts::PartReg g_part(300, "entrancelook", Install, Uses);

}  // namespace

void Opening(void* game, void* player, int32_t level) noexcept {
	int variant = 0;
	if (game && player && Ready({&d2r::sig::UnitStateList, &d2r::sig::ListStatValue})) {
		auto* unit = static_cast<d2r::Unit*>(player);
		void* list = d2r::Engine<void* (*)(d2r::Unit*, int) noexcept>(d2r::sig::UnitStateList)(unit, State);
		const int stat = list ? d2r::Engine<int (*)(uint32_t, void*, int, int) noexcept>(d2r::sig::ListStatValue)(
		                            d2r::DataFlag(static_cast<d2r::Game*>(game)), list, Stat, 0) : 0;
		variant = OpenerVariant(list != nullptr, stat);
	}
	Looks copy;
	{
		const std::lock_guard lock(g_lock);
		if (g_game != game) g_looks = {};
		g_game = game;
		g_looks.Record(level, variant);
		copy = g_looks;
	}
	Push(copy);
}

void Failed(int32_t level) noexcept {
	Looks copy;
	{
		const std::lock_guard lock(g_lock);
		g_looks.Forget(level);
		copy = g_looks;
	}
	Push(copy);
}

void Joined(uint64_t peer) noexcept {
	Looks copy;
	{
		const std::lock_guard lock(g_lock);
		copy = g_looks;
	}
	event_players::Send(peer, Message, &copy, sizeof copy);
}

void Received(const void* data, uint32_t size) noexcept {
	Looks host;
	if (!data || size != sizeof host) return;
	std::memcpy(&host, data, size);
	const std::lock_guard lock(g_lock);
	if (!g_looks.Accept(host)) plog::Warn("entrance look: refused the host's records");
}

void Reset() noexcept {
	const std::lock_guard lock(g_lock);
	g_looks = {};
	g_game = nullptr;
}

}  // namespace entrance_look
