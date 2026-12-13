// #2191. Recreate only plain stock items in the same cells. The SDK has
// no atomic credit to a retained handle, and edit + destroy can fail twice.
#pragma once
#include "stock_take.h"
#include "stash_home.h"

namespace inventory_lock::stock {
namespace it = D2RL::Items;
namespace inv = D2RL::Inventory;
using Info = it::ItemInfo;
constexpr inv::ItemFilter Backpack {.structSize = inv::ItemFilterSize,
	.containerMask = it::ContainerBit(it::ItemContainer::Inventory)};

struct Inventory {
	Bag bag;
	Info* info = nullptr;
	bool valid = true;
	static auto Collect(const D2RL::PluginContext*, const Info* item, void* data) noexcept -> inv::IterationAction {
		auto& out = *static_cast<Inventory*>(data);
		if (!item || item->container != it::ItemContainer::Inventory ||
		    !out.bag.Add({item->runtimeId, item->classId, item->x, item->y, item->quantity})) {
			out.valid = false;
			return inv::IterationAction::Stop;
		}
		if (out.info) out.info[out.bag.n - 1] = *item;
		return inv::IterationAction::Continue;
	}
	bool Read(const D2RL::PluginContext* ctx, const D2RL::InventoryService* service, D2RL::PlayerHandle player) noexcept {
		D2RL::ItemHandle cursor {};
		return service->getCursorItem(ctx, player, &cursor) == inv::Result::NotFound &&
		       service->forEachInventoryItem(ctx, player, &Backpack, Collect, this) == inv::Result::Success && valid;
	}
};

constexpr bool Plain(const Info& e) noexcept {
	if (!e.code || e.quality != it::Quality::Normal || e.socketedItemCount || e.socketCount || e.maximumDurability ||
	    (e.stateFlags & ~it::ItemStateIdentified) || !e.itemLevel ||
	    pd2::affinity::HomeOf(e.code).category != pd2::affinity::Category::None) return false;
	for (unsigned i = 0; i < 3; ++i) if (e.prefixIds[i] || e.suffixIds[i]) return false;
	return true;
}

inline bool Exchange(const D2RL::PluginContext* ctx, const D2RL::ItemService* items,
                     const D2RL::InventoryService* service, D2RL::PlayerHandle player, const Bag& old,
                     const Bag& now, uint32_t cls, bool locked, int firstLocked) noexcept {
	Plan plan;
	if (!plan.Build(old, now, cls, locked, firstLocked)) return false;
	std::array<Info, 80> info {};
	Inventory current {.info = info.data()};
	if (!current.Read(ctx, service, player) || current.bag.n != now.n) return false;
	std::array<it::TransactionInput, it::MaxTransactionInputs> inputs {};
	std::array<it::ItemCreateSpec, it::MaxTransactionOutputs> outputs {};
	std::array<D2RL::ItemHandle, it::MaxTransactionOutputs> made {};
	uint32_t n = 0, m = 0, code = 0;
	for (uint32_t i = 0; i < now.n; ++i) {
		const auto& e = now.cells[i];
		const auto* copy = current.bag.Find(e.id);
		if (!copy || copy->cls != e.cls || copy->x != e.x || copy->y != e.y) return false;
		if (plan.final[i] == e.quantity) continue;
		const auto& item = info[copy - current.bag.cells.data()];
		it::ItemDetails details {.structSize = it::ItemDetailsSize};
		if (!Plain(item) || (code && code != item.code) || item.quantity != e.quantity ||
		    items->getItemDetails(ctx, item.handle, &details, nullptr, 0) != it::Result::Success ||
		    details.flags || details.statCount) return false;
		code = item.code;
		inputs[n++] = {item.handle, static_cast<uint32_t>(e.quantity), it::SocketedItemPolicy::RejectIfNotEmpty};
		if (!plan.final[i]) continue;
		outputs[m++] = {.structSize = it::ItemCreateSpecSize, .code = code, .quality = item.quality,
		    .qualityRecordId = it::RandomQualityRecord, .itemLevel = item.itemLevel,
		    .seedMode = it::SeedMode::Deterministic, .generationSeed = item.generationSeed, .itemSeed = item.itemSeed,
		    .quantity = static_cast<uint32_t>(plan.final[i]), .durability = it::DefaultValue, .stateFlags = item.stateFlags,
		    .destination = {.structSize = it::ItemDestinationSize, .container = it::ItemContainer::Inventory,
		        .placement = it::Placement::Exact, .x = static_cast<uint32_t>(e.x), .y = static_cast<uint32_t>(e.y)}};
	}
	if (n != plan.inputs || m != plan.outputs) return false;
	const it::Transaction tx {.structSize = it::TransactionSize, .player = player, .inputCount = n, .outputCount = m,
	    .inputs = inputs.data(), .outputs = outputs.data(), .outputItems = made.data(), .outputCapacity = m};
	it::TransactionResult result {.structSize = it::TransactionResultSize};
	return items->executeTransaction(ctx, &tx, &result) == it::Result::Success;
}
}
