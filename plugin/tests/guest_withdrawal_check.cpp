// Exercise the host withdrawal with SDK doubles, including a misleading ItemInfo.quantity.
#include "../core-ui/stash_affinity_parts/withdrawal.cpp"
#include <utility>

namespace {
using namespace stash_affinity;
using namespace D2RL;
using Inv = Inventory::Result;
using Result = Items::Result;
constexpr PlayerHandle Guest = 23;
constexpr ItemHandle Source = 7, Piece = 8;
items::ItemInfo stack;
int32_t source, piece;
bool full, busy, failSplit, failDebit, failPublish, held, resent, wrongPlayer;
bool missedDebit, published, busyRefreshed;

auto Each(const PluginContext* ctx, PlayerHandle player, const Inventory::ItemFilter*, Inventory::ItemCallback callback,
          void* user) noexcept -> Inv {
	wrongPlayer |= player != Guest;
	callback(ctx, &stack, user);
	return Inv::Success;
}
auto Cursor(const PluginContext*, PlayerHandle player, ItemHandle* item) noexcept -> Inv {
	wrongPlayer |= player != Guest;
	*item = held ? Piece : busy ? 9 : InvalidItemHandle;
	return held || busy ? Inv::Success : Inv::NotFound;
}
auto Info(const PluginContext*, ItemHandle item, items::ItemInfo* info) noexcept -> Result {
	info->runtimeId = static_cast<uint32_t>(item);
	return Result::Success;
}
auto Create(const PluginContext*, PlayerHandle player, const items::ItemCreateSpec* spec, ItemHandle* item) noexcept -> Result {
	wrongPlayer |= player != Guest || spec->destination.container != C::Inventory || spec->code != stack.code;
	if (full) return Result::Conflict;
	*item = Piece;
	piece = static_cast<int32_t>(spec->quantity);
	return Result::Success;
}
auto Destroy(const PluginContext*, PlayerHandle player, ItemHandle item, items::SocketedItemPolicy) noexcept -> Result {
	wrongPlayer |= player != Guest || item != Piece;
	piece = 0;
	return Result::Success;
}
auto Split(const PluginContext*, const items::SplitStackRequest* request, items::SplitStackResult* result) noexcept -> Result {
	wrongPlayer |= request->player != Guest || request->sourceItem != Source;
	if (failSplit || stack.container != C::Inventory || source != 2 || request->quantity != 1) return Result::Conflict;
	result->cursorItem = Piece;
	held = true;
	source = piece = 1;
	return Result::Success;
}
}  // namespace

namespace stash_affinity::detail {
auto InCell(int32_t x, int32_t y) noexcept -> bool { return x >= 0 && y >= 0; }
auto FindStored(const PluginContext*, const items::ItemInfo* item, void* user) noexcept -> Inventory::IterationAction {
	auto& find = *static_cast<Find*>(user);
	if (item->runtimeId == find.id) find.info = *item;
	return Inventory::IterationAction::Stop;
}
auto Quantity(ItemHandle item) noexcept -> int32_t { return item == Source ? source : piece; }
auto SetQuantity(PlayerHandle player, ItemHandle item, int32_t count) noexcept -> Result {
	wrongPlayer |= player != Guest;
	if (failDebit && count == 200) return Result::Conflict;
	if (missedDebit && count == 200) return Result::Success;  // SDK success without a native change
	(item == Source ? source : piece) = count;
	return Result::Success;
}
auto Move(PlayerHandle player, ItemHandle item, const items::ItemDestination& to) noexcept -> Result {
	wrongPlayer |= player != Guest || item != Source;
	if (to.container == C::Inventory && full) return Result::Conflict;
	if (to.container == C::SharedStash) {
		wrongPlayer |= to.sharedStashPage != stack.sharedStashPage || to.x != 2 || to.y != 3;
		if (std::exchange(failPublish, false)) return Result::Conflict;
		published = true;
	}
	stack.container = to.container;
	return Result::Success;
}
void ResendCursor(PlayerHandle player, uint32_t id) noexcept {
	wrongPlayer |= player != Guest;
	resent = id == Piece;
	busyRefreshed = busy && id == 9 && published;
}
}  // namespace stash_affinity::detail

int main() {
	const InventoryService inventory {.getCursorItem = Cursor, .forEachInventoryItem = Each};
	const ItemService service {.getItemInfo = Info, .createItem = Create, .destroyItem = Destroy, .splitStack = Split};
	g_inventory = &inventory;
	g_items = &service;
	d2r::sig::SetUnitStat.rva = 1;  // enable the split path, SetQuantity above never calls the engine
	for (auto code : {aff::Code("irra"), aff::Code("dcbl")}) {
		const auto page = aff::HomeOf(code).page;
		for (bool hand : {false, true}) {
			enum Scenario { Normal, Full, Busy, WrongPage, ChangedCount, FailedWrite, MissingItem, FailedPublish, Swap, MissedDebit, End };
			for (int mode = Normal; mode < End; ++mode) {
				if (hand && mode == MissedDebit) continue;
				full = mode == Full;
				busy = mode == Busy || mode == Swap;
				missedDebit = mode == MissedDebit;
				failSplit = hand && mode == FailedWrite;
				failDebit = !hand && mode == FailedWrite;
				failPublish = mode == FailedPublish;
				held = resent = published = busyRefreshed = false;
				source = 250;
				piece = 0;
				stack = {.handle = Source, .code = code, .runtimeId = 7, .container = C::SharedStash,
				         .sharedStashPage = page, .x = 2, .y = 3, .quality = items::Quality::Normal};
				const GuestWithdrawal take {7, page, code, 250, hand};
				RefreshGuest(InvalidPlayerHandle, take);
				if (published || busyRefreshed || wrongPlayer) return 1;
				if (mode == Swap) {
					RefreshGuest(Guest, take);
				} else {
					WithdrawGuest(Guest, {mode == MissingItem ? 9u : 7u, mode == WrongPage ? page + 1 : page,
					                      code, mode == ChangedCount ? 249 : 250, hand});
				}
				const bool success = mode == Normal || (mode == FailedPublish && hand);
				if (published != (mode != MissingItem && mode != WrongPage) || busyRefreshed != busy) return 1;
				if (wrongPlayer || source + piece != 250 || piece != (success ? 50 : 0) ||
				    stack.container != C::SharedStash || held != (success && hand) || resent != held) return 1;
			}
		}
	}
	return 0;
}
