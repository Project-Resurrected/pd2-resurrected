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
// (its HD entity, from the setup's own registers), and once the record arrives a refresh redoes the setup's stream step
// for it with the setup's own functions, read from the calls in the same block: the entity's VFX slot, its
// VfxVariantStream, the stream's effect handle (loaded: state 4), the old effect's release and the new effect. It works
// only for a live entity whose client unit is still that entrance; anything else leaves the stock red.
//
// Entities may change only while D2R's registry is open: it closes it at the end of each frame step, before the jobs that
// read it start, and every UI-thread callback of the loader lands after that (its getter then asserts
// m_registryIsMutable). So the refresh runs right before the closing call (FrameClose): the step has just waited for the
// last jobs and opened the registry again, on this thread. It takes over the terrain wait there, not the closing call: the
// loot filter checks that call and the ones beside it, and turns its light beams off when one is changed (#3633).
//
// #3603: the host names the look, but this client decides about Archangel's Wake: Pick lets it through only for an opener
// core-rules answers for (WakeService::shown), and the same refresh turns a blue or red portal over when the proof comes
// later. With the patch off nothing here sees the setup's own read of object 59's byte, so StripWake clears a Wake from it
// as each 0x82 command lands.
#include "entrance_look.h"

#include "event_players.h"
#include "game_records.h"
#include "native_map.h"
#include "part_registry.h"
#include "pd2_engine.h"
#include "portal_state.h"

#include "log.h"
#include "sig.h"

#include <windows.h>

#include <D2RLPlugin/network.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/server_commands.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <utility>
#include <vector>

namespace entrance_look {
namespace {

using d2r::At;
namespace net = D2RL::Network;
constexpr int VariantByte = 0x1bb;  // object 59's look, from packet 0x82

std::mutex g_lock;
Looks g_looks;  // this client's: its host's records, on the host itself those of the local player's game
game_records::Records<Looks> g_hosts;  // host: each game's own
std::vector<uint64_t> g_guests;        // host: every guest that said hello, of any game; the local game's end keeps them

using pd2::portal::State, pd2::portal::Stat;

// The setup's own steps (see the block signature below)
using VfxSlotFn = uint64_t* (*)(void* registry, uint32_t entity) noexcept;
using StreamStorageFn = uint8_t* (*)(void* registry) noexcept;
using StreamIndexFn = uint64_t (*)(uint8_t* storage, uint32_t entity) noexcept;
using StreamAtFn = uint64_t* (*)(uint8_t* stream, uint64_t index) noexcept;
using ReleaseEffectFn = void (*)(uint64_t* slot) noexcept;
using CreateEffectFn = uint64_t (*)(uint64_t system, uint64_t* handle) noexcept;
using TerrainWaitFn = void (*)() noexcept;
using RegistryFn = void* (*)() noexcept;
struct Engine {
	VfxSlotFn slot;
	StreamStorageFn storage;
	StreamIndexFn index;
	StreamAtFn at;
	ReleaseEffectFn release;
	CreateEffectFn create;
	const uint64_t* system;
	TerrainWaitFn wait;
	RegistryFn registry;
} g_engine {};

const D2RL::PluginContext* g_context = nullptr;

// core-rules' answers about Archangel's Wake; without core-rules nobody has it.
template <class Ask> auto AskWake(Ask ask) noexcept -> bool {
	const D2RL::PluginCommunicationService* comms = nullptr;
	if (!g_context || g_context->QueryService(&comms) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasPluginCommunicationServiceField(comms, D2RL::PluginCommunicationServiceRequiredSize)) return false;
	D2RL::PluginCommunication::ServiceLease<pd2::portal::WakeService> wake;
	D2RL::PluginCommunication::Acquire(g_context, comms, "core-rules", pd2::portal::WakeServiceName, pd2::portal::WakeServiceVersion,
	                                   sizeof(pd2::portal::WakeService), &wake);
	return wake && wake->allowed && wake->shown && ask(*wake.Get());
}
auto WakeAllowed(d2r::Game* game, d2r::Unit* unit) noexcept -> bool {
	return AskWake([&](const auto& wake) { return wake.allowed(game, unit); });
}

// A name in a player's or a town portal's unit data (the server's player units keep theirs in the same place).
auto NameAt(const uint8_t* unit, int offset) noexcept -> Opener {
	const char* data = At<const char*>(unit, d2r::rva::UnitData);
	return data ? OpenerOf({data + offset, strnlen(data + offset, pd2::portal::NameSize)}) : Opener {};
}

Shown g_shown;  // under g_lock

// Whether this client may draw the Wake on that portal: it already has this game, or its opener's right is known now.
auto WakeShown(uint32_t unit, const Opener& opener) noexcept -> bool {
	{
		const std::lock_guard lock(g_lock);
		if (g_shown.Has({unit, opener})) return true;
	}
	if (!opener[0] || !AskWake([&](const auto& wake) { return wake.shown(opener.data()); })) return false;
	const std::lock_guard lock(g_lock);
	g_shown.Add({unit, opener});
	return true;
}
Lates g_lates;                // under g_lock
uint64_t g_refreshAfter = 0;  // the frame step's thread

auto Ready(std::initializer_list<const sigscan::Entry*> entries) noexcept -> bool {
	for (const auto* entry : entries)
		if (entry->state != sigscan::State::Ok) return false;
	return true;
}

auto Guests() noexcept -> std::vector<uint64_t> {
	const std::lock_guard lock(g_lock);
	return g_guests;
}

void Push(d2r::Game* game, const Looks& looks) noexcept {
	for (const auto peer : Guests())
		if (event_players::GameOf(peer) == game) event_players::Send(peer, Message, &looks, sizeof looks);
}

// Game thread: a new guest gets its own game's looks, none when its game cannot be told. Guests that left are forgotten.
void Welcome(const D2RL::PluginContext*, void* user) noexcept {
	const auto guest = reinterpret_cast<uint64_t>(user);
	for (const auto peer : Guests()) {
		if (peer == guest || !event_players::Left(peer)) continue;
		const std::lock_guard lock(g_lock);
		std::erase(g_guests, peer);
	}
	auto* game = event_players::GameOf(guest);
	if (!game) return;
	Looks own;
	{
		const std::lock_guard lock(g_lock);
		if (const auto* looks = g_hosts.Find(game)) own = *looks;
	}
	event_players::Send(guest, Message, &own, sizeof own);
}

// Remember a portal built without its look, for the refresh.
void Remember(uint32_t entity, uint32_t unit, int32_t level) noexcept {
	const std::lock_guard lock(g_lock);
	if (g_engine.create) g_lates.Add({entity, unit, level, GetTickCount64()});
}

// The relay's callee: the variant for this unit, -1 for the stock skip. `entity` is the setup's r12d, the argument of its
// own VFX slot call right after the site.
auto Pick(const uint8_t* unit, uint32_t entity) noexcept -> int32_t {
	const int32_t objectClass = At<int32_t>(unit, d2r::rva::UnitClassId);
	const auto id = At<uint32_t>(unit, d2r::rva::UnitIdField);
	if (objectClass == 59) {
		const int32_t asked = At<uint8_t>(unit, VariantByte);
		if (asked != Wake || WakeShown(id, NameAt(unit, pd2::portal::OwnerName))) return asked;
		Remember(entity, id, 0);
		return 0;  // blue
	}
	if (objectClass != 60) return -1;
	const uint8_t* data = At<uint8_t*>(unit, d2r::rva::UnitData);
	void* room = data ? d2r::Engine<void* (*)(const uint8_t*) noexcept>(d2r::sig::UnitRoom)(unit) : nullptr;
	if (!room) return -1;
	const int32_t where = d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room);
	const int32_t level = data[8];  // the destination byte SetPortalLevel writes
	int variant;
	Opener opener {};
	{
		const std::lock_guard lock(g_lock);
		variant = g_looks.Lookup(where, level, &opener);
	}
	if (variant == Wake && !WakeShown(id, opener)) variant = 0;
	if (variant) return variant;
	if (where == Harrogath && native_map::IsNativeMapLevel(level)) Remember(entity, id, level);
	return -1;
}

// The look a remembered portal should have by now; 0: none yet.
auto Due(const Late& late) noexcept -> int {
	Opener opener {};
	int variant = Wake;
	if (late.level) {
		const std::lock_guard lock(g_lock);
		variant = g_looks.Lookup(Harrogath, late.level, &opener);
	} else if (const auto* unit = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(late.unit, 2)) {
		if (At<int32_t>(unit, d2r::rva::UnitClassId) == 59) opener = NameAt(unit, pd2::portal::OwnerName);
	}
	return variant == Wake && !WakeShown(late.unit, opener) ? 0 : variant;
}

// The setup's stream step for a remembered entrance. True: done (applied, or no longer applicable); false: try again.
auto Apply(void* registry, const Late& late, int variant) noexcept -> bool {
	const Engine& e = g_engine;
	auto* r = static_cast<uint8_t*>(registry);
	// the entity is alive: the setup's own check of the registry's entity list (+0x30, +0x38)
	const uint64_t first = At<uint64_t>(r, 0x30), last = At<uint64_t>(r, 0x38);
	const uint64_t at = late.entity & 0xfffff;
	if (at >= (last - first) >> 2 || reinterpret_cast<const uint32_t*>(first)[at] != late.entity) return true;
	// and its client unit is still that portal
	const uint8_t* unit = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(late.unit, 2);
	const uint8_t* data = unit ? At<uint8_t*>(unit, d2r::rva::UnitData) : nullptr;
	if (!data || At<int32_t>(unit, d2r::rva::UnitClassId) != (late.level ? 60 : 59) || (late.level && data[8] != late.level)) return true;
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
	if (*slot && At<uint64_t>(reinterpret_cast<const uint8_t*>(*slot), 8) == handle) return true;
	uint64_t local = handle;
	InterlockedIncrement(reinterpret_cast<volatile LONG*>(handle + 0xc4));  // the setup's lock xadd before the hand-over
	uint64_t made = e.create(*e.system, &local);
	if (!made) return true;  // the blue or red one stays: never no portal at all
	if (*slot) e.release(slot);
	if (*slot) e.release(&made);  // as the setup: an effect that stays is left alone
	else *slot = made;
	return true;
}

// Works four times a second while a portal waits for its record, its opener's proof or its effect file. Every entry
// leaves by itself after Lates::MaxAge.
void Refresh(void* registry) noexcept {
	const uint64_t now = GetTickCount64();
	if (now < g_refreshAfter) return;
	g_refreshAfter = now + 250;
	std::array<Late, Capacity> waiting;
	{
		const std::lock_guard lock(g_lock);
		g_lates.Expire(now);
		if (g_lates.Empty()) return;
		waiting = g_lates.slots;
	}
	for (const Late& late : waiting) {  // outside the lock: Pick takes it on this thread
		const int variant = late.entity ? Due(late) : 0;
		if (!variant || !Apply(registry, late, variant)) continue;
		const std::lock_guard lock(g_lock);
		g_lates.Remove(late.entity);
	}
}

// In place of the frame step's terrain wait: after it only the closing call is left, so entities may still change here.
void WaitAndRefresh() noexcept {
	g_engine.wait();
	Refresh(g_engine.registry());
}

// The fallback without the setup patch: the setup reads object 59's byte itself, later in the frame than this handler
// writes it. An SDK observer runs right after the handler.
void OnPortal(const D2RL::PluginContext*, const net::ServerCommandEvent* event, void*) noexcept {
	if (!event || event->structSize < net::ServerCommandEventRequiredSize || !event->bytes || event->opcode != 0x82 || event->size < 0x4a) return;
	for (const int at : {0x42, 0x46}) {  // the portal and its other end; -1: none
		uint32_t id;
		std::memcpy(&id, event->bytes + at, sizeof(id));
		auto* unit = d2r::Engine<uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(id, 2);
		if (unit && At<int32_t>(unit, d2r::rva::UnitClassId) == 59 && At<uint8_t>(unit, VariantByte) == Wake) unit[VariantByte] = 0;
	}
}

void StripWake(const D2RL::PluginContext* context) noexcept {
	const D2RL::NetworkService* network = nullptr;
	const net::ServerCommandObserverRegistration portals {.structSize = net::ServerCommandObserverRegistrationSize,
	                                                      .opcodes = D2RL::ServerCommands::MakeOpcodeMask(0x82), .callback = OnPortal};
	net::ServerCommandObserverHandle handle {};
	if (d2r::sig::ClientFindUnit.state != sigscan::State::Ok || context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceObserveServerCommandsFieldEnd) ||
	    network->observeServerCommands(context, &portals, &handle) != net::Result::Success)
		plog::Warn("entrance look: Archangel's Wake cannot be checked on town portals");
}

constexpr size_t SiteOffset = 9, SiteSize = 18;
// Offsets from the block start (Head, then Tail past TailOffset) of the calls and the global the refresh reuses
constexpr size_t SlotCall = 0x21, StorageCall = 0x65, IndexCall = 0xb1, AtCall = 0xfa, ReleaseCall = 0x143,
                 SystemLoad = 0x150, CreateCall = 0x182;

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
// rcx and edx before use. r12d (entity) is callee-saved. r15d is the stock destination of the byte read.
void WriteRelay(uint8_t* at) noexcept {
	// mov rcx,rax; mov edx,r12d; sub rsp,0x28; mov rax,imm64
	static constexpr uint8_t Prologue[] = {0x48, 0x8b, 0xc8, 0x41, 0x8b, 0xd4, 0x48, 0x83, 0xec, 0x28, 0x48, 0xb8};
	static constexpr uint8_t Epilogue[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x28, 0x44, 0x8b, 0xf8, 0x83, 0xf8, 0xff, 0xc3};  // call rax; add rsp,0x28; mov r15d,eax; cmp eax,-1; ret
	const uint64_t entry = reinterpret_cast<uint64_t>(&Pick);
	std::memcpy(at, Prologue, sizeof(Prologue));
	std::memcpy(at + sizeof(Prologue), &entry, 8);
	std::memcpy(at + sizeof(Prologue) + 8, Epilogue, sizeof(Epilogue));
}

// The bytes at `at` (in the image) match `pattern`; false for a bad pattern or unreadable bytes.
auto Matches(uint64_t at, const char* pattern) noexcept -> bool {
	uint8_t bytes[sigscan::MaxPattern], actual[sigscan::MaxPattern];
	bool fixed[sigscan::MaxPattern];
	const int length = sigscan::Parse(pattern, bytes, fixed);
	if (length <= 0 || ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), actual, length, nullptr) == 0) {
		return false;
	}
	for (int i = 0; i < length; ++i) {
		if (fixed[i] && actual[i] != bytes[i]) return false;
	}
	return true;
}

// One reason per ScanUnique result, so the log tells a rejected pattern from changed or already patched bytes.
auto Count(int found) noexcept -> const char* {
	if (found < 0) return "pattern rejected or no image";
	if (found == 0) return "not found (bytes differ or already patched)";
	return "found more than once";
}

// The refresh's place: the frame step's terrain wait goes to WaitAndRefresh, through `relay` (written before the page turns
// executable). Pick remembers late portals only when this is on.
constexpr size_t WaitRelay = 0x40;
void WriteWaitRelay(uint8_t* at) noexcept {
	const uint64_t entry = reinterpret_cast<uint64_t>(&WaitAndRefresh);
	static constexpr uint8_t Load[] = {0x48, 0xb8}, Jump[] = {0xff, 0xe0};  // mov rax,imm64; jmp rax
	std::memcpy(at, Load, sizeof(Load));
	std::memcpy(at + 2, &entry, 8);
	std::memcpy(at + 10, Jump, sizeof(Jump));
}

auto PatchWait(const D2RL::PluginContext* context, Engine engine, const uint8_t* relay) noexcept -> bool {
	uint64_t match = 0;
	const int found = sigscan::ScanUnique(context->exeBase, FrameClose, 0, &match);
	if (found != 1) {
		plog::Warn("entrance look: the frame step's end %s (%d)", Count(found), found);
		return false;
	}
	const uint64_t site = match + WaitCall;
	const int64_t reach = reinterpret_cast<int64_t>(relay) - static_cast<int64_t>(context->exeBase + site + 5);
	const int32_t rel = static_cast<int32_t>(reach);
	uint8_t stock[5], patch[5] = {0xe8};
	std::memcpy(stock, reinterpret_cast<const void*>(context->exeBase + site), sizeof(stock));
	std::memcpy(patch + 1, &rel, sizeof(rel));
	engine.wait = reinterpret_cast<TerrainWaitFn>(CallTarget(context->exeBase + match, WaitCall));
	engine.registry = reinterpret_cast<RegistryFn>(CallTarget(context->exeBase + match, RegistryCall));
	g_engine = engine;  // before the patch: WaitAndRefresh calls it
	if (reach == rel && context->PatchBytes(site, stock, sizeof(stock), patch, sizeof(patch))) return true;
	g_engine = {};
	plog::Warn("entrance look: the frame step's end cannot be patched");
	return false;
}

auto Patch(const D2RL::PluginContext* context, char* report, size_t size) noexcept -> bool {
	uint64_t match = 0;
	const int heads = sigscan::ScanUnique(context->exeBase, Head, 0, &match);
	if (heads != 1) {
		std::snprintf(report, size, "off: HD portal look block %s (%d)", Count(heads), heads);
		return false;
	}
	if (!Matches(context->exeBase + match + TailOffset, Tail)) {
		std::snprintf(report, size, "off: HD portal look block tail differs at +0x%x", TailOffset);
		return false;
	}
	const uint64_t block = context->exeBase + match;
	int32_t systemRel = 0;
	std::memcpy(&systemRel, reinterpret_cast<const void*>(block + SystemLoad + 3), 4);
	Engine engine {
		reinterpret_cast<VfxSlotFn>(CallTarget(block, SlotCall)),
		reinterpret_cast<StreamStorageFn>(CallTarget(block, StorageCall)),
		reinterpret_cast<StreamIndexFn>(CallTarget(block, IndexCall)),
		reinterpret_cast<StreamAtFn>(CallTarget(block, AtCall)),
		reinterpret_cast<ReleaseEffectFn>(CallTarget(block, ReleaseCall)),
		reinterpret_cast<CreateEffectFn>(CallTarget(block, CreateCall)),
		reinterpret_cast<const uint64_t*>(block + SystemLoad + 7 + static_cast<int64_t>(systemRel)),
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
		return false;
	}
	uint8_t* relay = AllocateRelay(context->exeBase);
	if (!relay) {
		std::snprintf(report, size, "off: no relay page");
		return false;
	}
	WriteRelay(relay);
	WriteWaitRelay(relay + WaitRelay);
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
		return false;
	}
	g_context = context;
	const bool refresh = PatchWait(context, engine, relay + WaitRelay);
	std::snprintf(report, size, "on: map entrances show their opener's portal look%s", refresh ? "" : " (no late refresh)");
	return true;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	if (!Patch(context, report, size)) StripWake(context);
}

// UnitStateList and ListStatValue: the host reads the opener's look (Opening)
sigscan::Entry* const Uses[] = {&d2r::sig::UnitRoom, &d2r::sig::RoomLevelId, &d2r::sig::UnitStateList, &d2r::sig::ListStatValue,
                                &d2r::sig::ClientFindUnit};
parts::PartReg g_part(300, "entrancelook", Install, Uses);

}  // namespace

void Opening(d2r::Game* game, void* player, int32_t level) noexcept {
	int variant = 0;
	if (player && Ready({&d2r::sig::UnitStateList, &d2r::sig::ListStatValue})) {
		auto* unit = static_cast<d2r::Unit*>(player);
		void* list = d2r::Engine<void* (*)(d2r::Unit*, int) noexcept>(d2r::sig::UnitStateList)(unit, State);
		const int stat = list ? d2r::Engine<int (*)(uint32_t, void*, int, int) noexcept>(d2r::sig::ListStatValue)(
		                            d2r::DataFlag(game), list, Stat, 0) : 0;
		variant = OpeningVariant(list != nullptr, stat, stat == Wake && WakeAllowed(game, unit));
	}
	Looks copy;
	const bool local = event_players::LocalGame() == game;
	{
		const std::lock_guard lock(g_lock);
		auto& looks = g_hosts.Of(game);
		looks.Record(level, variant, variant ? NameAt(static_cast<const uint8_t*>(player), pd2::portal::PlayerName) : Opener {});
		copy = looks;
		if (local) g_looks = looks;
	}
	Push(game, copy);
}

void Failed(d2r::Game* game, int32_t level) noexcept {
	Looks copy;
	const bool local = event_players::LocalGame() == game;
	{
		const std::lock_guard lock(g_lock);
		auto& looks = g_hosts.Of(game);
		looks.Forget(level);
		copy = looks;
		if (local) g_looks = looks;
	}
	Push(game, copy);
}

void Joined(uint64_t peer) noexcept {
	{
		const std::lock_guard lock(g_lock);
		if (std::find(g_guests.begin(), g_guests.end(), peer) == g_guests.end()) g_guests.push_back(peer);
	}
	event_players::OnGameThread(Welcome, reinterpret_cast<void*>(peer));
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
	g_lates = {};
	g_shown = {};
}

}  // namespace entrance_look
