// #3523: map entrances take their opener's portal look (entrance_look.h).
//
// D2R's HD unit setup (95032 0x778e00, D2Prism unit_translation.cpp) gives a unit its VfxVariant stream only for
// object 59: `cmp dword [rax],2; jne; cmp dword [rax+4],0x3b; jne skip; movzx r15d,byte [rax+0x1bb]` at 0x77902c
// (docs/research/cosmetics/portal-vfx-variant.md). The class test and the byte read become a call to a relay and a
// je to the same skip: object 59 still gets its byte, object 60 gets a recorded entrance look, everything else (and
// every red portal without a record) skips as before. The stream lookup after the site is null-safe for an entity
// without a VfxVariantComponent, and the setup swaps the base effect for the stream, so the red base does not stay.
// Same bytes on loader 1.3.1 and 1.4.0. D2RCore calls the function; the SDK has no unit visual service.
//
// A guest gets the records over the plugin channel, which can be later than D2R's object packet: the setup then built
// the entrance red, and runs again only when the unit is rebuilt (re-entry). So the relay also remembers such an entrance
// (its HD entity, from the setup's own registers), and once the record arrives a UI-thread refresh redoes the setup's
// stream step for it with the setup's own functions, read from the calls in the same block: the entity's VFX slot, its
// VfxVariantStream, the stream's effect handle (loaded: state 4), the old effect's release and the new effect. It runs
// only on the thread that ran the setup, only for a live entity of the same registry whose client unit is still that
// entrance, and never asserts: anything else leaves the stock red.
#include "entrance_look.h"

#include "event_players.h"
#include "native_map.h"
#include "part_registry.h"
#include "pd2_engine.h"
#include "portal_state.h"

#include "log.h"
#include "sig.h"

#include <windows.h>

#include <D2RLPlugin/threads.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <utility>

namespace entrance_look {
namespace {

using d2r::At;

std::mutex g_lock;
Looks g_looks;
void* g_game = nullptr;  // host: the game the records belong to

using pd2::portal::State, pd2::portal::Stat;

// The setup's own steps (see the block signature below)
using VfxSlotFn = uint64_t* (*)(void* registry, uint32_t entity) noexcept;
using StreamStorageFn = uint8_t* (*)(void* registry) noexcept;
using StreamIndexFn = uint64_t (*)(uint8_t* storage, uint32_t entity) noexcept;
using StreamAtFn = uint64_t* (*)(uint8_t* stream, uint64_t index) noexcept;
using ReleaseEffectFn = void (*)(uint64_t* slot) noexcept;
using CreateEffectFn = uint64_t (*)(uint64_t system, uint64_t* handle) noexcept;
using RegistryKeyFn = uint64_t (*)() noexcept;
using RegistryFn = void* (*)(uint64_t key) noexcept;
struct Engine {
	VfxSlotFn slot;
	StreamStorageFn storage;
	StreamIndexFn index;
	StreamAtFn at;
	ReleaseEffectFn release;
	CreateEffectFn create;
	const uint64_t* system;
	RegistryKeyFn registryKey;
	RegistryFn registry;
} g_engine {};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
Lates g_lates;                          // under g_lock
void* g_registry = nullptr;             // under g_lock: the registry the setup used
std::atomic<uint32_t> g_setupThread {0};
std::atomic<bool> g_refreshQueued {false};
std::atomic<bool> g_warnedThread {false};
unsigned g_attempts = 0;                // UI thread

auto Ready(std::initializer_list<const sigscan::Entry*> entries) noexcept -> bool {
	for (const auto* entry : entries)
		if (entry->state != sigscan::State::Ok) return false;
	return true;
}

void Push(const Looks& looks) noexcept {
	for (const auto peer : event_players::Current().peers)
		if (peer) event_players::Send(peer, Message, &looks, sizeof looks);
}

// The relay's callee: the variant for this unit, -1 for the stock skip. `registry` and `entity` are the setup's rdi
// and r12d, the arguments of its own VFX slot call right after the site.
auto Pick(const uint8_t* unit, void* registry, uint32_t entity) noexcept -> int32_t {
	const int32_t objectClass = At<int32_t>(unit, d2r::rva::UnitClassId);
	if (objectClass == 59) return At<uint8_t>(unit, 0x1bb);
	if (objectClass != 60) return -1;
	const uint8_t* data = At<uint8_t*>(unit, d2r::rva::UnitData);
	void* room = data ? d2r::Engine<void* (*)(const uint8_t*) noexcept>(d2r::sig::UnitRoom)(unit) : nullptr;
	if (!room) return -1;
	const int32_t where = d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room);
	const int32_t level = data[8];  // the destination byte SetPortalLevel writes
	int variant;
	{
		const std::lock_guard lock(g_lock);
		variant = g_looks.Lookup(where, level);
		if (!variant && where == Harrogath && native_map::IsNativeMapLevel(level) && g_engine.create) {
			g_lates.Add({entity, At<uint32_t>(unit, d2r::rva::UnitIdField), level, GetTickCount64()});
			g_registry = registry;
			g_setupThread = GetCurrentThreadId();
		}
	}
	return variant ? variant : -1;
}

// The setup's stream step for a remembered entrance. True: done (applied, or no longer applicable); false: try again.
auto Apply(void* registry, const Late& late, int variant) noexcept -> bool {
	const Engine& e = g_engine;
	auto* r = static_cast<uint8_t*>(registry);
	// the entity is alive: the setup's own check of the registry's entity list (+0x30, +0x38)
	const uint64_t first = At<uint64_t>(r, 0x30), last = At<uint64_t>(r, 0x38);
	const uint64_t at = late.entity & 0xfffff;
	if (at >= (last - first) >> 2 || reinterpret_cast<const uint32_t*>(first)[at] != late.entity) return true;
	// and its client unit is still that entrance
	const uint8_t* unit = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(late.unit, 2);
	const uint8_t* data = unit ? At<uint8_t*>(unit, d2r::rva::UnitData) : nullptr;
	if (!data || At<int32_t>(unit, d2r::rva::UnitClassId) != 60 || data[8] != late.level) return true;
	uint64_t* slot = e.slot(registry, late.entity);
	uint8_t* storage = e.storage(registry);
	if (!slot || !storage) return true;
	// the entity has a VfxVariantStream: the setup's sparse-page check
	const uint64_t pages = At<uint64_t>(storage, 8), end = At<uint64_t>(storage, 0x10), page = (late.entity >> 8) & 0xfff;
	if (page >= (end - pages) >> 3) return true;
	const auto* entries = reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint64_t*>(pages)[page]);
	if (!entries || (entries[late.entity & 0xff] & 0xfffff) == 0xfffff) return true;
	uint8_t* stream = At<uint8_t*>(storage, 0x38) + e.index(storage, late.entity) * 0x98;
	if (static_cast<uint64_t>(variant) >= At<uint64_t>(stream, 8)) return true;
	const uint64_t handle = *e.at(stream, static_cast<uint64_t>(variant));
	if (!handle) return true;
	if (At<uint8_t>(reinterpret_cast<const uint8_t*>(handle), 0xc8) != 4) return false;  // not loaded yet
	if (*slot) {
		if (At<uint64_t>(reinterpret_cast<const uint8_t*>(*slot), 8) == handle) return true;
		e.release(slot);
		if (*slot) return true;  // as the setup: an effect that stays is left alone
	}
	uint64_t local = handle;
	InterlockedIncrement(reinterpret_cast<volatile LONG*>(handle + 0xc4));  // the setup's lock xadd before the hand-over
	*slot = e.create(*e.system, &local);
	return true;
}

void Refresh(const D2RL::PluginContext* context, void*) noexcept;

void QueueRefresh() noexcept {
	if (g_threads && !g_refreshQueued.exchange(true) &&
	    g_threads->runOnUiThread(g_context, Refresh, nullptr) != D2RL::Threads::Result::Success) {
		g_refreshQueued = false;
	}
}

void Refresh(const D2RL::PluginContext*, void*) noexcept {
	g_refreshQueued = false;
	if (!g_setupThread.load() || GetCurrentThreadId() != g_setupThread.load()) {
		// the registry belongs to the setup's thread: without proof that this is it, leave the stock red
		if (!g_warnedThread.exchange(true)) plog::Warn("entrance look: the UI thread is not the HD setup's; no refresh");
		return;
	}
	void* current = g_engine.registry(g_engine.registryKey());
	std::array<std::pair<Late, int>, Capacity> due {};
	size_t count = 0;
	{
		const std::lock_guard lock(g_lock);
		if (current != g_registry) {
			g_lates = {};
			return;
		}
		g_lates.Take(g_looks, GetTickCount64(), [&](const Late& late, int variant) {
			due[count++] = {late, variant};
			return true;
		});
	}
	bool again = false;
	for (size_t i = 0; i < count; ++i) {  // outside the lock: Pick takes it on this thread
		if (Apply(current, due[i].first, due[i].second)) continue;
		again = true;
		const std::lock_guard lock(g_lock);
		g_lates.Add(due[i].first);
	}
	if (again && ++g_attempts < 600) QueueRefresh();
}

// The setup's whole variant block, 0x77902c-0x7791b6 on 95032: "cmp [rax],2; jne; cmp [rax+4],0x3b; jne; movzx r15d,
// byte [rax+0x1bb]", the VFX slot call (rdi, r12d), the stream storage and its index, the effect handle, the release of
// the old effect and the new one. Calls and RIP displacements are wildcards. The patch starts at the class test.
constexpr const char* Block =
    "83 38 02 0f 85 ?? ?? ?? ?? 83 78 04 3b 0f 85 ?? ?? ?? ?? 44 0f b6 b8 bb 01 00 00 41 8b d4 48 8b cf e8 ?? "
    "?? ?? ?? 48 8b 57 30 48 8b f0 48 8b 4f 38 41 8b c4 48 2b ca 25 ff ff 0f 00 48 c1 f9 02 41 8b dc 48 3b c1 "
    "73 06 44 39 24 82 74 14 48 8d 4c 24 54 c6 44 24 54 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b cf e8 ?? ?? ?? "
    "?? 4c 8b f0 48 8b d3 48 c1 ea 08 81 e2 ff 0f 00 00 48 8b 40 08 49 8b 4e 10 48 2b c8 48 c1 f9 03 48 3b d1 "
    "73 35 48 8b 0c d0 48 85 c9 74 2c 0f b6 c3 8b 0c 81 81 e1 ff ff 0f 00 81 f9 ff ff 0f 00 74 18 41 8b d4 49 "
    "8b ce e8 ?? ?? ?? ?? 48 69 d8 98 00 00 00 49 03 5e 38 eb 02 33 db 48 85 f6 0f 84 ?? ?? ?? ?? 48 85 db 0f "
    "84 ?? ?? ?? ?? 4d 8b f7 4c 3b 7b 08 72 14 48 8d 4c 24 55 c6 44 24 55 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 49 "
    "8b d6 48 8b cb e8 ?? ?? ?? ?? 48 8b 08 0f b6 81 c8 00 00 00 3c 04 74 14 48 8d 4c 24 56 c6 44 24 56 00 e8 "
    "?? ?? ?? ?? 84 c0 74 01 cc 48 8b 0e 48 85 c9 74 27 49 8b d6 48 8b cb e8 ?? ?? ?? ?? 48 8b 0e 48 8b 00 48 "
    "39 41 08 74 0b 48 8b ce e8 ?? ?? ?? ?? 48 8b 0e 48 85 c9 75 3a 4c 8b 3d ?? ?? ?? ?? 49 8b d6 48 8b cb e8 "
    "?? ?? ?? ?? 48 8b 08 48 89 4d d0 48 85 c9 74 0d b8 01 00 00 00 f0 0f c1 81 c4 00 00 00 48 8d 55 d0 49 8b "
    "cf e8 ?? ?? ?? ?? 48 89 06";
constexpr size_t SiteOffset = 9, SiteSize = 18;
// Offsets in Block of the calls and the global the refresh reuses
constexpr size_t SlotCall = 0x21, StorageCall = 0x65, IndexCall = 0xb1, AtCall = 0xfa, ReleaseCall = 0x143,
                 SystemLoad = 0x150, CreateCall = 0x182;
// The setup's registry: "call key; mov rcx,rax; call registry; mov [rsp+0x40],r14b; lea rdx,[r15+0x24]; mov rdi,rax"
constexpr const char* RegistryCalls = "e8 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 44 88 74 24 40 49 8d 57 24 48 8b f8";

auto CallTarget(uint64_t base, uint64_t at) noexcept -> uint64_t {
	int32_t rel = 0;
	std::memcpy(&rel, reinterpret_cast<const void*>(base + at + 1), 4);
	return base + at + 5 + static_cast<int64_t>(rel);
}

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
// rcx and edx before use. rdi (registry) and r12d (entity) are callee-saved. r15d is the stock destination of the byte read.
void WriteRelay(uint8_t* at) noexcept {
	// mov rcx,rax; mov rdx,rdi; mov r8d,r12d; sub rsp,0x28; mov rax,imm64
	static constexpr uint8_t Head[] = {0x48, 0x8b, 0xc8, 0x48, 0x8b, 0xd7, 0x45, 0x8b, 0xc4, 0x48, 0x83, 0xec, 0x28, 0x48, 0xb8};
	static constexpr uint8_t Tail[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x28, 0x44, 0x8b, 0xf8, 0x83, 0xf8, 0xff, 0xc3};  // call rax; add rsp,0x28; mov r15d,eax; cmp eax,-1; ret
	const uint64_t entry = reinterpret_cast<uint64_t>(&Pick);
	std::memcpy(at, Head, sizeof(Head));
	std::memcpy(at + sizeof(Head), &entry, 8);
	std::memcpy(at + sizeof(Head) + 8, Tail, sizeof(Tail));
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	uint64_t match = 0, registryCalls = 0;
	if (sigscan::ScanUnique(context->exeBase, Block, 0, &match) != 1 ||
	    sigscan::ScanUnique(context->exeBase, RegistryCalls, 0, &registryCalls) != 1) {
		std::snprintf(report, size, "off: HD portal look block not unique");
		return;
	}
	const uint64_t base = context->exeBase, block = base + match;
	int32_t systemRel = 0;
	std::memcpy(&systemRel, reinterpret_cast<const void*>(block + SystemLoad + 3), 4);
	const Engine engine {
		reinterpret_cast<VfxSlotFn>(CallTarget(block, SlotCall)),
		reinterpret_cast<StreamStorageFn>(CallTarget(block, StorageCall)),
		reinterpret_cast<StreamIndexFn>(CallTarget(block, IndexCall)),
		reinterpret_cast<StreamAtFn>(CallTarget(block, AtCall)),
		reinterpret_cast<ReleaseEffectFn>(CallTarget(block, ReleaseCall)),
		reinterpret_cast<CreateEffectFn>(CallTarget(block, CreateCall)),
		reinterpret_cast<const uint64_t*>(block + SystemLoad + 7 + static_cast<int64_t>(systemRel)),
		reinterpret_cast<RegistryKeyFn>(CallTarget(base + registryCalls, 0)),
		reinterpret_cast<RegistryFn>(CallTarget(base + registryCalls, 8)),
	};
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
	g_context = context;
	const bool threads = context->QueryService(&g_threads) == D2RL::ServiceQueryResult::Success &&
	                     D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize);
	if (!threads) g_threads = nullptr;
	if (threads) g_engine = engine;  // set last: Pick remembers late entrances only with a refresh to apply them
	std::snprintf(report, size, "on: map entrances show their opener's portal look%s", threads ? "" : " (no late refresh)");
}

// UnitStateList and ListStatValue: the host reads the opener's look (Opening)
sigscan::Entry* const Uses[] = {&d2r::sig::UnitRoom, &d2r::sig::RoomLevelId, &d2r::sig::UnitStateList, &d2r::sig::ListStatValue,
                                &d2r::sig::ClientFindUnit};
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
	{
		const std::lock_guard lock(g_lock);
		if (!g_looks.Accept(host)) {
			plog::Warn("entrance look: refused the host's records");
			return;
		}
		if (g_lates.Empty()) return;
		g_attempts = 0;
	}
	QueueRefresh();
}

void Reset() noexcept {
	const std::lock_guard lock(g_lock);
	g_looks = {};
	g_game = nullptr;
	g_lates = {};
	g_registry = nullptr;
}

}  // namespace entrance_look
