// core-rules: whether an SDK player is this very unit of this game (#4166, #4168). Unit and item ids start again in each
// game, so equal ids can be another game's player. The native item behind an SDK handle cannot.
#pragma once

#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>

namespace d2r {

// Game thread: whether the local player plays in this game. Its connection is client 0.
inline auto HasLocal(Game* game) noexcept -> bool {
	for (auto* client = At<uint8_t*>(game, rva::GameClients); client != nullptr; client = At<uint8_t*>(client, rva::ClientNext)) {
		if (At<uint32_t>(client, 0) == 0) {
			return true;
		}
	}
	return false;
}

// Game thread: the SDK's item is this native unit
inline auto IsItem(const D2RL::PluginContext* context, const D2RL::ItemService* items, D2RL::ItemHandle item, const Unit* unit) noexcept
	-> bool {
	struct Same {
		const void* unit;
		bool yes;
	} same {unit, false};
	return unit != nullptr &&
	       items->editNativeItem(context, item, [](const D2RL::PluginContext*, void* native, void* user) noexcept {
		       auto& s = *static_cast<Same*>(user);
		       s.yes = native == s.unit;
	       }, &same) == D2RL::Items::Result::Success && same.yes;
}

// Game thread: one item that the SDK's player wears, carries or has in the Cube is in this unit's inventory. False without
// any item: nothing proves it.
inline auto IsPlayer(const D2RL::PluginContext* context, const D2RL::InventoryService* inventory, const D2RL::ItemService* items,
                     D2RL::PlayerHandle player, Game* game, Unit* unit) noexcept -> bool {
	using C = D2RL::Items::ItemContainer;
	using D2RL::Items::ContainerBit;
	if (game == nullptr || unit == nullptr || player == D2RL::InvalidPlayerHandle || sig::FindUnit.state != sigscan::State::Ok ||
	    sig::UnitInventory.state != sigscan::State::Ok) return false;
	for (const auto containers : {ContainerBit(C::Inventory) | ContainerBit(C::Equipment), ContainerBit(C::Cube)}) {
		D2RL::Items::ItemInfo first {.structSize = D2RL::Items::ItemInfoSize, .handle = D2RL::InvalidItemHandle};
		const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize, .containerMask = containers};
		const auto read = inventory->forEachInventoryItem(context, player, &filter,
			[](const D2RL::PluginContext*, const D2RL::Items::ItemInfo* info, void* user) noexcept {
				*static_cast<D2RL::Items::ItemInfo*>(user) = *info;
				return D2RL::Inventory::IterationAction::Stop;
			}, &first);
		if (read != D2RL::Inventory::Result::Success) return false;
		if (first.handle == D2RL::InvalidItemHandle) continue;
		Unit* item = Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(sig::FindUnit)(game, 4, first.runtimeId);
		const auto* data = item != nullptr ? At<const uint8_t*>(item, rva::UnitData) : nullptr;
		return data != nullptr &&
		       At<void*>(data, 0xa0) ==  // the inventory that holds it, as altar_panel.cpp
		           Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(sig::UnitInventory)(unit, __FILE__, __LINE__) &&
		       IsItem(context, items, first.handle, item);
	}
	return false;
}

}  // namespace d2r
