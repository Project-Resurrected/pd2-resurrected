// #2191. Only the sender's original cell is involved. The host's shown base,
// local inventory watch and hand-take marker do not describe this player.
#include "shared.h"

namespace stash_affinity {

namespace detail {

auto SplitHeld(D2RL::PlayerHandle player, const items::ItemInfo& item, int32_t had, bool& sums) noexcept -> items::Result {
	items::Result split = items::Result::Conflict;
	const items::SplitStackRequest request1 {.structSize = items::SplitStackRequestSize, .player = player,
	                                         .sourceItem = item.handle, .quantity = 1};
	items::SplitStackResult result {.structSize = items::SplitStackResultSize};
	// splitStack refuses a source past its maxstack (Unavailable, Slot5): split 1 off a stack of 2, then set both counts.
	// The source's rest is past 50 and only the native write sets it: without SetUnitStat nothing is touched. Every
	// failure puts the counts back from what is read, never assumed, and keeps the source in the inventory.
	D2RL::ItemHandle piece = D2RL::InvalidItemHandle;
	if (d2r::sig::SetUnitStat.rva == 0 || had <= aff::WithdrawMax) {
		split = items::Result::Unsupported;
	} else if ((split = SetQuantity(player, item.handle, 2)) != items::Result::Success) {
		if (SetQuantity(player, item.handle, had) != items::Result::Success) {
			plog::Warn("affinity: %08x x%d: set to 2 failed and the count could not be put back", item.code, had);
		}
	} else if ((split = g_items->splitStack(g_context, &request1, &result)) != items::Result::Success) {
		if (SetQuantity(player, item.handle, had) != items::Result::Success) {
			plog::Warn("affinity: %08x x%d: split failed and the count could not be put back", item.code, had);
		}
	} else {
		piece = result.cursorItem;  // source 1, piece 1
		if ((split = SetQuantity(player, item.handle, had - aff::WithdrawMax)) != items::Result::Success) {
			if (SetQuantity(player, item.handle, had - 1) != items::Result::Success) {
				plog::Warn("affinity: %08x x%d: source write failed, piece 1, source %d", item.code, had, Quantity(item.handle));
			}
		} else if ((split = SetQuantity(player, piece, aff::WithdrawMax)) != items::Result::Success) {
			int32_t got = Quantity(piece);  // 0: unreadable
			if (got <= 0) {
				const items::ItemEdit one {.structSize = items::ItemEditSize,
				                           .fields = items::EditFieldBit(items::EditField::Quantity), .quantity = 1};
				got = g_items->editItem(g_context, player, piece, &one) == items::Result::Success ? Quantity(piece) : 0;
			}
			if (got <= 0 || SetQuantity(player, item.handle, had - got) != items::Result::Success) {
				plog::Warn("affinity: %08x x%d: piece write failed, piece %d, source %d", item.code, had, got, Quantity(item.handle));
			}
		}
	}
	// self-check, read back: the two items hold what the stack had
	const int32_t source = Quantity(item.handle), cut = piece != D2RL::InvalidItemHandle ? Quantity(piece) : 0;
	sums = source + cut == had;
	if (!sums) {
		plog::Error("affinity: %08x withdrawal does not add up: had %d, source %d + piece %d", item.code, had, source, cut);
		split = split == items::Result::Success ? items::Result::Conflict : split;
	}
	return split;
}

auto CutToStorage(D2RL::PlayerHandle player, const items::ItemInfo& item, int32_t had, int32_t take,
                  C destination) noexcept -> items::Result {
	if (g_items == nullptr || take < 1 || take >= had) {
		return items::Result::Unavailable;
	}
	const items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize,
	                                  .code = item.code,
	                                  .quality = items::Quality::Normal,
	                                  .qualityRecordId = items::RandomQualityRecord,
	                                  .itemLevel = item.itemLevel,
	                                  .seedMode = items::SeedMode::Random,
	                                  .quantity = static_cast<uint32_t>(take),
	                                  .durability = items::DefaultValue,
	                                  .stateFlags = item.stateFlags,
	                                  .destination = {.structSize = items::ItemDestinationSize, .container = destination,
	                                                  .placement = items::Placement::Automatic}};
	D2RL::ItemHandle made = D2RL::InvalidItemHandle;
	if (const items::Result created = g_items->createItem(g_context, player, &spec, &made); created != items::Result::Success) {
		return created;  // nothing changed (full destination)
	}
	if (Quantity(made) == take && SetQuantity(player, item.handle, had - take) == items::Result::Success &&
	    Quantity(item.handle) == had - take) {
		// publish the cut count: a native write reaches the client on the item's next move (#1763)
		const auto sent = Move(player, item.handle, {.structSize = items::ItemDestinationSize, .container = item.container,
		                       .placement = items::Placement::Exact, .x = static_cast<uint32_t>(item.x),
		                       .y = static_cast<uint32_t>(item.y), .sharedStashPage = item.sharedStashPage});
		// A guest must receive the new count. A failed publish falls through to rollback.
		if (destination == C::Cube || sent == items::Result::Success) return items::Result::Success;
	}
	// Put back without making or losing items, as QuickWithdraw's undo: the source first, then the new stack goes
	const bool source = Quantity(item.handle) == had ||
	                    (SetQuantity(player, item.handle, had) == items::Result::Success && Quantity(item.handle) == had);
	if (source && g_items->destroyItem(g_context, player, made, items::SocketedItemPolicy::RejectIfNotEmpty) == items::Result::Success) {
		return items::Result::Conflict;
	}
	const int32_t kept = Quantity(made);
	if (source && kept > 0 && SetQuantity(player, item.handle, had - kept) == items::Result::Success) {
		plog::Warn("stash take: %08x x%d: the new stack could not be removed; the source holds %d, destination %d", item.code, had, had - kept, kept);
	} else {
		plog::Error("stash take: %08x x%d: could not be undone (source %d, destination %d)", item.code, had, Quantity(item.handle), kept);
	}
	return items::Result::Conflict;
}

void PublishHeld(D2RL::PlayerHandle player) noexcept {
	D2RL::ItemHandle held = D2RL::InvalidItemHandle;
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (g_inventory->getCursorItem(g_context, player, &held) == D2RL::Inventory::Result::Success &&
	    g_items->getItemInfo(g_context, held, &info) == items::Result::Success) {
		ResendCursor(player, info.runtimeId);
	}
}

auto GuestSource(D2RL::PlayerHandle player, const GuestWithdrawal& take) noexcept -> items::ItemInfo {
	Find found {.id = take.id};
	if (g_inventory->forEachInventoryItem(g_context, player, &StashOnly, FindStored, &found) != D2RL::Inventory::Result::Success)
		return {};
	const auto& item = found.info;
	if (item.handle == D2RL::InvalidItemHandle || item.runtimeId != take.id || item.code != take.code ||
	    item.container != C::SharedStash || item.sharedStashPage != take.page || !InCell(item.x, item.y)) return {};
	return item;
}

auto OriginalCell(const items::ItemInfo& item) noexcept -> items::ItemDestination {
	return {.structSize = items::ItemDestinationSize, .container = C::SharedStash, .placement = items::Placement::Exact,
	        .x = static_cast<uint32_t>(item.x), .y = static_cast<uint32_t>(item.y), .sharedStashPage = item.sharedStashPage};
}

}  // namespace detail

void RefreshGuest(D2RL::PlayerHandle player, const GuestWithdrawal& take) noexcept {
	if (!g_inventory || !g_items || player == D2RL::InvalidPlayerHandle) return;
	const auto item = GuestSource(player, take);
	if (item.handle != D2RL::InvalidItemHandle) Move(player, item.handle, OriginalCell(item));
	// The shared-page move changes what the client draws on the cursor. Refresh
	// the sender's real held item last, never an arbitrary ID from the packet.
	PublishHeld(player);
}

void WithdrawGuest(D2RL::PlayerHandle player, const GuestWithdrawal& take) noexcept {
	if (!g_inventory || !g_items || player == D2RL::InvalidPlayerHandle) return;
	const auto item = GuestSource(player, take);
	if (item.handle == D2RL::InvalidItemHandle) {
		PublishHeld(player);
		return;
	}

	auto home = OriginalCell(item);
	bool borrowed = false;
	const auto had = Quantity(item.handle);
	D2RL::ItemHandle held = D2RL::InvalidItemHandle;
	const auto cursor = g_inventory->getCursorItem(g_context, player, &held);
	if (had == take.count && had > aff::WithdrawMax && had <= aff::StackCap(item.code) && aff::Stacks(item.code) &&
	    aff::HomeOf(item.code).page == take.page && item.quality == items::Quality::Normal &&
	    cursor == D2RL::Inventory::Result::NotFound) {
		if (!take.hand) {
			// Create only the capped output. A full bag leaves the original untouched.
			if (CutToStorage(player, item, had, aff::WithdrawMax, C::Inventory) == items::Result::Success) return;
		} else if (Move(player, item.handle, {.structSize = items::ItemDestinationSize, .container = C::Inventory,
		                                    .placement = items::Placement::Automatic}) == items::Result::Success) {
			// splitStack cannot split in shared storage. Borrow one bag cell,
			// then return the original even when the split fails.
			borrowed = true;
			bool sums = false;
			SplitHeld(player, item, had, sums);
		}
	}
	// A consumed command leaves the item pending until a move publishes it.
	// This also restores the source after a hand take. Send the cursor last.
	if (Move(player, item.handle, home) != items::Result::Success && borrowed) {
		home.placement = items::Placement::Automatic;
		if (Move(player, item.handle, home) != items::Result::Success)
			plog::Warn("affinity: guest stack %08x could not return to page %u", item.code, take.page);
	}
	PublishHeld(player);
}

}  // namespace stash_affinity
