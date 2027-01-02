// core-events, core-ui: which live game an SDK player is in (#2141). The SDK resolves a guest to its player handle but
// not to its game, and unit ids start again in each game.
#pragma once

#include "host_game.h"

#include <D2RLPlugin/inventory.h>

namespace d2r {

struct CarriedItems {
	Game* game;
	void* inventory;
	bool same;
};

// Goes on while the item is in that inventory of that game, with the same id and class
inline auto CheckCarried(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* info, void* user) noexcept
	-> D2RL::Inventory::IterationAction {
	auto& carried = *static_cast<CarriedItems*>(user);
	Unit* item = Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(sig::FindUnit)(carried.game, 4, info->runtimeId);
	const auto* data = item != nullptr ? At<const uint8_t*>(item, rva::UnitData) : nullptr;
	carried.same = data != nullptr && At<void*>(data, 0xa0) == carried.inventory &&  // the inventory that holds it, as altar_panel.cpp
	               At<uint32_t>(item, rva::UnitClassId) == info->classId;
	return carried.same ? D2RL::Inventory::IterationAction::Continue : D2RL::Inventory::IterationAction::Stop;
}

// True when everything the handle's player wears and carries is this unit's, in this game
inline auto Carries(const D2RL::PluginContext* context, const D2RL::InventoryService* service, D2RL::PlayerHandle player, Game* game,
                    Unit* unit) noexcept -> bool {
	using C = D2RL::Items::ItemContainer;
	if (service == nullptr || sig::FindUnit.state != sigscan::State::Ok || sig::UnitInventory.state != sigscan::State::Ok) return false;
	const D2RL::Inventory::ItemFilter filter {
		.structSize = D2RL::Inventory::ItemFilterSize,
		.containerMask = D2RL::Items::ContainerBit(C::Inventory) | D2RL::Items::ContainerBit(C::Equipment)};
	CarriedItems carried {
		game, Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(sig::UnitInventory)(unit, __FILE__, __LINE__), true};
	return service->forEachInventoryItem(context, player, &filter, CheckCarried, &carried) == D2RL::Inventory::Result::Success &&
	       carried.same;
}

// Game thread. With one live game: that one, whoever asks. With more: the one where a player unit passes `fits` and
// carries the handle's items (no handle: `fits` alone decides); null when no game does, or more than one.
template <class Fits>
auto PlayerGame(const D2RL::PluginContext* context, const D2RL::InventoryService* service, D2RL::PlayerHandle player, Fits fits) noexcept
	-> Game* {
	const auto first = FindHostGame();
	Game* found = nullptr;
	bool several = false;
	for (uint16_t id = 1; first.game != nullptr && id <= 0x400; ++id) {
		if (id != first.id && HostGameById(id).game != nullptr) {
			several = true;
			break;
		}
	}
	if (!several) return first.game;
	if (sig::ClientUnit.state != sigscan::State::Ok) return nullptr;
	for (uint16_t id = 1; id <= 0x400; ++id) {
		Game* game = HostGameById(id).game;
		if (game == nullptr) continue;
		for (auto* client = At<uint8_t*>(game, rva::GameClients); client != nullptr; client = At<uint8_t*>(client, rva::ClientNext)) {
			Unit* unit = Engine<Unit* (*)(void*, int32_t) noexcept>(sig::ClientUnit)(client, 0);
			if (unit == nullptr || !fits(unit) ||
			    (player != D2RL::InvalidPlayerHandle && !Carries(context, service, player, game, unit))) continue;
			if (found != nullptr) return nullptr;
			found = game;
			break;
		}
	}
	return found;
}

}  // namespace d2r
