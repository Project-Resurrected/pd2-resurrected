#pragma once

#include <D2RLPlugin/inventory.h>

namespace pd2::guesteth {

// UI callbacks can outlive GameLeft. Never carry a player, item or count between updates.
struct Session {
	uintptr_t generation = 0;
	uint64_t nextRead = 0;
	bool guest = false;

	void Reset(bool remote) noexcept {
		++generation;
		nextRead = 0;
		guest = remote;
	}

	bool Active(uintptr_t ticket) const noexcept { return guest && generation == ticket; }

	bool Due(uint64_t now) noexcept {
		if (now < nextRead) return false;
		nextRead = now + 100;
		return true;
	}
};

namespace inv = D2RL::Inventory;
namespace items = D2RL::Items;

inline inv::IterationAction Count(const D2RL::PluginContext*, const items::ItemInfo* item, void* data) noexcept {
	// Same active slots as WornEthereal. Locations 11 and 12 are the inactive weapon set.
	if (item->container == items::ItemContainer::Equipment && item->bodyLocation >= 1 && item->bodyLocation <= 10 &&
	    (item->stateFlags & items::ItemStateEthereal) != 0) {
		++*static_cast<int32_t*>(data);
	}
	return inv::IterationAction::Continue;
}

inline int32_t Read(const D2RL::PluginContext* context, const D2RL::InventoryService& inventory) noexcept {
	D2RL::PlayerHandle player {};
	if (inventory.getLocalPlayer(context, &player) != inv::Result::Success) return -1;
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize,
	                              .containerMask = items::ContainerBit(items::ItemContainer::Equipment)};
	int32_t count = 0;
	return inventory.forEachInventoryItem(context, player, &filter, Count, &count) == inv::Result::Success ? count : -1;
}

}  // namespace pd2::guesteth
