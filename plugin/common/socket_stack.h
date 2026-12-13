// A stack split in two around a native move that would take it whole (#2119, #2616, #3239), using the SDK types so
// tests/socket_stack_check.cpp builds it on the host.
//
// A stash tab takes only what fits, and a stash deposit that stops short loses its detached source, so the stash hook
// refuses before anything is consumed and a later game update splits the stack (SplitOff): one exchange makes the rest in the
// inventory and cuts the source to what the next click may move.
//
// A socket click on a held stack is refused the same way, but before D2R's insert: D2R's socket click handler asserts on
// a 0 from the insert (BC_ASSERT(added), PlrMsg.cpp:5589), and D2RLoader 1.4.x ends the game on that assert. The
// handler first classifies the request and only goes on for SocketAccepted; any other result logs and returns before the
// cursor source is detached. So a held stack is classified as refused (RefusesHeldStack), a later game update splits it
// to one on the cursor (SplitOff, keep 1), and the next click inserts that one through D2R's own path.
#pragma once

#include <D2RLPlugin/item.h>
#include <cstdint>

namespace pd2::socketstack {

// The socket request classifier's results: SocketAccepted lets the handler detach the cursor source and insert it;
// SocketRefused is the classifier's own refusal (it returns 0 to 4).
constexpr int32_t SocketAccepted = 3;
constexpr int32_t SocketRefused = 0;

// Whether an accepted socket click is refused so a later game update can split the held stack first. Only a stack held
// on the cursor: a single takes D2R's path unchanged, as does a click the classifier already refused.
constexpr auto RefusesHeldStack(int32_t classified, bool onCursor, int32_t quantity) noexcept -> bool {
	return classified == SocketAccepted && onCursor && quantity > 1;
}

// PluginSDK item.h, TransactionInput and Transaction (#3262): a partial debit updates the source in place. The loader
// commits the entire exchange or rolls back staged outputs and leaves inputs unchanged. Never fall back to separate
// create/edit/destroy calls: if both edit and destroy fail, the player can keep the remainder on every retry.
template <typename Exchange>
auto SplitOff(D2RL::PlayerHandle player, const D2RL::Items::ItemInfo& source, int32_t keep, Exchange exchange) noexcept -> D2RL::Items::Result {
	namespace items = D2RL::Items;
	if (keep < 1 || source.quantity <= keep) {
		return items::Result::InvalidArgument;
	}
	const auto left = static_cast<uint32_t>(source.quantity - keep);
	const items::TransactionInput input {.item = source.handle, .quantity = left, .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty};
	const items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize,
	                                  .code = source.code,
	                                  .quality = items::Quality::Normal,
	                                  .qualityRecordId = items::RandomQualityRecord,
	                                  .itemLevel = source.itemLevel > 0 ? source.itemLevel : 1,
	                                  .seedMode = items::SeedMode::Random,
	                                  .quantity = left,
	                                  .durability = items::DefaultValue,
	                                  .stateFlags = items::ItemStateIdentified,
	                                  .destination = {.structSize = items::ItemDestinationSize,
	                                                  .container = items::ItemContainer::Inventory,
	                                                  .placement = items::Placement::Automatic}};
	D2RL::ItemHandle rest = D2RL::InvalidItemHandle;
	const items::Transaction transaction {.structSize = items::TransactionSize, .player = player, .inputCount = 1, .outputCount = 1,
	                                      .inputs = &input, .outputs = &spec, .outputItems = &rest, .outputCapacity = 1};
	return exchange(transaction);
}

// After a refused click the client still has a pending cursor item. The exchange debits it on the server but
// does not clear that pending state (#3262). As in core-ui's ResendCursor, edit the item to its own count to
// publish it again. This is after commit: a failed refresh must never undo or repeat the exchange.
template <typename Service>
auto RefreshCursor(const D2RL::PluginContext* context, const Service& service, D2RL::PlayerHandle player,
                   const D2RL::Items::ItemInfo& source, int32_t keep) noexcept -> D2RL::Items::Result {
	namespace items = D2RL::Items;
	items::ItemInfo current {.structSize = items::ItemInfoSize};
	const auto status = service.getItemInfo(context, source.handle, &current);
	if (status != items::Result::Success) {
		return status;
	}
	if (current.runtimeId != source.runtimeId || current.container != items::ItemContainer::Cursor || current.quantity != keep) {
		return items::Result::Conflict;
	}
	const items::ItemEdit same {.structSize = items::ItemEditSize,
	                            .fields = items::EditFieldBit(items::EditField::Quantity),
	                            .quantity = static_cast<uint32_t>(current.quantity)};
	return service.editItem(context, player, source.handle, &same);
}

}  // namespace pd2::socketstack
