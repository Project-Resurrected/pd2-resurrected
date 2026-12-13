#pragma once

#include <D2RLPlugin/inventory.h>

namespace altar {

// Game thread only. Read the transaction owner's cursor, including for a resolved peer.
inline auto CursorEmpty(const D2RL::PluginContext* context, const D2RL::InventoryService& inventory,
                        D2RL::PlayerHandle player) noexcept -> bool {
	D2RL::ItemHandle held = D2RL::InvalidItemHandle;
	return inventory.getCursorItem && inventory.getCursorItem(context, player, &held) == D2RL::Inventory::Result::NotFound &&
	       held == D2RL::InvalidItemHandle;
}

}  // namespace altar
