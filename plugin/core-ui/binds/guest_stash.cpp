// #2130. The SDK cannot queue a transaction on a joined client's game thread.
// Follow the stash branch of InventoryLeftClick (93847/95032 0x2c7540) without
// changing modifier state or running any of its other actions.
#include "guest_stash.h"
#include "sig.h"

#include <cstring>

namespace guest_stash {
namespace {
using Bytes = const uint8_t*;
Bytes Find(uint64_t base, const char* signature) noexcept {
	uint64_t rva = 0;
	return sigscan::ScanUnique(base, signature, 0, &rva) == 1 ? reinterpret_cast<Bytes>(base + rva) : nullptr;
}

template<class Fn>
Fn Call(Bytes site) noexcept {
	int32_t displacement;
	std::memcpy(&displacement, site + 1, sizeof displacement);
	return reinterpret_cast<Fn>(site + 5 + displacement);
}

struct Native {
	Check enabled, sharedOwner, withdraw, special, deposit;
	void* (*owner)(void*);
	uint32_t (*playerId)();
	void* (*player)(uint32_t);
	void* (*inventory)(void*, const char*, int);
	void* (*cursor)(void*);
	int (*mode)();
	int (*blocked)(void*);
	uint8_t (*canInteract)();
	uint8_t (*otherTarget)(uint32_t*);
	Move move;
} grid {};
}  // namespace

bool Resolve(uint64_t base) noexcept {
	// Offsets below select E8 instructions within unique caller blocks.
	const auto start = Find(base, "48 8b f1 48 89 54 24 70 e8 ?? ?? ?? ?? 84 c0 0f 84 ?? ?? ?? ?? 48 89 9c 24 e0 03 00 00");
	const auto owners = Find(base, "e8 ?? ?? ?? ?? 4c 8b e0 e8 ?? ?? ?? ?? 8b c8 e8 ?? ?? ?? ?? 48 8b c8 48 8d 15 ?? ?? ?? ?? 41 b8 82 01 00 00 e8 ?? ?? ?? ?? 48 8b c8 48 8b f8 e8 ?? ?? ?? ?? 48 8b d8 e8 ?? ?? ?? ?? 8b c8 e8 ?? ?? ?? ?? 4c 3b e0 0f 94 44 24 61 74 11 49 8b cc e8 ?? ?? ?? ?? 84 c0 75 05");
	const auto mode = Find(base, "4c 89 bc 24 90 03 00 00 e8 ?? ?? ?? ?? 83 f8 05 0f 85 ?? ?? ?? ?? e8 ?? ?? ?? ?? 48 8b 0e");
	const auto checks = Find(base, "49 8b ce e8 ?? ?? ?? ?? 85 c0 0f 85 ?? ?? ?? ?? e8 ?? ?? ?? ?? 84 c0 0f 84 ?? ?? ?? ?? b9 11 00 00 00 e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 48 8d 4c 24 68 e8 ?? ?? ?? ?? 84 c0");
	const auto take = Find(base, "80 f9 03 49 8b ce 0f 84 ?? ?? ?? ?? e8 ?? ?? ?? ?? 84 c0 0f 85 ?? ?? ?? ?? 49 8b ce e8 ?? ?? ?? ?? 84 c0 74 b2");
	const auto put = Find(base, "49 8b ce e8 ?? ?? ?? ?? 84 c0 0f 84 ?? ?? ?? ?? 48 8b 06 48 8d 54 24 70 41 b0 04 48 8b ce ff 90 d8 00 00 00");
	const auto action = Find(base, "48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 40 48 8b 01 41 0f b6 f0 ff 90 c8 00 00 00 48 8b d8 48 85 c0 74 2a");
	if (!start || !owners || !mode || !checks || !take || !put || !action) return false;
	grid.enabled = Call<Check>(start + 8);
	grid.owner = Call<decltype(grid.owner)>(owners);
	grid.playerId = Call<decltype(grid.playerId)>(owners + 8);
	grid.player = Call<decltype(grid.player)>(owners + 15);
	grid.inventory = Call<decltype(grid.inventory)>(owners + 36);
	grid.cursor = Call<decltype(grid.cursor)>(owners + 47);
	grid.sharedOwner = Call<Check>(owners + 80);
	grid.mode = Call<decltype(grid.mode)>(mode + 8);
	grid.blocked = Call<decltype(grid.blocked)>(checks + 3);
	grid.canInteract = Call<decltype(grid.canInteract)>(checks + 16);
	grid.otherTarget = Call<decltype(grid.otherTarget)>(checks + 52);
	grid.withdraw = Call<Check>(take + 12);
	grid.special = Call<Check>(take + 28);
	grid.deposit = Call<Check>(put + 3);
	grid.move = reinterpret_cast<Move>(action);
	return true;
}

void TryMove(void* widget, uint64_t cell, void* item, Container source) noexcept {
	const auto table = *static_cast<void***>(widget);
	if (!grid.move || reinterpret_cast<Move>(table[0xd8 / sizeof(void*)]) != grid.move || !grid.enabled(widget)) return;
	void* owner = grid.owner(widget);
	void* player = grid.player(grid.playerId());
	if (!owner || !player || (owner != player && !grid.sharedOwner(owner)) || grid.mode() == 5) return;
	void* inventory = grid.inventory(player, "guest_stash.cpp", __LINE__);
	if (!inventory || grid.cursor(inventory)) return;
	using ItemAt = void* (*)(void*, uint64_t*);
	uint32_t target = 0;
	if (reinterpret_cast<ItemAt>(table[0xc8 / sizeof(void*)])(widget, &cell) != item ||
	    grid.blocked(item) || !grid.canInteract() || grid.otherTarget(&target)) return;
	Dispatch(source, widget, cell, item, grid.withdraw, grid.special, grid.deposit, grid.move);
}
}  // namespace guest_stash
